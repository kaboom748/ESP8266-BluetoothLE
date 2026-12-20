# WemoBLE Active V6

A single Wemos D1 mini sends a Bluetooth LE advertisement, listens for the discovery request, checks its content and sends back the requested name. The radio transaction is handled on the ESP8266EX at 160 MHz. The ESP32-C5 serves as an independent reference scanner. No SPI wires, no coprocessor and no PC intervention between packets.

**Current scope** — Classic active discovery, LE 1M, channels 37, 38 and 39, non-connectable advertisements. The name arrives in the discovery response. A passive scanner only receives the flags. V6 does not yet allow a connection, GATT services, pairing or an exchange of application commands. The discovery data is public.

## Quick test

The two boards on the bench are already programmed. Open **WemoBLE-Active.html** in Chrome or Edge on a computer. Close any other tabs or monitors using these ports. The page works locally at 115,200 bit/s.

1. Connect the Wemos (COM27 on the bench). Wait for the ready state.
2. For the two-board test, also connect the C5 on COM4. Choose the three channels, an ASCII name and 100 events. Click **Test both boards**.
3. The C5 starts a time-limited active discovery. The Wemos advertises its flags, receives the C5's request and sends the name only in its response. Compare the validated requests, the responses sent, the reports received and the exact names. Duplicates are counted.
4. For a phone, only the Wemos is required. Choose the three channels, a distinctive name and 200 events, then click **Make visible to phones**. Start an active search in a BLE scanning app. Look for the name or the lab address `C2:82:66:BE:EF:01` if the system shows it. Results may be cached. The phone's pairing list is not an active discovery test.
5. Each run stops when it finishes. Use **Stop** to cut it short. The STOP command is processed between events. Stopping the browser is not a substitute for this command.

Open mode was checked with the C5 scanner. Compatibility with a physical phone remains to be verified. The interface logic was simulated offline. Measurements on the boards use the same serial protocol directly.

## Commands

Send an ASCII line terminated by LF. Use one port per board.

| Board | Command | Effect |
|---|---|---|
| Wemos | `NAME WEMO8266` | Sets the name, 1 to 26 ASCII characters |
| Wemos | `SCANADV 0 100` | 100 events across the three channels. Responses limited to the PEER address |
| Wemos | `DISCOVER 0 200` | Responds to any scanner addressing this beacon with a valid frame |
| Wemos | `PEER C28266BEEF02` | C5 address in display order, filter for the SCANADV and LISTEN modes |
| Wemos | `DATA 020104` or `DATA -` | Raw advertising data, or empty. Use NAME to go back to a name |
| Wemos | `SEND 0 8` | Classic non-scannable advertisements from V5 |
| Wemos | `LISTEN 38 5` | V5 reception for five seconds, on one channel and for the chosen peer |
| C5 | `ACTIVE 18 125` | Active discovery for 18 s, restarting in 125 ms slices |
| C5 | `PASSIVE 10` | Passive listening for 10 s |
| Both | `STATUS` and `STOP` | Status and local stop |

For the Wemos commands, replace channel 0 with 37, 38 or 39 to test only one frequency. The SCANADV and DISCOVER runs accept 1 to 600 events spaced roughly 125 to 135 ms apart. The C5 accepts 1 to 30 s. The interface limits the bench to 180 events per click. Wait for the Wemos to finish before sending any other command; any input during the wait interrupts the run.

With NAME, the advertisement carries the three bytes `02 01 04` and the response carries the Complete Local Name field. For DATA, place the flags first if present. The other fields go in the response, within the 31-byte limit. The DATA? command reports the duration of the V5 SEND format.

The C5 uses an acceptance list limited to the Wemos and starts idle. Its WemoActive firmware replaces the old WemoScanner. The C5's beacon commands REPLY and RAW belong to the V5 kit. The two static addresses are reserved for the bench. Do not start several beacons with this same address. Address filtering and the CRC are not authentication.

## Architecture and response time

V5 waits for an energy detection, then acquires up to 409.6 µs at 20 Msps. V6 keeps this mode for LISTEN. In an active discovery transaction, the expected instant of the request is known from the end of the advertisement. V6 therefore uses a scheduled capture, without lowering the clock.

1. The SDK sets and reads back the two synthesizer words specific to the channel and the board. Transmission uses the channel center. Reception uses a local oscillator 1 MHz lower. The internal function `g_phyFuns[56]` reapplies the intended word without restarting the full calibration during this 1 MHz round trip. The program checks the lock and the three divider bytes.
2. The Wemos sends `ADV_SCAN_IND` by direct I/Q injection on PBUS at 2 Msps. The response is already computed and held in another memory area.
3. At 142 µs after the end of the advertisement, E20 starts 7,680 acquisitions of I10/Q10 words at 40 Msps. The window lasts 192 µs. The block remains inaccessible during acquisition. The end and the word count are checked before reading. This is a bounded hardware acquisition. Transmission remains CPU-driven.
4. The synthesizer returns to the transmit frequency during demodulation. A discriminator compares two successive complex differences over one symbol. Alignment is done on the access address without using the CRC to choose the phase. The Wemos checks the 32 bits of the access address, the SCAN_REQ type, the length, the destination address, the optional filter and the CRC24 after de-whitening.
5. The `SCAN_RSP` response is scheduled in CPU cycles from the measured position of the request, with compensation for the acquisition path delay. A late response is dropped. Logging is done after the three channels.

The SDK loop and the internal registers are experimental. The safeguards check the SDK profile, the ROM and the buffer position at `0x3ffe8000`. The test stops if a restore fails. With `safe=0` or an RF error, do not continue the run and check the setup and the binary.

### Reading the log

| Indicator | Interpretation |
|---|---|
| stage 1 or 2 | No complete access address recognized. Common when the C5 is listening on another channel |
| stage 3 to 5 | Header, address or CRC rejected |
| stage 6 | Valid request, no response sent in time |
| stage 7 | Request validated and waveform sent by the Wemos |
| slack | Cycles remaining just before the call to the transmit loop; divide by 160 for µs |
| event=2 and event=4 | NimBLE reports of scannable advertisement and discovery response |
| raw | Advertising data or response data in hexadecimal, without radio header |
| drop | Reports lost in the C5's serial queue |

Receiving an exact name on the C5 provides independent confirmation. The stage 7 counter and the internal margin do not measure the radio arrival time. See **MESURES.md** for the HackRF measurements.

## Building on Windows

The supplied binaries were produced with the tools from the Arduino board packages, via the local scripts. Install the indicated versions in Arduino IDE. Keep the full directory tree and run the commands from the root of the kit with Python 3.

| Setting | Wemos | C5 |
|---|---|---|
| Sketch | WemoSolo/WemoSolo.ino | c5/WemoActive/WemoActive.ino |
| Board | LOLIN(WEMOS) D1 R2 & mini, ESP8266EX, 26 MHz crystal | ESP32C5 Dev Module |
| Core | ESP8266 Community 3.1.2 | Espressif 3.3.12 |
| CPU | 160 MHz | 240 MHz |
| Flash | 4 MB, FS 1 MB, DIO 40 MHz | 8 MB, DIO 80 MHz, default_8MB |
| Parameters | 48 KiB IRAM, 16 KiB cache, no second heap, NONOSDK22x_190703 | PSRAM and USB CDC on boot disabled |
| Build | `python build.py WemoSolo` | `python c5/build.py C5` |

The build scripts do not program any board. The Wemos output is in `build/WemoSolo.bin`, the C5 output in `c5/build/C5/release`. To reproduce this bench, prefer the scripts. Building with the IDE button has not been separately validated. The internal symbols and the memory layout depend on the core version.

The ready-to-use images are in **firmware**. The Wemos image goes at 0x0. For a C5 with the same partitioning, the application alone goes at 0x10000. The merged C5 image at 0x0 is intended for a full install and also replaces the bootloader and the partitions. Check the chip before writing. The bench uses esptool at 115,200 bit/s. No driver changes are required.

## Offline verification

Run `python verify.py` from the extracted folder. This program uses only the Python standard library, checks the fingerprints, recomputes the CRCs of the retained packets and compares the serial reports against the expected names. The JSON files record the decoded radio frames and the timings. They do not contain the continuous I/Q captures.

The radio analysis sources in **analyse** require NumPy. The aircheck.py file takes as input an 8-bit signed I/Q recording at 8 Msps centered 1 MHz below the target channel. It does not drive the HackRF.

Protocol reference — [Bluetooth Core, Volume 6, Part B, Link Layer](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core_v7.0/out/en/low-energy-controller/linklayer-ll--specification.html). This prototype is not a Bluetooth qualification.
