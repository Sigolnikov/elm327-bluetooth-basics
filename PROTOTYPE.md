# RoundGauge 02.4 D2

Use the **standard Waveshare ESP32-S3-Touch-AMOLED-1.75** with the round 466 × 466 CO5300 display, CST9217 touch controller, 16 MB flash and 8 MB OPI PSRAM. Hold USB-C at the bottom. USB detection alone cannot identify the panel. Stop if your board differs or you cannot confirm the exact model.

> **Back up the board first.** The [browser installer](https://buildagauge.pages.dev/#install) replaces all 16 MB of flash, including settings. Use a standard board with unencrypted flash. Close serial monitors before installing and keep USB connected through verification. This source repository contains no firmware binaries.

## Build from source

Skip this section if you used the browser installer. Both paths install the gauge. The separate Elm327Ble sketch replaces it with a serial lesson.

1. Download and extract the repository ZIP. Keep the entire [RoundGauge folder](RoundGauge/) together, including [partitions.csv](RoundGauge/partitions.csv). Open [RoundGauge.ino](RoundGauge/RoundGauge.ino) in Arduino IDE.
2. Follow the [ESP32 setup guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html). Install **esp32 by Espressif Systems 3.3.11** in Boards Manager and **NimBLE-Arduino 2.3.9** in Library Manager. Wire, Preferences and the SPI driver come with the core.
3. Choose **ESP32S3 Dev Module**. Set 240 MHz, 16 MB flash, QIO 80 MHz, OPI PSRAM, Hardware CDC and JTAG, USB CDC On Boot enabled and upload speed 921600. Select **16M Flash (3MB APP/9.9MB FATFS)**. The local partition table supplies two 6.25 MiB app slots. The menu preset sets a conservative 3 MiB compile limit.
4. Connect with a USB data cable, choose the board port and upload. A normal sketch upload can retain a previous live setting. Send `DEMO` over USB to return to simulation.

For a compile-only check, run this from the repository root with Arduino CLI 1.6.0 and the same dependencies.

~~~sh
arduino-cli core list
arduino-cli lib list
arduino-cli compile --fqbn esp32:esp32:esp32s3:FlashSize=16M,FlashMode=qio,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc,UploadSpeed=921600 --output-dir build RoundGauge
~~~

If `NimBLEDevice.h` is missing, verify that the CLI uses the same sketchbook as the IDE. Add `--library "<path to NimBLE-Arduino>"` before `RoundGauge` if necessary. Point to the folder containing library.properties. The generated full image is `build/RoundGauge.ino.merged.bin`. The app-only file is not a full image. See [release verification](PROTOTYPE-TESTS.md).

## Try Demo

Expect **DEMO** with changing sample values and Bluetooth off. Swipe left through RPM, speed, coolant, intake air, Quad, Boost, stored codes, Settings and Units. Swipe right to go back. From RPM, two right swipes reach Settings. Swipe left once from Settings to choose km/h or mph, °C or °F, and psi or bar. Settings persist across resets.

## Connect while parked

1. Park securely with the engine computer awake, or use a simulator. Confirm [BLE compatibility](README.md#check-compatibility). Verify the advertised name with a BLE inspector, then disconnect it and other OBD apps.
2. In Settings, tap **Find Adapter**. The gauge restarts into a six-second search. Tap **Next** to browse the results and **Use** to review a unique name. Duplicate names are blocked.
3. Tap **Back** to return to the same selection without saving or reconnecting. **Connect** saves the name and restarts in live mode. **Find Adapter** in the list refreshes in place. Swipes are disabled in the picker. **Turn Demo On** returns to simulation and retains the saved name.
4. For a saved device, **Turn Demo Off** in Settings restarts the gauge and attempts to reconnect. With no saved device it opens the picker. Keep setup and interaction for times when the vehicle is parked.

The picker lists up to 16 names of 1–24 ASCII letters, digits, spaces, dots, underscores or hyphens without leading or trailing spaces. It assumes service FFF0, write FFF2 and notify FFF1. For a different profile use [USB setup](#usb-setup).

## Boost and vacuum

**Turn Boost Off** hides the page and stops further pressure polling after any active cycle. **Turn Boost On** restores it.

The live page subtracts ECU-reported barometric pressure (PID 33) from absolute manifold pressure (PID 0B). Both readings must be less than two seconds old. Negative values show vacuum. Positive values show boost. No atmospheric default is used. A vehicle can supply BARO from a sensor or its own estimate.

**Unsupported** means a support bitmap excluded the PID. **Missing** means there was no usable value. **Stale** means a pair expired. **Out of range** suppresses either byte at 0 or 255 kPa because the value could be clipped. The page shows dashes in these cases. Headerless replies cannot prove that both readings came from the same ECU.

## Stored emissions codes

> **Practice in Demo or with a scripted simulator only.** A live Mode 04 request clears all clearable emissions codes together, deletes freeze-frame data and resets readiness monitors. Permanent codes can remain. Record the codes, save freeze-frame information with a capable diagnostic tool and fix the cause first. The gauge does not export freeze frames. Park securely with ignition on and engine off. The gauge cannot verify the gear selector or parking brake.

- **Scan Codes** requests stored emissions codes (Mode 03). **Next** cycles raw codes without descriptions. **No Codes Found** means the responding modules reported none. **Unavailable** is inconclusive. This is not an all-module, pending or permanent-code scan.
- In Demo, scanning shows P0302 and P0171. Simulated clearing leaves the list empty until **Demo Reset** or a restart. No vehicle commands are sent in Demo.
- After a valid nonempty scan, **Clear** is available for up to one minute. It opens a warning. Lift your finger. **Cancel** dismisses the warning. A separate continuous three-second press on **Hold 3 Sec** requests clearing. Lifting early or leaving the target interrupts the hold. The warning expires after 15 seconds or when eligibility ends.
- Live clearing requires fresh zero speed and RPM replies. After a positive acknowledgment the gauge scans again. An unknown result does not confirm success. There is no automatic clear retry. See the [ELM327 data sheet, page 36](https://www.elmelectronics.com/wp-content/uploads/2017/01/ELM327DS.pdf#page=36).

## USB setup

Open the USB serial port at **115200**, select Newline or Both NL & CR and send one line. Replace `Example BLE` with the actual name, preserving case and spaces. No quotes.

| Send | Effect |
| --- | --- |
| `LIVE Example BLE` | Service FFF0, write FFF2, notify FFF1 |
| `LIVE Example BLE\|FFE0\|FFE1\|FFE1` | Example shared characteristic, in service/write/notify order |
| `STATUS` | Read mode, D2 revision information, counters and settings without a restart |
| `DEMO` | Return to simulation and retain the saved adapter |

For custom UUIDs use four or eight hex digits or a hyphenated 128-bit UUID per field. The separator is a literal vertical bar. Names may contain spaces but no vertical bar or control character, up to 63 bytes. LIVE and DEMO save locally and restart the board. Reopen Serial Monitor if the port changes. A normal reset retains the setting.

The D2 response to `STATUS` includes `D2 linkError=` and a compatibility line with `rev=D`. Look for the D2 line to identify this revision.

## Connection status

- **SEARCHING FOR ADAPTER → CONNECTING → SETUP → PROBE** covers discovery, connection, adapter setup and the first vehicle query. The first PID can take 30 seconds. **LIVE** means at least one current reading.
- **NOT FOUND**, **DUPLICATE** or **NO LINK** — Check power, competing apps and the exact advertised name. Leave only one matching adapter nearby.
- **SERVICE**, **WRITE** or **NOTIFY** — Check UUIDs and properties. **AT ERROR** — Check Serial Monitor for the rejected command.
- **NO DATA** or dashes mean no usable value. The original four readings expire after five seconds, pressure after two. **RETRY** indicates an interrupted exchange. Live mode retries after disconnecting and waiting three seconds. **BLE FAIL** — Reset and check the build settings.
- For a blank display, check the exact panel and memory configuration and look for display initialization or transfer errors at 115200 baud.

[Bench checks](PROTOTYPE-TESTS.md) · [Back to the project](README.md)
