# RoundGauge 02.4 D2 · verification

[Build and use the gauge](PROTOTYPE.md) · [Install from the guide](https://buildagauge.pages.dev/#install) · [Source checksums](D2-SOURCE.sha256)

## What was tested

| Build | Evidence | Still unverified |
| --- | --- | --- |
| 02.4 D2 | One full browser installation in Edge on the standard Waveshare board. The transfer verified, the bootloader, partition table, OTA data and app matched on the board, and USB STATUS reported D2 Demo before and after a separate reset. | D2 screen and physical touch behavior, live adapter and vehicle performance, Chrome hardware installation, interrupted physical writes and backup restoration. |
| Earlier 02.4 D1 | The owner road-tested live gauges and boost. No codes were reported. | No known fault or real clearing was tested. D1 observations do not validate D2. |

The browser install erased the board. No vehicle commands were sent during that test. Use a simulator for fault and clearing tests.

## Match source to the installer

The [D2 installer manifest](https://buildagauge.pages.dev/install/02.4D2/manifest.json) identifies the released image. All nine installer files matched the pinned release during this check. [D2-SOURCE.sha256](D2-SOURCE.sha256) lists the nine exact RoundGauge inputs for that release, including the partition table. Compare raw Git bytes before any editor or checkout line-ending conversion. With GNU coreutils, run `sha256sum -c D2-SOURCE.sha256` from the repository root on an unmodified download.

| Released artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Complete flash image | 16,777,216 | `071523d66e386eade9ed1ccc7721b8f584249e3346216f1ac4a0bb763b5ca374` |
| Application within that image at 0x10000 | 632,144 | `900206c69c373e8cf1e09bb69c4e02844fb425551806e482473c585374668ed8` |

An isolated Windows rebuild used Arduino CLI 1.6.0, Arduino-ESP32 3.3.11 and NimBLE-Arduino 2.3.9 with the [documented board configuration](PROTOTYPE.md#build-from-source). Both builds used GCC file prefix mapping for the home directory in C and C++. The compiler reported 631,991 bytes of program storage and 36,840 bytes of static RAM.

The bootloader, partition table and OTA initialization matched exactly. The rebuilt app had the same size with 70 bytes different, confined to the build time, ELF digest, checksum and trailing image digest. The rebuilt image therefore has a different hash. Use the table to verify **released files** only.

## Run offline checks

From the repository root use Python 3 and a GNU C++ compiler with C++17 support. The static suite uses C++14. The Python scripts compile small simulations using the sketch source and substitute hardware interfaces. They do not require a board or Bluetooth.

~~~sh
g++ -std=c++14 -Wall -Wextra -pedantic-errors -fsyntax-only tests/decoder.cpp tests/startup.cpp tests/gauge.cpp tests/prototype02.cpp tests/touch.cpp
python tests/buttons.py
python tests/picker.py
python tests/worker.py
python tests/session.py
python tests/timing.py
~~~

Use `python3` if needed. If g++ is outside PATH, pass its executable path as the first argument to each script and use the same compiler for the static checks. A successful static compile is silent.

- 141 static assertions passed with Xtensa GCC 14.2.0, including the earlier decoder and [prototype 02 regressions](tests/prototype02.cpp).
- [Button replay](tests/buttons.py) passed 72 checks. [Picker tests](tests/picker.py) covered three scans and request guards.
- [Diagnostic worker](tests/worker.py) passed 15 scenarios including a lost acknowledgment and duplicate requests.
- [Session tests](tests/session.py) passed eight assertions including connection retries and coolant timeout recovery. [Timing tests](tests/timing.py) passed two assertions covering touch polling and redraw behavior.

## Check the board

1. Confirm Demo, swipe both ways, change units and check persistence after reset. Hide Boost and confirm navigation skips it.
2. Select **Find Adapter**, then **Use** and **Back**. Check the same row remains selected without a restart or connection. Use **Turn Demo On** to leave.
3. In Demo, scan for P0302 and P0171. Check Cancel, interrupted holds, timeout, simulated clearing and Demo Reset.
4. With a simulator, verify that 750 RPM, 100 km/h, 90 °C coolant and −10 °C intake produce 750 RPM, 62 mph, 194 °F and 14 °F after unit changes. MAP 150 and BARO 100 kPa give 0.50 bar or 7.3 psi. Test missing and stale readings and a disconnected adapter.
5. For [clearing checks](PROTOTYPE.md#stored-emissions-codes), use a scripted simulator only. Verify a scan never transmits Mode 04, nonzero speed or missing RPM blocks the request, and a lost acknowledgment does not trigger a retry.

## Limits

Only ASCII ELM327 BLE write/notify is supported. Initialization sends ATD, ATE0, ATL0, ATH0 and ATSP0. Each gauge takes the first matching headerless response. The visual tick scales saturate at 8,000 RPM, 200 km/h, 130 °C coolant and 100 °C intake. Numbers use the selected units. There are no warning thresholds or automatic screen sleep.

The decoder requires ATDPN protocol 1–5 for fixed seven-byte legacy responses or 6–9 for count-prefixed CAN payloads. It accepts sequential ELM numbered frames with an explicit length. Interleaved frames, unsupported formats, malformed replies, over 32 unique codes or more than 767 reply characters cannot yield a verified result. Codes are deduplicated without ECU attribution. There is no manufacturer-specific, pending, permanent or all-module scan. No code descriptions are supplied.
