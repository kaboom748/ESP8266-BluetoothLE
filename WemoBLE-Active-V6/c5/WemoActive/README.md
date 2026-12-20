# WemoActive for ESP32-C5

Use this board as a reference scanner to test replies from a single ESP8266.
The Espressif NimBLE controller generates scan requests. The ESP8266 runs its
own radio and decoder. Neither board needs a link to the other over SPI.

## Build

Open `WemoActive.ino` with its `src` directory in Arduino IDE. Choose Arduino-ESP32
3.3.12, ESP32C5 Dev Module, 240 MHz, 8 MB flash, DIO at 80 MHz, default_8MB
partitions, no PSRAM and USB CDC on boot disabled. The sibling `build.py`
also builds this sketch on Windows using `python build.py C5`. It does not
open a serial port. Image offsets and hashes are in `build/C5/release/manifest.json`.

## Operation

Use UART0 at 115200 bit/s with a newline after each command. At power-up the
scanner is idle. Wait for `STATUS` with `ready=1` and `scan=0`. The C5 uses
the static random address `C2:82:66:BE:EF:02`. The controller accept list
contains only the Wemos static random address `C2:82:66:BE:EF:01`. Discovery
stays disabled if setting the address or the list fails.

| Command | Effect |
| --- | --- |
| `STATUS` | Show readiness, discovery state and counters for the current or most recent run. |
| `PASSIVE 5` | Listen for five seconds without issuing scan requests. |
| `ACTIVE 10` | Run active discovery for ten seconds. |
| `ACTIVE 10 250` | Restart discovery about every 250 ms during a ten-second run. Use this to investigate request suppression. |
| `STOP` | Terminate the current run and return to idle. |

Durations are 1 to 30 whole seconds. The optional discovery period is 100 to
1000 milliseconds. Each restart creates a short reception gap. The controller
chooses its channel and uses a 30 ms scan window and interval. It sends
requests only in active mode when eligible scannable advertisements are received.
The onboard watchdog restarts the sketch if discovery stalls beyond its deadline.

## Verification

Use passive mode to confirm that the Wemos produces `ADV` reports with
`event=2` (ADV_SCAN_IND). In active mode look for separate `SCAN_RSP`
reports with `event=4`. Check `len` and compare the entire hexadecimal `raw`
field with the expected ScanRspData bytes. These HCI event numbers differ from
the on-air PDU type codes. Each `raw` field contains exactly the corresponding
GAP data, excluding headers, address and CRC.

The firmware resets its counters on each run. It requests duplicate filtering
off and logs repeated reports. A repeat has the same event type and data as
the previous report in its category, advertisement or scan response.

| Field | Meaning |
| --- | --- |
| `count` | All matching GAP reports, including repeats. |
| `adv`, `scanind` | All advertisement reports and the subset with event type 2. |
| `rsp` | Scan response reports, including repeats. |
| `dup_adv`, `dup_rsp` | Counts of repeated advertisements and repeated responses. |
| `drop` | Reports counted internally but lost from the UART output queue. |
| `starts` | Successful discovery starts in this run. |

The controller can use backoff and suppress repeat requests. The ratio of
`rsp` to `adv` cannot measure delivery probability per request. Use a separate
RF receiver to count actual scan requests and check interframe timing.
The `ms` field timestamps the GAP callback in milliseconds since boot.
