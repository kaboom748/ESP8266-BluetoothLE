# WemoBLE 7.6 for Arduino IDE

Use one ESP8266 D1 mini as an experimental Bluetooth LE peripheral. Configure its name, services and values from a local web page over USB. A separate phone connects to the Wemos over Bluetooth LE.

## Start here

1. Extract the entire ZIP to a writable folder. Keep the folder named `WemoSolo` and keep all the header files next to [WemoSolo.ino](WemoSolo.ino).
2. Open **WemoSolo.ino** in Arduino IDE 2. Select the ESP8266 board and the two required menu settings below.
3. Click **Verify**, then **Upload**. Close the Serial Monitor and Serial Plotter.
4. Open [WemoBLE-Console-7.6.html](WemoBLE-Console-7.6.html) in desktop Chrome or Edge. Select **Connect Wemos**, choose the CH340 port, then select **Start advertising**.
5. In nRF Connect on your phone, tap **Scan**, find **WEMO8266**, tap **Connect** and open the **Client** view.

**Advertising starts on command.** Uploading the sketch, powering on the board or saving a profile leaves the radio idle until you start advertising.

## Install the ESP8266 board package

Use a Wemos D1 mini with an ESP8266, 4 MB flash and a CH340 USB interface. Connect it with a USB data cable.

1. In Arduino IDE, open **Preferences**. Add the following address under **Additional boards manager URLs**. Keep any existing entries.

   ```text
   https://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```

2. Open **Boards Manager**. Search for **esp8266** by **ESP8266 Community** and install version **3.1.2**. The sketch depends on the radio SDK in this version.
3. Open **Tools** and choose the settings below. All project headers ship in this folder. No separate BLE library, Python build script or change to the Arduino installation is needed.

| Arduino IDE menu | Selection |
| --- | --- |
| Board | ESP8266 Boards → LOLIN(WEMOS) D1 R2 & mini |
| **CPU Frequency** | **160 MHz** |
| **MMU** | **16KB cache + 48KB IRAM (IRAM)** |
| Flash Size | 4MB (FS:2MB OTA:~1019KB) |
| Erase Flash | Only Sketch |
| Upload Speed | 921600, or 115200 for an unreliable USB connection |
| Port | The serial port belonging to your D1 mini |

Choose the MMU entry ending in **(IRAM)**. The similarly named **2nd Heap (shared)** option is incompatible. Check these menus again after changing boards. [BuildSettings.h](BuildSettings.h) rejects an incorrect CPU frequency or memory configuration with an English compiler error.

## Compile and upload

Use **Verify** to build the sketch. The firmware uses most of the available RAM. If compilation fails, read the first WemoBLE error in the output. Close any web console or serial monitor holding the USB port before clicking **Upload**. Uploading replaces the running sketch.

This edition places timing-sensitive radio functions in instruction RAM with `IRAM_ATTR` in the source. The sketch checks critical addresses again at startup. It works with the standard ESP8266 linker script. Use the files in this folder together. Combining them with headers from the earlier release can remove the placement fix.

The optional [prebuilt image](firmware/WemoSolo.bin) targets the same 4 MB D1 mini. Arduino IDE builds directly from the sketch and does not use this file.

## First live test

The console opens in **Local demo**. Select **Connect Wemos** and choose the board. Look for **USB · 7.6**. The console reads the active profile from an idle board. Click **Start advertising**. The computer uses Web Serial at 115200 baud. The phone uses Bluetooth LE and does not need pairing.

| Default service | UUID | Values |
| --- | --- | --- |
| Device Information | 0x180A | Manufacturer, model and firmware revision |
| Battery Service | 0x180F | R04, battery level as a percentage |
| Environmental Sensing | 0x181A | R05 temperature in hundredths of a degree Celsius and R06 humidity in hundredths of a percent |
| Data Exchange | 82560001-35af-4a54-91e9-dc83052cd601 | R07, UTF-8 message with read, write, notification and indication support |

The battery and environmental values are examples. No sensors are required. To test both directions, try these steps.

1. In nRF Connect, open **Battery Service** and subscribe to **Battery Level**. In the web console open **Registers**, open **R04**, enter **75**, and click **Write to Wemos**. The phone should receive 75 percent, encoded as `4B` in hex.
2. In the phone's **Client** view, open the custom service beginning with `82560001`. Write the UTF-8 text `Hello` to the characteristic beginning with `82560002`. If using hex, send `48 65 6C 6C 6F`. In the web console open **R07** and choose **Read from Wemos**. Expect `Hello`.

## Create your own service

1. Stop advertising or click **Stop BLE** to end a connection. Use **Read from Wemos** before editing if the phone has changed any values. Applying a draft replaces the entire profile, including its values.
2. Choose **Services → Add service → Custom service**. Give it a name such as **Garden** and keep the generated 128-bit UUID. Click **Create service**.
3. Select the new service and choose **Add characteristic**. Enter **Counter**, select **UInt16**, enable **Read** and **Write**, set the initial value to **42** and save the characteristic. A phone reading it as raw bytes should see `2A 00`.
4. Use the pencil icon to change the advertised name if desired. Use 1 to 8 printable ASCII characters.
5. Choose **Apply to Wemos**. The console transfers the profile into RAM and verifies it by reading it back. Choose **Save to flash** if the profile and current values should survive a reset. Keep power connected until verification finishes.
6. Choose **Start advertising**, reconnect from the phone and refresh its service list if needed. Custom service UUIDs may be shown as unknown. Read a custom characteristic's **User Description** descriptor `0x2901` to see its label.

**Export** downloads a JSON copy of the draft. **Import** and **Defaults** only change the editor until you apply the draft. To restore the factory profile permanently, stop BLE, choose **Defaults**, **Apply to Wemos**, then **Save to flash**.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Compile error mentioning CPU or MMU | Use the exact two bold settings above. Do not change the macros by hand. |
| Upload fails or the port is busy | Click **Close port** in the console, close serial tools and check the selected USB port. |
| Console stays in Local demo | Open the extracted HTML in desktop Chrome or Edge. Use a CH340 USB interface and close other serial tools. |
| Phone cannot find the device | Check **USB · 7.6** and **Advertising active**, restart advertising if necessary, clear scan filters and scan near the board. |
| Profile transfer buttons are disabled | Stop BLE first. Each service needs a characteristic. The editor requires firmware 7.6 for transfer. |
| Old services appear on the phone | Disconnect, refresh the service list in nRF Connect and reconnect. Check the remote **Client** view. |
| Layout error at startup | Confirm ESP8266 core 3.1.2 and the MMU setting, then rebuild from this complete folder. |

The default **Radio → Next start** mode restarts advertising after disconnects within a five-minute window. Single-connection mode advertises for up to two minutes. Neither window ends an established link. Closing the USB port does not send a stop command.

## Scope

One board, one unencrypted client, LE 1M, ATT MTU 23, up to six application services and twelve characteristics, with 1 to 20 bytes per value. Number fields use little-endian encoding. Templates describe registers. They do not automatically read sensors or drive GPIO pins. Use public test data only. This experimental implementation uses a fixed lab address and is not Bluetooth qualified.

[ESP8266 core installation](https://arduino-esp8266.readthedocs.io/en/3.1.2/installing.html) · [ESP8266 MMU options](https://arduino-esp8266.readthedocs.io/en/3.1.2/mmu.html)
