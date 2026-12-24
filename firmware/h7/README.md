# QW Hawk v1.0 · H7 bench firmware

[Board overview](../../README.md) · [Pin assignments](../../docs/Board-reference.md) · [Serial protocol](PROTOCOL.md) · [Calibration](SENSOR-NOTES.md) · [Dependencies](NOTICES.md)

**U1 · STM32H743IIT6 · hardware revision 4 · application 0.1.0.** The application reads sensors, compares independent data sources and reports electrical and timing diagnostics. QW Hawk v1.0 is the hardware version. This firmware is a development build for a stationary test fixture.

> [!WARNING]
> Disconnect propulsion, servos and other loads. Keep propellers off. Output tests can produce real pulses, and a reset can change pin states. Software timeouts rely on a running MCU. Use a current-limited supply, a scope and a physical disconnect. No arming, flight mixer, autopilot, return-to-home or automatic landing is implemented.

## What changed from Hawk H7

| Subsystem | Rev 4 implementation | Bench evidence to collect |
| --- | --- | --- |
| Clock and pins | 8 MHz X2, nominal 400 MHz CPU and 200 MHz timer clocks. PE8 and PE9 now select the two IMUs. | Verify frequency and both select lines. The older Bluetooth pin assignments conflict with these lines. |
| Motion | U5 on SPI1 and U8 on SPI4. Compare data, count both interrupts, reject conflicting pairs. | Confirm axis signs, physical orientation, bias and single-device operation. |
| Pressure and compass | U6 and U9 on separate I²C buses, U7 on I²C4. Pressure is polled to leave EXTI0 available for sonar. | Compare paired pressures, tilt response and heading against a reference. |
| Storage | PG12 active high with 35 ms debounce. Four-bit SDMMC1 and FatFs. | Check insertion, mount, logging, clean eject and PC readback individually. |
| Power | PB6 enables the monitor. ADC3 reads PH2 and PC0. PA4 senses the core supply. PI4–PI7 control switched rails. | Compare ADC values with a meter. Verify power and polarity at each connector under controlled loads. |
| Navigation and telemetry | Two NMEA inputs, companion and radio MSP reads, USB serial diagnostics and passive 500 kbit/s classic CAN. | Confirm routing, baud rates and position expiry. Capture CAN on an already functioning bus. |
| I/O | PPM monitoring, four ultrasonic ranges, manual I²C3 discovery and scope checks for M1–M8 and S1–S4. | Check channel order and pulse timing unloaded, then verify timeouts. |

The port reuses the H743 startup and system code. It replaces legacy Bluetooth, OSD and menu assumptions with Rev 4 peripherals and a serial console. Legacy settings and flight state transitions are excluded. The earlier hardware manual covers the electronics. This directory describes the subsequent H7 development work.

## Build from the repository root

Use a Linux or WSL shell with GNU Make, a host C compiler, Python 3, GNU Arm Embedded GCC, Arm binutils and newlib including its hard-float Cortex-M7 multilib. The tested compiler was `arm-none-eabi-gcc` 14.2.1. Required HAL, CMSIS and FatFs source files are included. The [probe](../BUILD.md) has a separate build and C library.

```sh
python3 tools/verify_repo.py
make -C firmware/h7 test
make -C firmware/h7 clean
make -C firmware/h7 -j4
arm-none-eabi-size firmware/h7/build/QW-Hawk-H743-Rev4.elf
```

The [Makefile](Makefile) produces `.elf`, `.map`, `.hex` and `.bin` files in `firmware/h7/build/`. The [linker script](STM32H743IITX_FLASH.ld) starts at `0x08000000` and assumes direct boot with no H7 bootloader offset. It places the initial stack at `0x20020000`. The build timestamp is exposed in MSP. For byte comparisons use the same toolchain and export the same `SOURCE_DATE_EPOCH` before both clean builds.

`make test` exercises the host-side algorithms and serial parser with simulated input. It creates `build/status.json` for the [AERO adapter test](../../integration/aero/README.md). No hardware is connected during these tests. The build does not measure oscillator startup, bus timing, ADC calibration, input protection or thermal behavior.

## First connection after programming U1

1. Verify the exact processor, boot configuration, flash map and backup before programming U1 with an H743-capable SWD tool. The GD32 installation utility writes only U2. The `h7` check halts U1. Reset U1 or power-cycle after that check.
2. With power removed, set H1 2–3 for normal flash boot and P1 3–4 plus 5–6 for serial. P1 7–8 and 9–10 route SWD. Inspect the [bridge map](../../docs/Board-reference.md) first.
3. Start with PCB1 alone over USB. Open the Hybridlink COM port at **115200 8N1**, no flow control. Send `QW STATUS` followed by Enter. Confirm `QWH1`, `bench` and `armed=false`. Check the two IMUs, both pressures, heading validity and error counts.
4. With a spare FAT32 card, use the sample [QWHAWK.INI](QWHAWK.INI). Keep logging disabled for the first mount. Confirm the switch, mount and configuration states separately. Issue `QW EJECT` and wait for `OK` before removal.
5. Follow the [hardware manual](../../docs/QW-Hawk-v1.0-Hardware-Manual.pdf#page=14) before adding PCB2. Measure unloaded rail voltages. PCB2 H8–H10 require the NAV rail. Its software request expires after 30 seconds. A cold GNSS receiver may need longer, so use a known NMEA source to test routing.
6. Use the [serial reference](PROTOCOL.md) for deliberate scope and storage tests. Logging appends `HAWK.CSV` at a target 10 Hz with periodic synchronization. Card access can delay foreground processing. The card is never formatted automatically.

A rejected or missing settings file leaves the previous in-memory configuration active. Power up with no card for compiled defaults. Defaults disable logging, the advisory fence and cell-count health checks. A rail request is a command. Only a measurement confirms actual output.

## Source map

| File | Responsibility |
| --- | --- |
| [main.c](Core/Src/main.c) and [board.c](Core/Src/board.c) | Startup, time base, bus setup and scheduler |
| [sensors.c](Core/Src/sensors.c) and [processing.c](Core/Src/processing.c) | Device setup, sampling, comparison, NMEA and estimates |
| [io.c](Core/Src/io.c) | Power control, pulse capture, ultrasound, ADC and bounded scope tests |
| [storage.c](Core/Src/storage.c) and [config.c](Core/Src/config.c) | SD, settings and log lifecycle |
| [link.c](Core/Src/link.c) and [protocol.c](Core/Src/protocol.c) | Serial transport, console permissions, MSP and JSON |
| [native.c](tests/native.c) and [protocol_test.c](tests/protocol_test.c) | Host tests and simulated serial traffic |
