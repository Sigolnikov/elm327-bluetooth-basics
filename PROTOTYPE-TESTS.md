# RoundGauge 02 checks

**Prototype 02 was flashed and responded at boot.** The owner reported a responsive touchscreen demo on prototype 01 only. Display and touch checks for 02 and live vehicle testing remain pending. The tests below run offline.

## Reproduce the tests

From the repository root, use a C++14 compiler and Python 3.

~~~sh
g++ -std=c++14 -Wall -Wextra -pedantic-errors -fsyntax-only tests/decoder.cpp tests/startup.cpp tests/gauge.cpp tests/prototype02.cpp
python tests/worker.py
~~~

- 120 assertions passed with Xtensa GCC 14.2.0 (2601). The [02 checks](tests/prototype02.cpp) cover protocol selection, multiple responders, numbered CAN frames, legacy padding, negative replies, units, pressure bounds, stale data, navigation, confirmation and session expiry.
- [Worker simulation](tests/worker.py) compiles the diagnostic functions from Live.h with a fake BLE transport. All 15 scenarios passed, including one-shot clearing, missing acknowledgement, rescan, disconnect, duplicate ticket and blocked preflight. Pass the compiler executable as the first argument if needed.
- The [build](PROTOTYPE.md) used 627,923 bytes of sketch storage and 36,736 bytes of static RAM. The 434,312-byte framebuffer is allocated separately in PSRAM. The linker map selected qio_opi. The local binary used GCC file prefix mapping for C and C++ to remove the home path.
- Both image checksums and validation hashes passed esptool 5.3.1. The 16 MiB image matched bootloader at 0x0, partition table at 0x8000, OTA initialization at 0xe000 and application at 0x10000. Arduino's QIO 80 MHz preset uses DIO in the image header and a QIO bootloader.
- Software previews checked the layout with sample and extreme values. Radio, touch reports, persistence, real protocol behavior and physical display remain unverified for this version.

## Bench checklist

1. Boot the merged image and check DEMO with USB-C down. Swipe both ways, toggle each unit, reboot and verify persistence. Toggle Boost off and check both swipe directions skip it. Verify the four original pages and quad.
2. On Stored DTCs in Demo, tap Scan, Next and Clear. Exercise cancel, timeout, movement, early release and a separate steady hold. Only a completed hold should remove the sample codes. Return to Demo after a restart to see them again.
3. With a simulator, verify that the adapter picker requires Use, rejects duplicates and permits a return to Demo. In live mode check settings while disconnected. No synthetic reading should appear. Verify automatic recovery on reconnect.
4. Simulate 750 RPM, 100 km/h, 90 °C coolant and −10 °C intake. Expect 62 mph, 194 °F and 14 °F after switching. MAP 150 and BARO 100 kPa give 0.50 bar or 7.3 psi. MAP 50 gives −0.50 bar or −7.3 psi. Test NO DATA, 255 kPa, a stale pair and unsupported masks. Confirm no 0100, 0120, 010B or 0133 polling with Boost disabled.
5. **Use a scripted simulator only for clear tests.** Verify that scanning never transmits 04. Return nonzero speed, missing RPM, a dropped link and a rejected acknowledgement separately. Check that no clear is replayed. A valid 44 should lead to one new stored-code scan.

## Limits

Only ASCII ELM327 BLE write/notify is supported. Initialization sends ATD, ATE0, ATL0, ATH0 and ATSP0. Each gauge takes the first matching headerless response. The visual tick scales saturate at 8,000 RPM, 200 km/h, 130 °C coolant and 100 °C intake. Numbers use the selected units. There are no warning thresholds or automatic screen sleep.

The decoder requires ATDPN protocol 1–5 for fixed seven-byte legacy responses or 6–9 for count-prefixed CAN payloads. It accepts sequential ELM numbered frames with an explicit length. Interleaved frames, unsupported formats, malformed replies, over 32 unique codes or more than 767 reply characters cannot yield a verified result. Codes are deduplicated without ECU attribution. There is no manufacturer-specific, pending, permanent or all-module scan. No code descriptions are supplied.
