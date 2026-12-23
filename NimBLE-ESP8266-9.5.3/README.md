# NimBLE Serial 9.5.3

[Simulator test results and Windows instructions](Bench953.md)

One English Web Serial console and one Arduino sketch for ESP32 and ESP8266. The board handles Bluetooth. The browser needs a USB serial connection and can edit profiles offline. No external Bluetooth adapter or Python bridge is needed for normal use.

## Install

Extract `NimBLE-Serial-9.5.3.zip` into a new directory to keep earlier releases separate. If the board is already running 9.5.3, open `NimBLE-Console.html` and [connect over USB](#try-both-directions).

**Upgrading from 9.5, 9.5.1 or 9.5.2?** Use the 9.5.3 sketch and HTML together for the [Gamepad simulator](#gamepad-simulator). NimBLE-ESP8266 **0.4.0** is unchanged. If that version is already installed, skip library installation. The gamepad keeps the same report map and BLE identity. Try reconnecting the saved profile before removing a pairing.

To compile, keep all headers beside `NimBLESerial/NimBLESerial.ino`. Open that sketch in Arduino IDE and select your board.

| Board | Arduino core | Library | Build settings used here |
| --- | --- | --- | --- |
| LOLIN (WEMOS) D1 R2 & mini, ESP8266 | 3.1.2 | Install the inner `NimBLE-ESP8266-0.4.0.zip` with **Sketch → Include Library → Add .ZIP Library** | 160 MHz, 16 KB cache + 48 KB IRAM (IRAM), 4 MB flash with 2 MB FS |
| ESP32-C5 or classic ESP32 with BLE | 3.3.12 | Install **NimBLE-Arduino 2.6.1** by h2zero | Select the matching board and flash size. The bench uses UART0, USB CDC on boot disabled and no PSRAM. |

Check which library supplied `NimBLEDevice.h` in the compiler output. The development tree of the ESP8266 library shares sources with WemoSolo and must be packaged before installation. The D1 mini binary in the release is a complete ESP8266 image for the listed layout, flashed at offset `0x0`. Compile the sketch for your specific ESP32.

## Try both directions

1. Upload the sketch, close Serial Monitor and open `NimBLE-Console.html` in desktop Chrome or Edge. If local file access is restricted, serve the extracted directory on localhost. Select **Connect via USB** and choose the board's port. The page uses 115200 baud and checks the firmware and profile.
2. For a **peripheral**, open **Services** and **Registers**. Use **Apply to board** to change the active profile. Start advertising and connect from your phone using nRF Connect. The default custom service has a text characteristic called **Message**. Subscribe to it and change register 7. Write text from the phone and read the updated register.
3. For a **central**, stop advertising. Open **Central**, use **Start scan** and select a device you control. Wait for the connection and discovery to finish. Select a service to read, write or subscribe. The page uses discovered handles, which may change after a profile update.
4. To test board to board, open a second copy of the page on a different port. Start the peripheral on one board and the central on the other. Disconnect before swapping roles. Only one peer is supported at a time.
5. Use **Security** to configure pairing while idle. Secure the connection before accessing protected values. A code entry or numeric confirmation needs an answer from the operator. Enabling Secure Connections expresses a preference. Check the reported encryption, authentication and bonding state separately.
6. Stop the active role before storage operations. **Save to flash** persists the active profile, values and supported settings. **Apply to board** alone is volatile. Boot advertising is optional. The earlier WemoSolo profile format can be read. A blank board starts with the NimBLE95 demonstration profile.

## HID and UART profiles

Connect over USB, stop any running radio operation and open **HID & UART**. Choose one profile. Switching requires stopping the active profile first. The board never advertises HID and UART together. The regular **Start advertising** button always uses your editable services and registers.

| Select | Bluetooth name | Host | Serial profile name |
| --- | --- | --- | --- |
| Keyboard | Wemo Keys | BLE keyboard host | `KEYBOARD` |
| Mouse | Wemo Mouse | BLE mouse host | `MOUSE` |
| Gamepad | Wemo Pad | BLE game controller host | `GAMEPAD` |
| BLE UART | WemoUART | Nordic UART Service app | `UART` |

### Pair an ESP8266 for the first time

1. Check for `pairMode=1` in `STATUS`. The board keeps one host per profile. If you already paired this profile, skip to [Reconnect](#reconnect).
2. Select **Start pairing**. Within **120 seconds**, choose the matching Bluetooth name in the host's Bluetooth settings for HID, or connect to **WemoUART** using a [BLE app](#ble-uart). If the window closes without a bond, select **Start pairing** again.
3. Wait for **Ready** in **Host connection**. The link needs encryption and a notification subscription. The host normally subscribes to HID input reports automatically. A BLE UART client must subscribe to TX.
4. **Before unplugging, click Stop HID or Stop UART and wait for the board to stop.** A new bond starts in RAM. The board writes it to flash on disconnect. Closing the USB port alone leaves Bluetooth running.

The board requests bonding and Secure Connections. Default pairing uses Just Works. To request authenticated pairing, choose appropriate input and output capabilities under **Security** while idle, then respond to the pairing prompt. A configured peer filter still applies. Check the actual security events in the log.

### Reconnect

After a reboot or an explicit stop, open **HID & UART**, select the paired profile and click **Start keyboard**, **Start mouse**, **Start gamepad** or **Start UART**. Leave Bluetooth enabled on the saved host. A UART app may require you to reconnect from its saved devices list. If the host goes out of range, the board waits for it to return until you stop the profile. The 120-second limit applies only to first pairing. The board restores saved notification subscriptions on a bonded, encrypted reconnection.

During reconnection, the ESP8266 accepts only the saved host. The advertising data is `02 01 04`, with no name, service UUID or discoverability flags. A raw BLE scanner can still see the packets and address. Use **Host connection** to check readiness.

### Change hosts or repair a pairing

If the host says to try connecting again, click **Refresh** under **Host connection**. Check the profile's saved bond on the board and its entry in the host's Bluetooth settings. If only the host has a record, remove its stale entry and go directly to step 3. If both have a record, try [reconnecting](#reconnect) before clearing the bond.

1. Stop the current mode and select the affected profile. Check its address under **Bluetooth addresses**. All four profiles have separate static random addresses. The editable GATT address remains unchanged.
2. While idle, click the selected profile's **Forget** button. Remove that same device from the old host's Bluetooth settings if still listed. Leave any working GATT pairing in place. **Security → Clear GATT bond** applies only to the regular profile.
3. Select **Start pairing** and add the device again. An ordinary firmware update with the same EEPROM layout keeps the profile addresses. Erasing flash or changing the partition layout may create new identities. If dedicated storage is unavailable the board reports `ERR HID IDENTITY_STORE`.

### ESP32 with stock NimBLE-Arduino

Stock NimBLE-Arduino on ESP32 uses one native identity (`ids=0`, `pairMode=0`). Use the selected profile's **Start** button to advertise. Pair the HID device through the host's Bluetooth settings or connect to UART with a BLE app. Switching profiles may require removing an older pairing. The separate pairing window and saved-host controls above are specific to the ESP8266.

### Send input

- **Keyboard** sends one tap per click. Click **Windows** beside the space bar to send the standalone Windows key. For shortcuts select **Win +** and then a key. Choose other modifiers first. They apply only to the next tap. The pad shows US key positions. Your host determines the typed character. Num Lock, Caps Lock and Scroll Lock reflect output reports from the host. Check the focused window before sending input.
- **Mouse** sends relative steps. Use the direction pad, scroll controls, three click buttons or enter signed X, Y and wheel values. Host acceleration affects pointer travel. Boot protocol omits the wheel.
- **Gamepad** supports [manual input](#live-gamepad) and an optional [32-step simulator](#gamepad-simulator). Start each test explicitly.
- **Release all** sends a neutral report. Select **Stop HID** before switching modes or returning to the regular profile.

### Gamepad simulator

Use the simulator to watch **Wemo Pad** in the Windows game controller panel while that window has focus. The board sends actual BLE gamepad reports to its connected host. Close games and other apps that could respond to the inputs. Keep the controller on a test system you control.

1. In **HID & UART → Gamepad**, pair **Wemo Pad** or select **Start gamepad** for a saved host. Wait for **Ready**.
2. On Windows, press **Win + R**, enter `joy.cpl` and select **Wemo Pad → Properties → Test**. On a French system, choose **Propriétés → Tester**.
3. Return to the console and select **Start simulator**. Use the three-second preparation period to bring the Windows **Test** window back to the foreground. **Keep that window in focus** while watching its indicators. Leave the browser open on **HID & UART** with USB connected.
4. Each step lasts about 1.2 seconds, including a short return to neutral before the next input. After step 32 the board repeats from step 1. Return to the console and click **Stop simulator** or **Release all** to center the controls while keeping the BLE connection open. Use **Stop HID** to disconnect.

| Step | Control under test |
| --- | --- |
| 0 | Three seconds to switch windows with the controls centered |
| 1–16 | Buttons 1 through 16, one at a time |
| 17–24 | X+, X−, Y+, Y−, Rx+, Rx−, Ry+, Ry− |
| 25–32 | D-pad clockwise through N, NE, E, SE, S, SW, W and NW |

The simulator continues when the console window loses focus. Leaving **HID & UART** or closing the page stops it. If communication with the browser fails, the board stops the sequence after 5.5 seconds without a keepalive. A host disconnect or suspension also stops the sequence. If the board cannot send the neutral report, it can end the link. Reconnecting or resuming never restarts the simulator automatically.

### Live gamepad

The gamepad sends seven bytes over BLE. Windows presents report ID 3 followed by those seven bytes. The firmware updates the readable Report characteristic after each successful notification, including a release. Reconnecting resets its value to neutral.

**Monitor Wemo Pad** is optional. In a browser that supports WebHID, select this button and grant access to your own local Wemo Pad. The console shows reports that arrived on the host and remembers the last non-neutral input separately from the current state. The board acceptance count covers serial acknowledgements. For manual tests, keep the console in focus. For a foreground Windows test, use the [simulator](#gamepad-simulator).

1. Select **HID & UART → Gamepad**. Pair **Wemo Pad** or choose **Start gamepad** for the saved host. Wait for **Ready**. Stop the simulator before using manual controls.
2. Under **Live controls**, hold any of the 16 buttons or a direction on the eight-way D-pad. Drag a slider for X, Y, Rx or Ry. Releasing it centers that axis. On a touchscreen you can hold several controls together. With a keyboard, focus a button and hold Space or Enter, or use the arrow keys on a focused slider.
3. For a repeatable combination, expand **Test a custom button combination**, enter a mask and direction, then choose **Send pulse**. A mask of 3 selects buttons 1 and 2 together. The center of the D-pad or **Release all** clears the controls.
4. Manual controls release when the console loses focus or the page becomes hidden. If a held manual state stops receiving fresh updates for 550 ms, the firmware attempts to send a neutral report. If the host cannot receive that release, the firmware can end the connection.

**BLE interval** is the time between connection events. It does not measure time from a finger movement to the host application. If the interval exceeds 20 ms, release all controls and optionally select **Request 15-20 ms**. Confirm **Request interval** once per connection. The host may accept, keep its current parameters or disconnect. Check the displayed interval after the request. **Accepted** counts board acknowledgements, including renewals of an unchanged hold.

When connected to firmware 9.5, this console keeps the earlier pulse controls. Set the stick positions, direction and mask in **Custom report**, then choose **Send pulse**. Version 9.5.3 also accepts the earlier `HID PAD` pulse command.

### BLE UART

The board exposes a standalone Nordic UART Service (NUS) over encrypted BLE GATT. Use a NUS app or a GATT client such as nRF Connect. Bluetooth Classic SPP is outside this project. Pairing **WemoUART** does not create a Windows COM port. Web Serial uses the board's physical USB port.

1. In **HID & UART → BLE UART**, start pairing or reconnect as described above. Connect from the phone to **WemoUART**. Accept pairing if prompted.
2. Expand the Nordic UART Service. Enable notifications on **TX** and wait for **Ready** in the console.
3. In **UART terminal**, select **Text (UTF-8)** or **Hex bytes**. Send `Hello` with no line ending. The app should receive `48 65 6C 6C 6F`.
4. In the app, write `50 6F 6E 67` to **RX**. The terminal should display `Pong` in text mode. Use **Stop UART** before switching profiles.

| Attribute | UUID | Direction |
| --- | --- | --- |
| Service | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | Nordic UART Service |
| RX | `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` | Host → board, Write or Write Without Response |
| TX | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` | Board → host, Notify |

Each operation carries **1–20 bytes**, including a selected LF, CR or CRLF ending. UTF-8 characters may take several bytes. Split longer messages at the application level. The terminal keeps the most recent 150 messages until USB closes. A successful send means the board queued a notification. Check the receiving app for delivery.

### Serial commands for HID and UART

Use one of `KEYBOARD`, `MOUSE`, `GAMEPAD` or `UART` for `<profile>`. The shared serial prefix `HID` selects a fixed profile. Selecting `UART` exposes only NUS and the mandatory BLE services.

| Command | Result |
| --- | --- |
| `HID PAIR <profile>` | On an idle ESP8266, open pairing for 120 seconds. `ALREADY_PAIRED` means this profile has a saved host. Use the regular start command to reconnect. |
| `HID <profile>` | On an idle ESP8266, accept the saved host. `PAIR_FIRST` means you must pair this profile first. On ESP32, advertise the selected profile. |
| `HID?` | Read the active mode, pairing window, bond, readiness, encryption, subscription, LED bits, suspend and boot flags |
| `HID KEY 0 4` | Tap the physical A key. The first decimal value is a modifier mask from 0 to 255. The second is a keyboard usage from 4 to 115. |
| `HID KEY 8 0` | Tap and release the standalone Windows key. Usage 0 is reserved for this exact modifier mask. |
| `HID FORGET <profile>` | On an idle board with `ids=1`, remove only the selected bond. The address stays the same. |
| `HID MOVE 12 -3 1` | Move by X and Y counts and scroll. Each decimal value ranges from -127 to 127. |
| `HID CLICK 1` | Click left (1), right (2) or middle (4) |
| `HID PAD 3 8 0 0 0 0` | Pulse gamepad buttons 1 and 2 with centered controls. The six decimal fields are button mask, hat, X, Y, Rx and Ry. |
| `PAD SIM START` | Start the simulator from a ready gamepad after an explicit user action. The board replies `PADSIM RUN 0` during preparation or `PADSIM ERR` if it rejects the request. |
| `PAD SIM PING` | Send about once per second during a simulation. The board returns the current `PADSIM RUN n`, `PADSIM STOPPING` or `PADSIM OFF` state. A ping cannot start the sequence. |
| `PAD SIM STOP` | Stop and return to neutral without disconnecting. Wait for `PADSIM OFF`. If a release is pending, `PADSIM STOPPING` comes first. |
| `PAD <18 hex digits>` | Send a complete live gamepad state. See the frame format below. |
| `PAD?` | Read `PADSTAT` with the current interval, request flag, held and pending state, queued reports, keepalives, duplicates, rejected frames, busy responses and safety releases. |
| `PAD FAST` | Request a connection interval of 12–16 units of 1.25 ms. The gamepad must be ready, neutral and above 16 units. `OK PAD FAST` confirms the request only. |
| `HID RELEASE` | Send the neutral report for the active HID mode |
| `UART TX 48656C6C6F` | Send five bytes to the subscribed BLE host. Wait for `OK UART TX`. Incoming host writes produce `UART RX <hex>`. An overflowing receive queue reports `UART DROP n=<count>`. |
| `STOP` | End the profile, disconnect any active host and save a pending ESP8266 bond |

For the simulator, check `padSim=1` in `STATUS` and `mode=GAMEPAD ready=1` in `HIDSTATE`. After `PADSIM RUN 0`, the board cycles from `PADSIM RUN 1` through `PADSIM RUN 32` in the [step order above](#gamepad-simulator). Keep sending `PAD SIM PING` until you request a stop. Do not send manual frames while the simulator is active.

With `pairMode=1`, `STATUS` shows `keyBond`, `mouseBond`, `padBond` and `uartBond`. The shared `HIDSTATE` reports `pairing=1` while the pairing window is open and `bonded=1` when the selected profile has a bond. A bond can still be in RAM at this point.

Wait for `HIDSTATE` with `ready=1` before sending input. A successful reply means the notification was queued. An `ERR HID BUSY` reply means the previous pulse is awaiting its release. Never blindly replay an input after a lost serial response. The keyboard uses report ID 1 for eight input bytes and one LED output byte. The mouse uses ID 2 for four input bytes. The gamepad uses ID 3 for seven input bytes. Report IDs are in the Report Reference descriptors. The HID Battery Service reports a simulated 100% on these USB-powered boards.

The gamepad report begins with a little-endian button mask from 0 to 65535. Bit 0 selects button 1. The third byte encodes eight directions clockwise from north (0) through northwest (7), or centered (8). Four signed bytes follow for X, Y, Rx and Ry, each from −127 to 127. The neutral payload is `00000800000000`.

#### Live serial frames

Check `padLive=1` in `STATUS` and `mode=GAMEPAD ready=1` in `HIDSTATE`. Multiply `padInterval` by 1.25 to obtain milliseconds. A value of zero means there is no active gamepad link.

Send `PAD ` followed by nine bytes encoded as 18 contiguous hexadecimal digits and a newline. Byte 0 is a sequence number. Bytes 1–7 contain the complete report above. For byte 8, start with `0xA5` and XOR each of the first eight bytes. The sequence and checksum are only used on USB.

| USB example | Meaning |
| --- | --- |
| `PAD 0101000800000000AD` | Sequence 01, button 1 held, D-pad and axes centered |
| `PAD 0200000800000000AF` | Sequence 02, release all controls |

Wait for `PAD OK XX` matching the sequence before sending another frame. Use a fresh sequence for each state or hold renewal, wrapping after `FF`. The console renews holds about every 150 ms. A fresh sequence renews the watchdog. If a non-neutral state is unchanged and the last notification was at least 100 ms ago, the board sends the current state again. The refresh counter in PADSTAT tracks these transmissions. A neutral heartbeat does not repeat a release. A retry with the last acknowledged sequence and identical data repeats the acknowledgement without extending the hold.

`PAD BUSY XX` asks the sender to wait and retry only if the state is still current. `PAD ERR XX` rejects the frame. Check the checksum, ranges, sequence and link state. A neutral frame can replace pending motion. After `PAD SAFE`, clear local input state and wait for another deliberate action. Avoid mixing live frames and legacy pulses during a hold.

### Earlier bench notes

The extracted release includes the earlier [9.5.2 gamepad readback notes](Bench952.md), [9.5.1 live controls notes](Bench951.md) and [9.5 profile and radio notes](Bench95.md). They describe those firmware versions.

## BLE Scanner

1. Open **Scanner** with the radio idle. Choose a passive scan to listen, or an active scan to request additional data from scannable devices on your test bench.
2. Select **Include repeats** to observe more than one report per device. Start the scan. Each row groups reports by address and address type. Private addresses can change. The observed gap depends on reception, serial latency and controller filtering.
3. Search by address, name, UUID or hexadecimal data. Filter and sort the list. Expand a row to see the advertisement and scan response separately. The decoder recognizes iBeacon, Eddystone, Nordic UART and common unencrypted BTHome v2 measurements. Encrypted BTHome data stays opaque.
4. Export matching devices as **CSV** or **JSON**. Select **Connect** on a connectable device you control to open its GATT services in **Central**.

## RF Analyzer

On an ESP8266 with `rf=1`, stop the current role and open **RF Analyzer**. Select a duration, then click **Start survey**. Keep the board and test advertiser in place. The receiver rotates through channels 37 (2402 MHz), 38 (2426 MHz) and 39 (2480 MHz). Only channel totals go to the browser. Use **Stop survey** to finish early or **Export CSV** to keep the cumulative samples after a run.

**Valid frames/s** divides complete CRC-valid frames by each channel's receiver time, including tuning, reception and decoding. Failed CRCs count only complete frames. The radio misses packets between windows. A higher rate can simply mean more advertisers. Mean raw energy is a unitless trigger value averaged over valid frames. It cannot give calibrated RSSI in dBm, measure the whole 2.4 GHz spectrum or identify Wi-Fi interference.

If one channel has a clear lead, **Use channel … in Sniffer** opens the packet sniffer with that channel selected. Click **Start capture** to begin. The recommendation requires at least 0.5 seconds on each channel, ten valid frames on the leading channel, a rate at least 5% above the runner-up and no queue drops. With too little data, keep rotating or run a longer survey. Selecting a channel only affects the next capture. The survey leaves radio gain, transmit power and connection hopping unchanged.

Over serial, send `RF 15` for a 15-second survey. Durations of 3–300 seconds are supported. The board replies with `OK RF seconds=15`, reports `role=RF` in `STATUS` and sends cumulative snapshots about once per second.

```text
RFSTAT ms=<elapsed> drops=<total> c37=<us>,<valid>,<failed>,<mean> c38=<us>,<valid>,<failed>,<mean> c39=<us>,<valid>,<failed>,<mean>
```

Each `us` field gives receiver time on that channel in microseconds. The final snapshot precedes `RFEND reason=timeout`, `RFEND reason=stop` or `RFEND reason=radio`. The last case indicates an interruption. Wait for `OK END` or `OK STOP` before starting a new operation.

## Packet Sniffer

1. Connect a D1 mini with the bundled ESP8266 library. Stop any other radio operation, open **Sniffer** and select channel 37 (2402 MHz), 38 (2426 MHz), 39 (2480 MHz), or rotation. Rotation listens for about 47 ms per channel. Use a fixed channel to compare receivers.
2. Set a duration and optionally enable **Include failed CRCs**. Choose **Start capture**. This mode only listens. It does not send scan requests. Only capture authorized test traffic.
3. Select a row to inspect the header, addresses, advertising data, raw trigger energy and received CRC. A failed CRC means the displayed fields may be wrong. Use **Stop capture** to end early. Closing the USB port alone leaves the board running until its time limit.
4. **Export all** saves up to 5,000 retained frames. **Export filtered** saves the matching subset. **Open PCAP** works offline with classic PCAP 2.4, link type 256, up to 8 MiB and 5,000 supported frames. PCAPNG and raw I/Q recordings are outside this viewer's scope.

The receiver captures complete legacy advertising PDUs including scan requests, responses and connection requests when decoded. It listens on one channel at a time. It cannot follow an established connection. The original CRC bytes are kept. The browser checks them again before export. PCAP timestamps use the browser clock at capture start plus the board's corrected microsecond offsets after demodulation. They are approximate. **Queue drops** counts overflows and buffered frames discarded at stop. It cannot measure packets missed while retuning, decoding, or writing to USB. The shell supports 115,200 baud.

The ESP32 build has the scanner, GATT, HID profiles, UART and offline viewer. It reports `sniff=0` and `rf=0` because the standard NimBLE API does not supply the raw received CRC and channel. The original 8.6 firmware can still use the console without the new radio commands.

### Serial commands added in 9.0

| Command | Result |
| --- | --- |
| `SCAN 10 REPEAT` | Passive discovery with repeated reports for ten seconds |
| `SCAN 10 ACTIVE REPEAT` | Active discovery with repeated reports |
| `SNIFF 0 30 0` | Rotate across the three advertising channels for 30 seconds, valid CRC only |
| `SNIFF 38 15 1` | Listen on channel 38 for 15 seconds and include complete frames that failed CRC |
| `STOP` | End the current operation |

Capture lines use `PDU sequence board_us channel energy crc_ok hex`. The hexadecimal field contains the dewhitened header, payload and received CRC. The advertising access address is fixed. A session starts with `OK SNIFF` and ends with `CAPSTAT` followed by `OK END` or `OK STOP`. The duration range is 1 to 300 seconds.

## Interface

The sketch uses the public NimBLE-Arduino API for scanning, advertising, security and GATT. The ESP8266 WemoPort extension also handles raw capture, receiver timing and selection of the local identity and bond store. With `ids=1`, `STATUS` includes `gattAddr`, `keyAddr`, `mouseAddr`, `padAddr`, `uartAddr` and the active address in `addr`. The page checks firmware capabilities on each connection, including `gamepad`, `uart` and `rf`. Arduino Serial and EEPROM handle USB and configuration storage. There is no board selection switch in the page or sketch. The ESP8266 radio and host are inside the packaged library.

The serial protocol uses ASCII commands terminated by a newline. The page can retry a rejected read or discovery once if no data has arrived. If a write is interrupted, read the value back before repeating it. Send one command at a time and wait for its reply. `HELP`, `STATUS`, `HOST` and `SEC` show commands, state and capabilities. Use `SCAN 5 ACTIVE` and wait for `CENTRAL IDLE` before `CONNECT <12 hex digits> P` or `R` for a random address. `SERVICES`, `CHARS <start> <end>`, `DESCS <start> <end>` and `READ <handle>` use four-digit hexadecimal handles. Use `SUB <CCCD> 1` for notifications, `2` for indications and `0` to unsubscribe. `STOP` ends a role. `PHONEAUTO` starts the server with automatic re-advertising for up to five minutes.

## Scope

- This release targets one LE 1M link. The shared profile allows six primary application services, twelve characteristics, twenty bytes per local value and an eight-character ASCII device name. Mandatory GAP and GATT services are additional. MTU preference is 23–64. A data length request is subject to peer negotiation.
- The central uses NimBLE discovery, reads, writes and subscriptions. `READLONG` and `BLOB` split a public value read. `MULTI` reads values sequentially. `PREPARE` stages contiguous fragments for one handle in RAM. `EXECUTE` writes the assembled value and verifies readable characteristics. Long writes require a readable target. These commands do not expose raw ATT transactions or atomic multi-attribute writes.
- Invalid typed writes are restored after NimBLE's write callback. The peer may already have received a successful ATT response. Inspect the log for rejected values. An uncalibrated RSSI is shown as unavailable. Broadcast event counts are duration targets.
- The common API excludes manual RF and AGC adjustments, forced advertising channels, raw RF counters, secondary and included service configuration, rotating private addresses and persistent GATT caching. The ESP8266 implementation remains experimental. Keep the historical WemoSolo 8.4 sketch and matching page for board-specific diagnostics.
