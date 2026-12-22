# NimBLE Serial 8.6 bench report

Tested on 22 December 2026 using two Wemos D1 mini boards and one ESP32-C5. Tests used one LE 1M connection at a time. The remote ESP32-S3 was left unchanged. These results cover this bench and the features exercised below.

## Targets

| Board | Library | Test |
| --- | --- | --- |
| D1 mini on COM28 and COM37 | NimBLE-ESP8266 0.2.0, Arduino ESP8266 3.1.2 | Built, flashed and tested in both roles |
| ESP32-C5 on COM36 | Unmodified NimBLE-Arduino 2.6.1, Arduino ESP32 3.3.12 | Built, flashed and tested in both roles |
| Classic ESP32 | Unmodified NimBLE-Arduino 2.6.1, Arduino ESP32 3.3.12 | Built only |

The sketch and seven local headers are common to the targets. The builds used local Arduino platform recipes and the matching compilers. No interactive Arduino IDE build was performed. An independent clean D1 mini build matched the incremental image byte for byte. The D1 mini uses 68,680 of 80,192 bytes of static RAM, 47,379 of 49,152 bytes of IRAM, and 405,008 bytes of mapped flash code. The D1 mini binary SHA-256 is `6da8ce26c82cf2a6ec5b6b989fd2f63784e704ccd0fdbe2b7d9899c3e8971bf6`.

## USB and BLE

The console's actual JavaScript ran under Node.js using a simulated DOM and a Web Serial adapter connected to the real USB ports. A second test used simulated serial replies to cover ten panels and 79 commands. The operating system's browser port picker was outside the test.

- Both directions between C5 and D1 mini, plus D1 mini to D1 mini, passed profile transfer and checksum readback, scanning, device selection, connection, discovery, read, write, readback, value restoration and disconnect. Each discovery found six services including GAP and GATT, twelve characteristics and six descriptors on the demonstration profiles.
- Both cross-platform directions negotiated MTU 64, returned the expected offset and sequential reads, cancelled a staged write, executed two staged fragments and read back the result. A second service listing preserved the subscription. Notifications and indications arrived with the expected values. The server reported the indication acknowledgement. The boards accepted the data length request.
- Both cross-platform directions reported an encrypted link with a 16-byte key, without authentication or bonding. This check used Just Works. Passkey entry and confirmation dialogs were tested using simulated replies. No claim is made for all phone and security combinations.
- The D1 mini reloaded its original saved profile after SAVE and reset. A rejected out-of-sequence upload and an incorrect checksum left the active profile unchanged. Ten successive maximum profiles with six application services and twelve read/write/notify/indicate characteristics completed on both platforms. The D1 mini reported 5,944 bytes of free heap while advertising in each cycle. The C5 reported 213,140–213,176 bytes. The test restored the original profile without persisting its temporary data.

## Serial timing

One raw READ command was rejected with ERR LINE during a live D1 mini connection. A fresh run of the same sequence completed. The ESP8266 shares a clock divider between its serial port and radio. During scanning and advertising the controller now lets one status line drain before the next radio operation, with a bounded delay. All 25 status queries during the advertising test produced complete printable replies. The standalone and scannable broadcast tests completed their 300 ms windows and returned to idle.

The page retries a rejected discovery or read command once if the board explicitly reports ERR LINE or ERR COMMAND before any results. The simulated serial test injects a rejection and checks that the read is retried and a write is sent only once. This does not guarantee delivery through arbitrary USB reordering or link loss.

## Repeat from the repository root

```sh
node tests/test_console86.cjs
python -m unittest discover -s tests -p test_serial86.py
python tests/stress_profile86.py COM37 --cycles 10
python tools/build_windows.py --data PATH_TO_ARDUINO_DATA --output build/serial86 --nimble NimBLE-Serial/NimBLESerial/NimBLESerial.ino
python tools/release86.py --d1 build/serial86/NimBLESerial.ino.bin
```

Replace COM37 with an idle test board. The stress test requires pyserial and briefly advertises the test profile. The Windows builder requires the installed ESP8266 platform and an empty build directory. The transcript validator in `tests/check_serial86.py` accepts captured command and response logs. The release script includes the standalone library, source, HTML and the supplied D1 mini firmware, then reopens and verifies the files in each archive.
