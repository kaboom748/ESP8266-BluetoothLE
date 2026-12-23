# NimBLE Serial 9.1.2

One English Web Serial console and one Arduino sketch for ESP32 and ESP8266. The board handles Bluetooth. The browser needs a USB serial connection and can edit profiles offline. No external Bluetooth adapter or Python bridge is needed for normal use.

## Install

Unpack the release archive. Keep all headers beside `NimBLESerial/NimBLESerial.ino`. Open that sketch in Arduino IDE and select your board.

| Board | Arduino core | Library | Build settings used here |
| --- | --- | --- | --- |
| LOLIN (WEMOS) D1 R2 & mini, ESP8266 | 3.1.2 | Install the assembled `NimBLE-ESP8266-0.3.3.zip` with **Sketch → Include Library → Add .ZIP Library** | 160 MHz, 16 KB cache + 48 KB IRAM (IRAM), 4 MB flash with 2 MB FS |
| ESP32-C5 or classic ESP32 with BLE | 3.3.12 | Install **NimBLE-Arduino 2.6.1** by h2zero | Select the matching board and flash size. The bench uses UART0, USB CDC on boot disabled and no PSRAM. |

Check which library supplied `NimBLEDevice.h` in the compiler output. The development tree of the ESP8266 library shares sources with WemoSolo and must be packaged before installation. The D1 mini binary in the release is a complete ESP8266 image for the listed layout, flashed at offset `0x0`. Compile the sketch for your specific ESP32.

## Try both directions

1. Upload the sketch, close Serial Monitor and open `NimBLE-Console.html` in desktop Chrome or Edge. If local file access is restricted, serve the extracted directory on localhost. Select **Connect via USB** and choose the board's port. The page uses 115200 baud and checks the firmware and profile.
2. For a **peripheral**, open **Services** and **Registers**. Use **Apply to board** to change the active profile. Start advertising and connect from your phone using nRF Connect. The default custom service has a text characteristic called **Message**. Subscribe to it and change register 7. Write text from the phone and read the updated register.
3. For a **central**, stop advertising. Open **Central**, use **Start scan** and select a device you control. Wait for the connection and discovery to finish. Select a service to read, write or subscribe. The page uses discovered handles, which may change after a profile update.
4. To test board to board, open a second copy of the page on a different port. Start the peripheral on one board and the central on the other. Disconnect before swapping roles. Only one peer is supported at a time.
5. Use **Security** to configure pairing while idle. Secure the connection before accessing protected values. A code entry or numeric confirmation needs an answer from the operator. Enabling Secure Connections expresses a preference. Check the reported encryption, authentication and bonding state separately.
6. Stop the active role before storage operations. **Save to flash** persists the active profile, values and supported settings. **Apply to board** alone is volatile. Boot advertising is optional. The earlier WemoSolo profile format can be read. A blank board starts with the NimBLE91 demonstration profile.

## BLE keyboard and mouse

Connect over USB, stop any current radio operation and open **HID**. Choose **Keyboard** or **Mouse**. The board runs one profile at a time. The temporary HID database leaves your editable services and registers intact. The regular **Start advertising** button opens that editable GATT profile.

### Pair an ESP8266 for the first time

1. Use the 9.1.2 sketch and console with NimBLE-ESP8266 **0.3.3**. Check for `pairMode=1` in `STATUS`. The board keeps one host per profile. If you already paired this profile, skip to [Reconnect](#reconnect).
2. Select **Start pairing**. Within **120 seconds**, open Bluetooth settings on a computer or phone that supports BLE HID and add **Wemo Keys** for the keyboard or **Wemo Mouse** for the mouse. If the window expires without a bond, start pairing again.
3. Wait for **Ready** in **Host connection**. The host must secure the link and enable notifications on the active input report. A generic GATT test client must subscribe explicitly. The board sends no input automatically when the host connects.
4. **Before unplugging, click Stop HID and wait for the board to stop.** A new bond starts in RAM. The board writes it to flash when the host disconnects or you stop HID. Closing the USB port alone leaves Bluetooth running.

The board requests bonding and Secure Connections. Default pairing uses Just Works. To request authenticated pairing, choose appropriate input and output capabilities under **Security** while idle, then respond to the pairing prompt. A configured peer filter still applies. Check the actual security events in the log.

### Reconnect

After a reboot or **Stop HID**, open **HID**, select the paired profile and click **Start keyboard** or **Start mouse**. Leave Bluetooth enabled on the saved host. If the host goes out of range, the board waits for it to return until you stop HID. The 120-second limit applies only to first pairing. The board restores HID notification subscriptions on a bonded, encrypted reconnection.

During reconnection, the ESP8266 accepts only the saved host. The advertising data is `02 01 04`, with no name, service UUID or discoverability flags. A raw BLE scanner can still see the packets and address. Use **Host connection** to check readiness.

### Change hosts or repair a pairing

If the host says to try connecting again, click **Refresh** under **Host connection**. Check the profile's saved bond on the board and its entry in the host's Bluetooth settings. If only the host has a record, remove its stale entry and go directly to step 3. If both have a record, try [reconnecting](#reconnect) before clearing the bond.

1. Stop HID and select the affected profile. Check its address under **Bluetooth addresses**. Keyboard and mouse each have their own static random address. The ordinary GATT address remains unchanged.
2. While the board is idle, use **Forget keyboard** or **Forget mouse**. Remove that same device from the old host's Bluetooth settings if it is still listed. Leave any working GATT pairing in place. **Security → Clear GATT bond** applies only to the regular profile.
3. Select **Start pairing** and add the device again. An ordinary firmware update with the same EEPROM layout keeps the HID addresses. Erasing flash or changing the partition layout may create new identities. If dedicated storage is unavailable, the board disables HID and reports `ERR HID IDENTITY_STORE`.

### ESP32 with stock NimBLE-Arduino

The ESP32 keeps the 9.1.1 behavior with one native identity (`ids=0`, `pairMode=0`). Use **Start keyboard** or **Start mouse** to advertise and pair through the host's Bluetooth settings. Switching profiles may require removing an older pairing. The separate pairing window and saved-host controls above are specific to the ESP8266.

### Send input

- **Keyboard** sends one tap per click. Click **Windows** beside the space bar to send the standalone Windows key. For shortcuts select **Win +** and then a key. Choose other modifiers first. They apply only to the next tap. The pad shows US key positions. Your host determines the typed character. Num Lock, Caps Lock and Scroll Lock reflect output reports from the host. Check the focused window before sending input.
- **Mouse** sends relative steps. Use the direction pad, scroll controls, three click buttons or enter signed X, Y and wheel values. Host acceleration affects pointer travel. Boot protocol omits the wheel.
- **Release all** sends a neutral report. The firmware also schedules the release of each key or button itself. Select **Stop HID** before switching modes or returning to the regular profile.

### Serial commands for HID

| Command | Result |
| --- | --- |
| `HID PAIR KEYBOARD` or `HID PAIR MOUSE` | On an idle ESP8266, open pairing for 120 seconds. `ALREADY_PAIRED` means this profile has a saved host. Use the regular start command to reconnect. |
| `HID KEYBOARD` or `HID MOUSE` | On an idle ESP8266, start reconnecting to the saved host. `PAIR_FIRST` means you must pair this profile first. On ESP32, start the original HID session. |
| `HID?` | Read the active mode, pairing window, bond, readiness, encryption, subscription, LED bits, suspend and boot flags |
| `HID KEY 0 4` | Tap the physical A key. The first decimal value is a modifier mask from 0 to 255. The second is a keyboard usage from 4 to 115. |
| `HID KEY 8 0` | Tap and release the standalone Windows key. Usage 0 is reserved for this exact modifier mask. |
| `HID FORGET KEYBOARD` or `HID FORGET MOUSE` | On an idle board with `ids=1`, remove only the selected bond. The address stays the same. |
| `HID MOVE 12 -3 1` | Move by X and Y counts and scroll. Each decimal value ranges from -127 to 127. |
| `HID CLICK 1` | Click left (1), right (2) or middle (4) |
| `HID RELEASE` | Send an all-zero report |
| `STOP` | End HID, disconnect any active host and save a pending ESP8266 bond |

With `pairMode=1`, `STATUS` shows `keyBond` and `mouseBond` for the two profiles. During HID operation, `HIDSTATE` reports `pairing=1` while the pairing window is open and `bonded=1` when the selected profile has a bond. A bond can still be in RAM at this point.

Wait for `HIDSTATE` with `ready=1` before sending input. A successful reply means the notification was queued. An `ERR HID BUSY` reply means the previous pulse is awaiting its release. Never blindly replay an input after a lost serial response. The keyboard uses report ID 1 for eight input bytes and one LED output byte. The mouse uses ID 2 for four input bytes. Report IDs are in the Report Reference descriptors. The Battery Service reports a simulated 100% on these USB-powered boards.

## BLE Scanner

1. Open **Scanner** with the radio idle. Choose a passive scan to listen, or an active scan to request additional data from scannable devices on your test bench.
2. Select **Include repeats** to observe more than one report per device. Start the scan. Each row groups reports by address and address type. Private addresses can change. The observed gap depends on reception, serial latency and controller filtering.
3. Search by address, name, UUID or hexadecimal data. Filter and sort the list. Expand a row to see the advertisement and scan response separately. The decoder recognizes iBeacon, Eddystone, Nordic UART and common unencrypted BTHome v2 measurements. Encrypted BTHome data stays opaque.
4. Export matching devices as **CSV** or **JSON**. Select **Connect** on a connectable device you control to open its GATT services in **Central**.

## Packet Sniffer

1. Connect a D1 mini with the bundled ESP8266 library. Stop any other radio operation, open **Sniffer** and select channel 37 (2402 MHz), 38 (2426 MHz), 39 (2480 MHz), or rotation. Rotation listens for about 47 ms per channel. Use a fixed channel to compare receivers.
2. Set a duration and optionally enable **Include failed CRCs**. Choose **Start capture**. This mode only listens. It does not send scan requests. Only capture authorized test traffic.
3. Select a row to inspect the header, addresses, advertising data, raw trigger energy and received CRC. A failed CRC means the displayed fields may be wrong. Use **Stop capture** to end early. Closing the USB port alone leaves the board running until its time limit.
4. **Export all** saves up to 5,000 retained frames. **Export filtered** saves the matching subset. **Open PCAP** works offline with classic PCAP 2.4, link type 256, up to 8 MiB and 5,000 supported frames. PCAPNG and raw I/Q recordings are outside this viewer's scope.

The receiver captures complete legacy advertising PDUs including scan requests, responses and connection requests when decoded. It listens on one channel at a time. It cannot follow an established connection. The original CRC bytes are kept. The browser checks them again before export. PCAP timestamps use the browser clock at capture start plus the board's corrected microsecond offsets after demodulation. They are approximate. **Queue drops** counts overflows and buffered frames discarded at stop. It cannot measure packets missed while retuning, decoding, or writing to USB. The shell supports 115,200 baud.

The ESP32 build has the scanner, GATT and offline viewer. It reports `sniff=0` because the standard NimBLE API does not supply the raw received CRC and channel. The original 8.6 firmware can still use the console without the new radio commands.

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

The sketch uses the public NimBLE-Arduino API for scanning, advertising, security and GATT. The ESP8266 WemoPort extension also handles raw capture and selection of the local identity and bond store. With `ids=1`, `STATUS` includes `gattAddr`, `keyAddr`, `mouseAddr` and the active address in `addr`. The page checks the firmware capabilities on each connection. Arduino Serial and EEPROM handle USB and configuration storage. There is no board selection switch in the page or sketch. The ESP8266 radio and host are inside the packaged library.

The serial protocol uses ASCII commands terminated by a newline. The page can retry a rejected read or discovery once if no data has arrived. If a write is interrupted, read the value back before repeating it. Send one command at a time and wait for its reply. `HELP`, `STATUS`, `HOST` and `SEC` show commands, state and capabilities. Use `SCAN 5 ACTIVE` and wait for `CENTRAL IDLE` before `CONNECT <12 hex digits> P` or `R` for a random address. `SERVICES`, `CHARS <start> <end>`, `DESCS <start> <end>` and `READ <handle>` use four-digit hexadecimal handles. Use `SUB <CCCD> 1` for notifications, `2` for indications and `0` to unsubscribe. `STOP` ends a role. `PHONEAUTO` starts the server with automatic re-advertising for up to five minutes.

## Scope

- This release targets one LE 1M link. The shared profile allows six primary application services, twelve characteristics, twenty bytes per local value and an eight-character ASCII device name. Mandatory GAP and GATT services are additional. MTU preference is 23–64. A data length request is subject to peer negotiation.
- The central uses NimBLE discovery, reads, writes and subscriptions. `READLONG` and `BLOB` split a public value read. `MULTI` reads values sequentially. `PREPARE` stages contiguous fragments for one handle in RAM. `EXECUTE` writes the assembled value and verifies readable characteristics. Long writes require a readable target. These commands do not expose raw ATT transactions or atomic multi-attribute writes.
- Invalid typed writes are restored after NimBLE's write callback. The peer may already have received a successful ATT response. Inspect the log for rejected values. An uncalibrated RSSI is shown as unavailable. Broadcast event counts are duration targets.
- The common API excludes manual RF and AGC adjustments, forced advertising channels, raw RF counters, secondary and included service configuration, rotating private addresses and persistent GATT caching. The ESP8266 implementation remains experimental. Keep the historical WemoSolo 8.4 sketch and matching page for board-specific diagnostics.
