> [!WARNING]
> WemoBLE is experimental and has not undergone Bluetooth qualification. Connections are unencrypted. Use public test data only.
> This project repurposes the ESP8266’s 2.4 GHz Wi-Fi radio through direct I/Q injection and software demodulation to implement a bidirectional BLE 1M controller, integrated with the Apache NimBLE stack and a custom port > of the NimBLE-Arduino API, without external Bluetooth hardware.

<img width="1188" height="931" alt="Capture d’écran 2026-12-21 143546" src="https://github.com/user-attachments/assets/d2340dcf-0be4-4a4a-9911-df7b62a5d4e4" />
<img width="438" height="332" alt="Capture d’écran 2026-12-20 150421" src="https://github.com/user-attachments/assets/a5bd5812-8015-4928-8de7-d68516ed8785" />

"Transmission is done through the newly discovered direct I/Q injection register of the ESP8266."

<img width="510" height="284" alt="images" src="https://github.com/user-attachments/assets/a01a3429-7214-4e44-8dec-06e670ec7bda" />
<img width="966" height="460" alt="Bluetooth" src="https://github.com/user-attachments/assets/824f250f-6708-42b3-913d-ba4c45cb441b" />

# ESP8266-BluetoothLE

**WemoBLE 7.6** · [Download ZIP](https://codeload.github.com/kaboom748/ESP8266-BluetoothLE/zip/refs/heads/main) · [Quick start](#try-it-on-a-d1-mini) · [Arduino guide](WemoBLE-ESP8266-7.6-IDE/README.md) · [Bench results](#bench-results)

The ESP8266 has a 2.4 GHz Wi-Fi radio and no native Bluetooth controller. **WemoBLE turns a stock Wemos D1 mini into a connectable Bluetooth Low Energy peripheral using that radio alone.**

Your phone can discover the board, connect, read and write characteristics, and subscribe to notifications. A local web console lets you **design your own GATT services without recompiling**. The ESP8266 itself handles everything from the radio waveform to the attribute database.

<p align="center">
  <img width="360" src="https://github.com/user-attachments/assets/b308f672-67ab-448c-b3d0-337d41a5b04f" alt="nRF Connect on a phone during WemoBLE development" />
</p>

> [!WARNING]
> WemoBLE is experimental and has not undergone Bluetooth qualification. Connections are unencrypted. Use public test data only.

## How it works

Getting onto a phone's scan list takes an advertising packet. Staying connected means following the phone across radio channels and switching from receive to transmit in time to answer it.

**How do you answer in 150 µs?** At 160 MHz, that gap spans just 24,000 clock cycles. WemoBLE prepares four possible transmit waveforms *before* each connection event, one for each combination of the incoming packet's two sequence bits. Once the packet passes its CRC check, the ESP8266 selects the matching waveform. It can acknowledge the packet immediately and send the answer to a new GATT request in a later event.

| Layer | What the ESP8266 does | Explore the code |
| --- | --- | --- |
| Transmit | Synthesizes the BLE GFSK waveform in software. Direct I/Q injection through the radio's PBUS interface delivers two million sample pairs per second. | [BleWave.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/BleWave.h) · [Beacon.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Beacon.h) |
| Receive | Captures raw I/Q samples, recovers the bits, checks the access address and verifies the packet CRC. | [Capture.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Capture.h) · [Connect.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Connect.h) |
| Link layer | Advertises on channels 37–39, hops between data channels and handles acknowledgements, duplicates and retransmissions. | [Connect.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Connect.h) · [Link.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Link.h) |
| ATT and GATT | Builds the attribute table from an editable profile and serves discovery, reads, writes, notifications and confirmed indications. | [Gatt.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Gatt.h) · [Profile.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/Profile.h) |

## Try it on a D1 mini

Connect a **4 MB ESP8266 D1 mini** to a computer with a USB data cable. The local console uses Web Serial in desktop Chrome or Edge. Your phone connects directly to the board over BLE.

1. Extract the **entire ZIP**. In Arduino IDE 2, install **ESP8266 core 3.1.2** and open [WemoSolo.ino](WemoBLE-ESP8266-7.6-IDE/WemoSolo/WemoSolo.ino). Keep all headers beside the sketch in `WemoSolo`.
2. Select **LOLIN(WEMOS) D1 R2 & mini**, **160 MHz** CPU frequency and **16KB cache + 48KB IRAM (IRAM)** under MMU. Choose the entry without a second heap. [BuildSettings.h](WemoBLE-ESP8266-7.6-IDE/WemoSolo/BuildSettings.h) checks both settings at compile time.
3. Upload the sketch and close the Arduino Serial Monitor. Open the extracted [WemoBLE-Console-7.6.html](WemoBLE-ESP8266-7.6-IDE/WemoBLE-Console-7.6.html) in your browser. Click **Connect Wemos**, select the USB port and click **Start advertising**.
4. In nRF Connect on your phone, tap **Scan**, connect to **WEMO8266** and open the **Client** view.

> [!TIP]
> The radio starts idle after a reset. If the board is missing from a scan, check **Start advertising** first. A saved profile may also use a different name.

## Exchange data in both directions

| Factory service | UUID | Console registers |
| --- | --- | --- |
| Device Information | `0x180A` | R01–R03 · Manufacturer, model and firmware revision |
| Battery Service | `0x180F` | R04 · Battery level |
| Environmental Sensing | `0x181A` | R05–R06 · Temperature and humidity |
| Data Exchange | `82560001-35af-4a54-91e9-dc83052cd601` | R07 · UTF-8 message |

**Phone → ESP8266 → browser**  
In the service beginning with `82560001`, write `Hello` to the characteristic beginning with `82560002`. In hex mode, send `48 65 6C 6C 6F`. In the console, open **Registers → R07 → Read from Wemos**. You should see `Hello`.

**Browser → ESP8266 → phone**  
Subscribe to **Battery Level** in nRF Connect. In the console, set **R04** to `75` and click **Write to Wemos**. The phone should receive a notification containing `0x4B`, or 75%. The battery and environmental readings are sample values.

### Build your own service without recompiling

Stop BLE and choose **Services → Add service → Custom service**. Create a service called `Garden`, add a readable and writable `UInt16` characteristic called `Counter`, and set it to `42`. Select **Apply to Wemos**, restart advertising and reconnect. A raw read should return `2A 00` in little-endian order.

The console also lets you rename the device, edit UUIDs and permissions, inspect link diagnostics, and exchange profiles as JSON. **Apply to Wemos** replaces the profile in RAM. Use **Save to flash** while BLE is stopped to keep it across resets.

## Bench results

| Build and setup | Observation |
| --- | --- |
| 7.6 · ESP32-C5 running NimBLE | Every write from 1 to 20 bytes read back exactly. A separate test verified notifications, confirmed indications and unsubscribing. |
| 7.5 · ESP32-C5 at close range | 100 consecutive connections succeeded. The Wemos resumed advertising after each disconnect. |
| 7.5 · ESP32-S3 with its onboard antenna, about 10 m away through walls | 7 of 10 connection trials succeeded with retries allowed. On one established link, all 120 write/read cycles matched over two minutes. |
| 7.5 · HackRF monitoring 37 data channels | Median interframe spacing was **150 µs** across 544 packet pairs. |
| 7.5 · HackRF at fixed receiver gain | Tuning the transmit path and I/Q amplitude raised the received signal level by about **7 dB** on each advertising channel. |

A phone running nRF Connect also connected and read a characteristic at about 10 m through walls. Range and connection reliability depend on the antennas, obstacles and central device.

<details>
<summary>More images from development</summary>

<p align="center">
  <img width="438" src="https://github.com/user-attachments/assets/a5bd5812-8015-4928-8de7-d68516ed8785" alt="Early WemoBLE experiment" />
  <img width="400" src="https://github.com/user-attachments/assets/a01a3429-7214-4e44-8dec-06e670ec7bda" alt="ESP8266 project hardware" />
</p>
<p align="center">
  <img width="820" src="https://github.com/user-attachments/assets/824f250f-6708-42b3-913d-ba4c45cb441b" alt="Bluetooth LE development capture" />
  <img width="820" src="https://github.com/user-attachments/assets/24d0f606-3b6b-4dca-a7eb-4b4f6e954ccf" alt="WemoBLE development session" />
</p>

</details>

## Current limits

WemoBLE 7.6 ships as an Arduino sketch and a local HTML console.

- **Radio** — LE 1M, one connected central and one packet exchange per connection event. Wi-Fi is disabled during BLE operation.
- **GATT** — ATT MTU of 23 bytes, up to 6 application services and 12 characteristics in total, with 1–20 bytes per value.
- **Device identity** — Fixed lab address, no pairing, bonding or encryption. Test with one Wemos at a time.

If you report an interoperability issue, include your board, phone or central model, firmware version and the last successful step in the [setup guide](WemoBLE-ESP8266-7.6-IDE/README.md).


