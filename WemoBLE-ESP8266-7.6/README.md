# WemoBLE 7.6 for ESP8266

This project turns one Wemos D1 mini into an experimental, configurable Bluetooth LE peripheral. It includes the Arduino sketch, the build script and a ready-to-flash image. The companion file WemoBLE-Console-7.6.html runs locally.

## Start the console

1. Connect a Wemos D1 mini with a CH340 USB interface. Close other serial monitors. Use the instructions below if the Wemos does not yet have this firmware.
2. Open WemoBLE-Console-7.6.html in desktop Chrome or Edge. Select **Connect Wemos** and choose its USB port. The console checks the firmware and reads the profile while the radio is idle.
3. Select **Start advertising**. In nRF Connect, scan for **WEMO8266** and connect without pairing. Inspect the peripheral under **Client**.
4. Open Battery Service, subscribe to Battery Level and read it. In the web console, open register R04, enter 75 and choose **Write to Wemos**. The new value is 75 percent, encoded as the byte 0x4B. The example values come from application registers. The board has no automatic battery or climate sensor in this sketch.
5. Open Data Exchange to exchange public UTF-8 text with the console. Custom services can appear as unknown in phone software. Read descriptor 0x2901 for the custom characteristic label. The service label and engineering units are retained in the console profile.

## Edit a profile

Stop BLE before applying, loading or saving a profile. Stopping BLE also ends an active connection. Use the pencil by the advertised name to choose 1 to 8 printable ASCII characters. Use **Add service**, then **Add characteristic**. Built-in standard templates preserve their UUIDs, formats and access flags. Custom services use 128-bit UUIDs. Changing a draft leaves the active profile intact.

**Apply to Wemos** stages a complete profile, validates its length, checksum and attribute definitions, then reads the active profile back for comparison. **Save to flash** writes the active profile and current values to the reserved EEPROM sector. Keep power connected during a save. The firmware refuses to erase an unrelated nonblank EEPROM sector. If a stored record is invalid at startup the firmware loads factory defaults. **Defaults** resets the local draft. Apply it and save it to restore the factory profile permanently.

The console supports JSON import and export. A local draft is discarded when the page closes. An applied profile in RAM lasts until reset. Restart advertising after a profile change. If a phone shows a cached table, disconnect, refresh the services and reconnect.

## Default services

| Service | UUID | Values |
| --- | --- | --- |
| Device Information | 180A | Manufacturer, model and firmware revision |
| Battery Service | 180F | Battery Level, UInt8 percent |
| Environmental Sensing | 181A | Temperature, Int16 in 0.01 °C, and Humidity, UInt16 in 0.01 percent |
| Data Exchange | 82560001-35af-4a54-91e9-dc83052cd601 | Message, 1 to 20 UTF-8 bytes, read, write, notify and indicate |

The profile supports up to 6 application services and 12 characteristics in total, plus the fixed Generic Access and Generic Attribute services. All numbers use little-endian encoding. Notifications and indications require a subscription on each new connection. A phone can write only when the characteristic permits it. The USB console can update read-only measurements. Register values do not map to arbitrary CPU addresses. Lighting and I/O templates provide register definitions and do not drive pins automatically.

The radio uses LE 1M, one unencrypted phone connection, a 23-byte ATT MTU and advertising channels 37, 38 and 39. The default mode restarts advertising after a disconnect within five minutes of starting. A second mode offers up to two minutes of advertising for a single connection. An established connection can continue past either window. Closing the USB port does not send a stop command. The advertising address is fixed for this one-board setup. Do not use private data, security-sensitive controls or multiple boards sharing that address. This experimental implementation has no Bluetooth qualification.

## Install or rebuild

The prebuilt firmware targets the 4 MB ESP8266 D1 mini at 160 MHz with DIO flash at 40 MHz. To install with esptool 5, close the console, replace PORT with the correct port for the ESP8266 and run the following commands from this project folder. Flashing replaces the running firmware.

```sh
esptool --chip esp8266 --port PORT --baud 460800 write-flash 0x0 firmware/WemoSolo.bin
esptool --chip esp8266 --port PORT verify-flash 0x0 firmware/WemoSolo.bin
```

To rebuild on Windows, install Arduino ESP8266 core 3.1.2 in its default location through Boards Manager. Use Python 3 with the included script.

```sh
python rebuild.py
```

The new image is written to `build/WemoSolo.bin`. The script selects the required NONOSDK, 48 KiB IRAM and 16 KiB cache, places time-critical code in IRAM and verifies the capture buffer address, image headers and checksums. The standard Arduino IDE build does not apply this project's linker placement. Use the script for firmware builds.

The sketch source is licensed under GPL-3.0-or-later. The Arduino core and vendor SDK remain subject to their respective licenses.
