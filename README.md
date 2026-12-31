# ELM327 Bluetooth Basics

Build a swipeable ESP32-S3 gauge for RPM, speed, coolant and intake air temperature. Try it in your browser before buying parts.

[![Live Demo](docs/demo.svg)](https://buildagauge.pages.dev/) [![Browser Installer](docs/install.svg)](https://buildagauge.pages.dev/#install) [![MIT License](docs/mit.svg)](LICENSE) [![ESP32-S3](docs/board.svg)](#start-with-the-display) [![Offline Checks](https://github.com/Sigolnikov/elm327-bluetooth-basics/actions/workflows/checks.yml/badge.svg)](https://github.com/Sigolnikov/elm327-bluetooth-basics/actions/workflows/checks.yml)

![RoundGauge software preview with simulated readings. Engine at 2900 RPM, four readings in Quad view and 4.4 psi of boost.](docs/round-gauge.png)

*RoundGauge 02.4 D2 · Software preview with simulated readings*

## Two sketches in this repo

| Choose | What you’ll see | Start here |
| --- | --- | --- |
| [RoundGauge/](RoundGauge/) | Swipeable AMOLED gauges, Quad view, optional boost and stored emissions codes | [Install D2](#start-with-the-display) or [build from source](PROTOTYPE.md#build-from-source) |
| [Elm327Ble/](Elm327Ble/) | RPM and coolant in Arduino Serial Monitor over USB | [Choose your tutorial level](#choose-your-level) |

Each sketch runs on its own. Uploading one replaces the other.

### Repository map

- [RoundGauge/](RoundGauge/) and [Elm327Ble/](Elm327Ble/) contain the two Arduino sketches.
- [PROTOTYPE.md](PROTOTYPE.md) covers the display, adapter setup and troubleshooting.
- [tests/](tests/) contains the [offline checks](PROTOTYPE-TESTS.md#run-offline-checks). See [verification results](PROTOTYPE-TESTS.md) and [D2 source checksums](D2-SOURCE.sha256).
- [docs/](docs/) contains the software preview, badges and [RPM example](docs/rpm.svg).

## Start with the display

> [!IMPORTANT]
> **Check the board first.** Use only the standard [Waveshare ESP32-S3-Touch-AMOLED-1.75](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75) with 16 MB flash and 8 MB OPI PSRAM. Stop if the model or memory differs or you’re unsure.

> [!WARNING]
> **The browser installer erases all 16 MB of flash**, including firmware, settings and saved data. Back up the board before installing.

1. Open the [installation guide](https://buildagauge.pages.dev/#install) in desktop Chrome or Edge. Connect only the display with a USB data cable, close serial monitors and follow the board and erase checks. Leave USB connected through verification.
2. Hold the USB connector at the bottom. Look for **DEMO**. Swipe left for the next page or right to go back. **Quad** shows four readings together. No adapter is needed for Demo.
3. For live readings, [connect a BLE adapter while parked](PROTOTYPE.md#connect-while-parked). Units, optional [boost and vacuum](#boost-and-vacuum) and [stored emissions codes](#stored-emissions-codes) are covered below. Available data depends on the vehicle.

> [!IMPORTANT]
> **Before you buy, check for BLE.** [The ESP32-S3 cannot use Bluetooth Classic](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/ble/overview.html). Classic-only adapters are incompatible. iPhone support is a clue, but confirm the exact model accepts ASCII ELM327 commands over BLE with write and notify support.
>
> **Veepeak BLE ELM327** is one example. Its exact model, advertised name and BLE settings are unverified. Buy from any supplier that can confirm the requirements above.

**What’s verified?** A browser installation in Edge and USB startup in Demo passed on one D2 board. D2 display, touch and live vehicle behavior still need checks. The earlier **02.4 D1** road test showed live gauges and boost, with no codes reported. No known fault or actual clearing was tested. [See the evidence and limits](PROTOTYPE-TESTS.md).

### Boost and vacuum

**RoundGauge D2 feature.** The optional Boost/Vacuum page is absent from prototype 01 and the serial starter. The earlier 02.4 D1 road test showed live boost. D2 still needs a live vehicle check.

The gauge needs two valid standard Mode 01 readings from your vehicle. Make alone cannot guarantee support.

| Request | Pressure reading |
| --- | --- |
| `010B` | Intake manifold absolute pressure (MAP), PID `0B` |
| `0133` | Outside air pressure (barometric), PID `33` |

Subtract outside air pressure from MAP. A positive result means boost, a negative result means vacuum, and zero means the pressures match. If either reading is missing, stale or invalid, the gauge shows dashes without guessing a pressure.

Basic MAP tops out at **255 kPa absolute**, equivalent to about **22 psi of boost at sea level**. RoundGauge rejects readings at 0 and 255 kPa because the one-byte value may be clipped.

### Stored emissions codes

**RoundGauge D2 feature.** The sketch supports reading and clearing stored generic OBD-II emissions codes. It displays codes without explanations. This feature is absent from the serial starter and prototype 01. Vehicle testing is pending.

> [!CAUTION]
> **Save the codes and freeze-frame data and address the cause before clearing.** Clearing erases **all clearable emissions codes** together, deletes freeze-frame data and resets emissions readiness monitors. [Permanent codes may remain](https://www.bar.ca.gov/arsc/newsletters/newsletter/fall-2019/permanent-diagnostic-trouble-codes) until the vehicle verifies the repair.
>
> Park the vehicle, switch the engine off and leave the ignition on. Clearing requires [deliberate confirmation](PROTOTYPE.md#stored-emissions-codes). Use a scripted simulator for clear tests.

---

## Earlier Arduino lesson · Serial Monitor

The three levels below teach the [serial starter](Elm327Ble/Elm327Ble.ino). It requests RPM and coolant only and prints to the computer. It does not drive the display. Uploading it replaces the gauge sketch. For the original display example, see the [archived prototype 02 snapshot](https://github.com/Sigolnikov/elm327-bluetooth-basics/tree/6e9154bc021be6570dff13c83cb40995429e4752).

How do four bytes turn into an engine speed? Follow one sample reply through the Arduino starter.

![Example exchange. Request 010C, receive 41 0C 0B B8 and decode 750 RPM.](docs/rpm.svg)

## Choose your level

1. **[Explain it like I’m five](#step-by-step)** — Plug it in, find the right settings and get your first reading.
2. **[I know what I’m doing](#quick-build)** — Give me the build checklist and the expected output.
3. **[I know more than you](#protocol-and-tests)** — Trace the bytes, test the decoder and see what makes polling stop.

All three paths use the same [Arduino sketch](Elm327Ble/Elm327Ble.ino). Switch levels any time without starting over.

## Step by step

**1 · Explain it like I’m five** · [Quick build](#quick-build) · [Protocol and tests](#protocol-and-tests)

Think of the adapter as a translator. It plugs into the car's diagnostic socket. The board asks it for a number over Bluetooth, then sends the answer to your computer over USB. Serial Monitor is the window where you'll see it.

1. **Get the files.** On GitHub, choose **Code → Download ZIP** and extract it. Keep the files in the `Elm327Ble` folder together.
2. **Find the adapter.** Follow [Check compatibility](#check-compatibility). A BLE inspector is a phone app that lists nearby Bluetooth devices and tells you how to talk to them. Write down the adapter name and three IDs. Think of **Write** as sending the question and **Notify** as getting the answer.
3. **Connect the board to your computer** with a USB data cable. Follow [First run](#first-run) to put your settings into the sketch and upload it. Uploading installs the sketch on the board.
4. **Watch for your first number.** Compare your screen with the [sample output](#what-to-look-for-in-serial-monitor). If you get stuck, find the last message you saw in [Troubleshooting](#troubleshooting).

Still waiting for parts? [Try the RPM puzzle](#decode-a-reply) with just the diagram above.

Curious about boost? [See why the gauge needs two pressure readings](#boost-and-vacuum).

## Quick build

[Step by step](#step-by-step) · **2 · I know what I’m doing** · [Protocol and tests](#protocol-and-tests)

- [ ] Confirm [adapter properties and vehicle support](#check-compatibility). Capture the advertised name and service, write and notify UUIDs. Release the inspector connection.
- [ ] Install the [dependencies and select the board](#first-run). Copy `AdapterDefaults.h` to `Adapter.local.h` beside the sketch and fill in the four values.
- [ ] [Compile locally](#local-checks) or click **Verify** in Arduino IDE. Select the port and upload `Elm327Ble`.
- [ ] Open Serial Monitor at **115200 baud**, reset and [check the three milestones](#what-to-look-for-in-serial-monitor). If polling stalls, [match the symptom](#troubleshooting).

For RoundGauge D2, [check vehicle support for Boost/Vacuum](#boost-and-vacuum).

## Protocol and tests

[Step by step](#step-by-step) · [Quick build](#quick-build) · **3 · I know more than you**

1. **Start offline.** [Run the static assertions](#local-checks), then [trace a split reply](#from-the-workbench). The decoder waits for the prompt even if all the data bytes have arrived.
2. **Trace startup.** In [ElmStartup.h](Elm327Ble/ElmStartup.h), compare `acknowledged()` with [the command sequence](#follow-one-exchange). An echoed command must match the pending command and end with a line break. Try predicting which [startup test](tests/startup.cpp) catches an echo from the wrong command.
3. **Check the transport.** Follow the [build checklist](#quick-build). In [Elm327Ble.ino](Elm327Ble/Elm327Ble.ino), `onBytes()` queues notification bytes and `ask()` consumes them. A dropped byte invalidates the exchange. The [reply buffer](Elm327Ble/ElmReply.h) has a separate size limit from the queue.
4. **Exercise the failure paths on a simulator.** Return `NO DATA` with a prompt and watch for the next request. Then withhold the prompt on a separate run. Expect a [timeout and stop](#troubleshooting). Reset before testing a disconnect.

[Review the gauge’s pressure PIDs and limits](#boost-and-vacuum) · [Choose your level](#choose-your-level)

## Decode a reply

**Try it without hardware.** In the sample above, `41 0C` tells you this is an RPM reply. The last two bytes, `0B B8`, are hexadecimal for 11 and 184. Combine them and divide by four.

~~~text
(11 × 256 + 184) ÷ 4 = 750 RPM
~~~

What would `41 0C 00 00` print?

<details>
<summary>Check your answer</summary>

`RPM: 0.00`. Both data bytes are zero. That's a valid reading. If the adapter sends `NO DATA` instead, the sketch prints `010C unavailable` followed by the reply. The [decoder tests](tests/decoder.cpp) check both cases.

</details>

[Continue with the hardware](#check-compatibility) · [Choose your level](#choose-your-level)

## Check compatibility

- Gather an ESP32-S3 development board, a USB data cable and a BLE OBD-II adapter. Wi-Fi-only, proprietary binary and indication-only adapters won't work with this sketch.
- Use an OBD-II simulator or a parked vehicle with the engine computer (ECU) awake. It must support Mode 01 (current data) and the parameter IDs (PIDs) you want to read.
- Plug the adapter into the OBD-II port. In a BLE inspector app, scan for the adapter and record its exact advertised name. This may differ from the label on the case. Connect in the app and expand the service list to find the IDs (UUIDs) below.

| Example layout | Service | Write from board | Notify to board |
| --- | --- | --- | --- |
| Sketch defaults | FFF0 | FFF2 | FFF1 |
| Shared characteristic | FFE0 | FFE1 | FFE1 |

These are candidate layouts. Record the service UUID, the characteristic UUID with **Write** or **Write Without Response** for commands, and the one with **Notify** for replies. A shared characteristic needs both properties. Disconnect the inspector and any other OBD app so the board can connect.

## First run

1. [Set up the ESP32 board package](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) in Arduino IDE. Install **esp32 by Espressif Systems** in Boards Manager and **NimBLE-Arduino** in Library Manager. The local compile used esp32 **3.3.11** and NimBLE-Arduino **2.3.9**.
2. Open [Elm327Ble.ino](Elm327Ble/Elm327Ble.ino). Select **ESP32S3 Dev Module** for a generic board. The compile check used the board defaults. Match flash size and PSRAM to your module. For a native USB serial connection enable **USB CDC On Boot**. For a USB-to-UART bridge use UART serial with CDC disabled.
3. In the sketch folder, copy [AdapterDefaults.h](Elm327Ble/AdapterDefaults.h) to **Adapter.local.h**. Edit only the copy. Set `ADAPTER_NAME` to the exact, case-sensitive advertised name. Enter the IDs you recorded in `SERVICE_UUID`, `WRITE_UUID` and `NOTIFY_UUID`. If one characteristic handles both directions, enter its ID twice. Keep the quotes. Git ignores this local file. Without a name the sketch stops before scanning.
4. Power the adapter on a simulator or in a parked vehicle with the ECU awake. Select the board port, upload the sketch, open Serial Monitor at **115200 baud** and reset the board.

### What to look for in Serial Monitor

These example readings are synthetic. Watch Serial Monitor on the computer. The sketch leaves the board's display unused.

~~~text
Scanning for 6 seconds...
BLE connected and subscribed.
Adapter setup OK. Requesting RPM and coolant...
RPM: 750.00
Coolant: 90 C
~~~

Use these three milestones to see how far you got.

1. **Connected** — The board found the adapter and subscribed to replies.
2. **Setup OK** — The adapter accepted all five startup commands.
3. **First reading** — A number means the sketch decoded a matching vehicle or simulator reply. It alternates requests with a half-second pause after each reply.

[Troubleshooting](#troubleshooting) · [Follow one exchange](#follow-one-exchange) · [Choose your level](#choose-your-level)

## Follow one exchange

Each command ends in a carriage return (\r). The adapter can split its answer across notifications. The sketch queues bytes until the **>** prompt, then processes the reply before sending another command.

Setup sends ATD (restore adapter defaults), ATE0 (echo off), ATL0 (linefeeds off), ATH0 (headers off) and ATSP0 (automatic protocol selection). Each must return OK, optionally preceded by its own echo.

| Request | Synthetic reply before prompt | Calculation |
| --- | --- | --- |
| 010C | 41 0C 0B B8 | (11 × 256 + 184) / 4 = 750 RPM |
| 0105 | 41 05 82 | 130 − 40 = 90 °C |

41 signals a Mode 01 response. The next byte identifies the PID. The decoder takes the first matching headerless line of the expected length. With headers disabled, ECU identity is unknown. A valid zero RPM is printed as zero. NO DATA or a malformed response produces an unavailable message.

## Troubleshooting

These messages apply to the serial starter. For the display see [gauge troubleshooting](PROTOTYPE.md#connection-status).

| Symptom | What to check |
| --- | --- |
| Serial Monitor is blank | Check the USB data cable, selected port, USB CDC setting and 115200 baud rate. Reset the board with the monitor open. |
| Adapter missing or duplicate | Check power, competing connections and exact name. Leave only one matching adapter advertising during the six-second scan. |
| Connection, write or subscription failure | Confirm the adapter is free and recheck UUIDs and properties. |
| Adapter setup failed | Check the printed command and reply. Unexpected text or a missing OK blocks polling. |
| PID unavailable | Check ECU power, protocol support and whether the PID is implemented. Polling continues after a complete reply. |
| Timeout, disconnect or lost bytes | The sketch stops to avoid mixing replies. Check the link and reset the board. The timeout is 30 seconds per command and the text limit is 255 bytes before the prompt. |

## Local checks

Run from the repository root with GCC or Clang. A successful compile exits silently. The tests use static assertions and need no board.

~~~sh
g++ -std=c++14 -Wall -Wextra -pedantic-errors -fsyntax-only tests/decoder.cpp tests/startup.cpp
~~~

[Decoder tests](tests/decoder.cpp) cover split replies, unit conversions, invalid data and buffer limits. [Startup tests](tests/startup.cpp) script the command sequence, delayed prompt and rejection paths. They do not simulate the BLE stack or elapsed time.

With Arduino CLI and the dependencies installed, compile without uploading.

~~~sh
arduino-cli compile --fqbn esp32:esp32:esp32s3 Elm327Ble
~~~

Serial starter hardware validation is pending. On a simulator, first confirm a blank name stops before scanning. Then configure one adapter, check both startup messages and compare the readings with known simulator values. Try NO DATA, a missing prompt and a disconnect separately. Reset after each stop.

## From the workbench

One detail worth a closer look is how the starter handles a reply split across two Bluetooth notifications.

| What arrives | What the [decoder](Elm327Ble/ElmReply.h) does |
| --- | --- |
| `41 0C 0B` | Keeps the partial reply and waits. |
| ` B8` followed by `>` | Recognizes the end of the reply and makes the full value available. |

Open the [split-reply test](tests/decoder.cpp) and look for `first` and `complete`. Those two lines recreate the split, so you can follow the same example from the diagram into the code.

## How I built this

I built the gauge and road-tested the earlier 02.4 D1 prototype. This repository now contains 02.4 D2. I used OpenAI Codex to help write and debug the software, run tests and prepare the documentation.

[Choose your level](#choose-your-level) · [Run tests](#local-checks)

## License

The [MIT License](LICENSE) applies only to the original ELM327 code and documentation in this repository. [Third-party materials and dependencies](THIRD-PARTY.md) retain their own licenses. The MIT grant excludes GC-3.5, brand assets, models and website assets.
