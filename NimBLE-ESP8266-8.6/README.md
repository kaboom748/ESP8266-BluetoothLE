<img width="1200" height="934" alt="Capture d’écran 2026-12-22 161935" src="https://github.com/user-attachments/assets/a7c8c571-cbbc-4d73-acee-0994e5ca08c3" />
# NimBLE Serial 8.6

One English Web Serial console and one Arduino sketch for ESP32 and ESP8266. The board handles Bluetooth. The browser needs a USB serial connection and can edit profiles offline. No external Bluetooth adapter or Python bridge is needed for normal use.

## Install

Unpack the release archive. Keep all headers beside `NimBLESerial/NimBLESerial.ino`. Open that sketch in Arduino IDE and select your board.

| Board | Arduino core | Library | Build settings used here |
| --- | --- | --- | --- |
| LOLIN (WEMOS) D1 R2 & mini, ESP8266 | 3.1.2 | Install the assembled `NimBLE-ESP8266-0.2.0.zip` with **Sketch → Include Library → Add .ZIP Library** | 160 MHz, 16 KB cache + 48 KB IRAM (IRAM), 4 MB flash with 2 MB FS |
| ESP32-C5 or classic ESP32 with BLE | 3.3.12 | Install **NimBLE-Arduino 2.6.1** by h2zero | Select the matching board and flash size. The bench uses UART0, USB CDC on boot disabled and no PSRAM. |

Check which library supplied `NimBLEDevice.h` in the compiler output. The development tree of the ESP8266 library shares sources with WemoSolo and must be packaged before installation. The D1 mini binary in the release is a complete ESP8266 image for the listed layout, flashed at offset `0x0`. Compile the sketch for your specific ESP32.

## Try both directions

1. Upload the sketch, close Serial Monitor and open `NimBLE-Console.html` in desktop Chrome or Edge. If local file access is restricted, serve the extracted directory on localhost. Select **Connect via USB** and choose the board's port. The page uses 115200 baud and checks the firmware and profile.
2. For a **peripheral**, open **Services** and **Registers**. Use **Apply to board** to change the active profile. Start advertising and connect from your phone using nRF Connect. The default custom service has a text characteristic called **Message**. Subscribe to it and change register 7. Write text from the phone and read the updated register.
3. For a **central**, stop advertising. Open **Central**, use **Start scan** and select a device you control. Wait for the connection and discovery to finish. Select a service to read, write or subscribe. The page uses discovered handles, which may change after a profile update.
4. To test board to board, open a second copy of the page on a different port. Start the peripheral on one board and the central on the other. Disconnect before swapping roles. Only one peer is supported at a time.
5. Use **Security** to configure pairing while idle. Secure the connection before accessing protected values. A code entry or numeric confirmation needs an answer from the operator. Enabling Secure Connections expresses a preference. Check the reported encryption, authentication and bonding state separately.
6. Stop the active role before storage operations. **Save to flash** persists the active profile, values and supported settings. **Apply to board** alone is volatile. Boot advertising is optional. The earlier WemoSolo profile format can be read. A blank board starts with the NimBLE86 demonstration profile.

## Interface

The sketch calls public NimBLE-Arduino methods and callbacks for all BLE operations. Arduino Serial and EEPROM handle USB and configuration storage. There is no board selection switch in the page or sketch. The ESP8266 radio and host are inside the packaged library.

The serial protocol uses ASCII commands terminated by a newline. The page can retry a rejected read or discovery once if no data has arrived. If a write is interrupted, read the value back before repeating it. Send one command at a time and wait for its reply. `HELP`, `STATUS`, `HOST` and `SEC` show commands, state and capabilities. Use `SCAN 5 ACTIVE` and wait for `CENTRAL IDLE` before `CONNECT <12 hex digits> P` or `R` for a random address. `SERVICES`, `CHARS <start> <end>`, `DESCS <start> <end>` and `READ <handle>` use four-digit hexadecimal handles. Use `SUB <CCCD> 1` for notifications, `2` for indications and `0` to unsubscribe. `STOP` ends a role. `PHONEAUTO` starts the server with automatic re-advertising for up to five minutes.

## Scope

- This release targets one LE 1M link. The shared profile allows six primary application services, twelve characteristics, twenty bytes per local value and an eight-character ASCII device name. Mandatory GAP and GATT services are additional. MTU preference is 23–64. A data length request is subject to peer negotiation.
- The central uses NimBLE discovery, reads, writes and subscriptions. `READLONG` and `BLOB` split a public value read. `MULTI` reads values sequentially. `PREPARE` stages contiguous fragments for one handle in RAM. `EXECUTE` writes the assembled value and verifies readable characteristics. Long writes require a readable target. These commands do not expose raw ATT transactions or atomic multi-attribute writes.
- Invalid typed writes are restored after NimBLE's write callback. The peer may already have received a successful ATT response. Inspect the log for rejected values. An uncalibrated RSSI is shown as unavailable. Broadcast event counts are duration targets.
- The common API excludes manual RF and AGC adjustments, forced advertising channels, raw RF counters, secondary and included service configuration, rotating private addresses and persistent GATT caching. The ESP8266 implementation remains experimental. Keep the historical WemoSolo 8.4 sketch and matching page for board-specific diagnostics.
