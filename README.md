# QuayeWorks QW Hawk v1.0

![QW Hawk flight controller and power board, shown from their component sides](docs/images/QW-Hawk-v1.0.png)

**QW Hawk is a two-board flight controller built around the STM32H743IIT6.** The upper board handles sensing, logging and communications. The lower board supplies five power rails and connects peripheral equipment. Two rear headers carry 48 contacts between the 100 mm boards.

[Hardware manual](docs/QW-Hawk-v1.0-Hardware-Manual.pdf) · [Wiring reference](docs/Board-reference.md) · [Pin map](hardware/Pad-map.csv) · [Flashing guide](docs/QW-Hawk-Hybridlink-Flashing-Guide.pdf) · [QuayeWorks AERO](https://github.com/QuayeWorks/Aero)

> [!IMPORTANT]
> **Hardware v1.0 · USB Rev 4 · Bench testing only.** The H7 application starts disarmed and has no flight arming path. Electrical limits, sensor orientation, actuator mapping and behavior on the assembled stack still require measurement. Remove propellers and disconnect propulsion before bench work.

## Start here

| I want to… | Open |
| --- | --- |
| Understand how the boards work | [20-page hardware manual](docs/QW-Hawk-v1.0-Hardware-Manual.pdf) |
| Wire a receiver, GPS, CAN device or servo | [Connector maps and pin assignments](docs/Board-reference.md) |
| Check diode orientation or microSD detection | [Four-page illustrated circuit review](docs/QW-Hawk-Circuit-Review.pdf) |
| Program the onboard debug probe | [GD32 installation guide](docs/QW-Hawk-Hybridlink-Flashing-Guide.pdf) |
| Build and test the H7 application | [H7 project](firmware/h7/README.md) · [Serial commands](firmware/h7/PROTOCOL.md) |
| Check AERO support | [AERO integration status](integration/aero/README.md) |

## The two boards

| PCB1 · Flight controller | PCB2 · Power and I/O |
| :---: | :---: |
| [![Flight controller, USB-C edge facing forward](docs/images/Hawk-Flight-3D.png)](docs/images/Hawk-Flight-Controller.png) | [![Power board, component side](docs/images/Hawk-Power-3D.png)](docs/images/Hawk-Power-Board.png) |
| [Component map](docs/images/Hawk-Flight-Controller.png) · [USB probe](docs/images/Hawk-Probe-3D.png) | [Component map](docs/images/Hawk-Power-Board.png) · [Top view](docs/images/Hawk-Power-Top-3D.png) |

Select either board to see its labeled connector map. The [exploded view](docs/images/Hawk-Stack-3D.png) shows how the rear connectors face one another. The [render notes](docs/Render-notes.md) identify the U3 model scale correction and the missing U14, H15 and H16 bodies.

### Sensing and logging

| Function | Installed hardware | Signal path |
| --- | --- | --- |
| Acceleration and rotation | 2 × LSM6DS3TR-C | Independent SPI1 and SPI4 buses, each with a dedicated select and interrupt |
| Pressure and temperature | 2 × BMP580 | Separate I²C1 and I²C2 buses at address `0x46` |
| Magnetic field | QMC5883P | I²C4 at `0x2C` |
| Removable storage | TF-001B microSD | Four SDMMC1 data lines and a mechanical switch on PG12 |
| Input power | INA240A2, 0.5 mΩ shunt and voltage divider | PB6 enables the PH2 voltage and PC0 current paths |

The two IMUs and two barometers can be compared independently. They share the H7 and the 3.3 V supply, so a common power fault can affect both. The current monitor sees only current passing through the shunt.

### Inputs, outputs and power

- **PCB1** carries eight ESC signal outputs, a PPM input, a companion UART, CAN and two external headers on one I²C3 bus. The ESC headers carry logic and ground. Power the ESCs separately.
- **PCB2** adds four buffered servo outputs, four ultrasonic ports, two navigation UARTs and a telemetry UART. The core 5 V rail is always enabled with adequate input. Four active-low controls request auxiliary 12 V, servo 5 V, sonar 5 V and navigation 5 V.
- **USB-only development** powers the flight controller and probe. The PPM receiver supply and powered expansion ports depend on PCB2. A rail LED shows the command state. Verify actual output voltage with a meter.

## Firmware and AERO

| On PCB1 | Purpose | Project |
| --- | --- | --- |
| **U1 · STM32H743IIT6** | Runs the sensor, logging and diagnostic application | [H7 firmware](firmware/h7/README.md) |
| **U2 · GD32F103CBT6** | Hosts the USB debug probe and serial bridge | [Hybridlink build](firmware/BUILD.md) · [U2 binary](firmware/QW-Hawk-GD32F103CBT6.bin) |

The [H7 bench application](firmware/h7/README.md) compares sensor pairs, reads two NMEA receivers, monitors PPM and classic CAN, and can log to microSD. The [AERO adapter](integration/aero/README.md) decodes read-only diagnostics. Integration with the Windows app still needs a local build and a hardware test.

USB-C connects directly to U2. The P1 jumpers route debug and serial signals to U1. The [first-installation guide](docs/QW-Hawk-Hybridlink-Flashing-Guide.pdf) uses an older Hawk H7 as the programmer. Check chip markings and remove power before changing jumper positions.

> [!WARNING]
> The GD32 binary and the `install` command in `tools/hawk.py` are for U2 only. The `h7` command checks the H7 connection and halts U1. It does not install the H7 application.

## Bench checks

[![PCB2 diode stripe map and PCB1 card-detect measurement points](docs/images/QW-Hawk-Bench-Checks.png)](docs/QW-Hawk-Circuit-Review.pdf)

1. With power disconnected and capacitors discharged, verify all five PCB2 diode bands face pad 1. The library pin names are reversed. The copper and package markings agree.
2. With PCB1 powered by USB alone, measure R30 pad 2 against TP5. Expect near 0 V with an empty slot and near 3.3 V with a card seated. LED1 indicates insertion. Verify storage separately with a write and readback test.
3. Complete the [manual’s commissioning sequence](docs/QW-Hawk-v1.0-Hardware-Manual.pdf#page=14) before attaching loads. The `+25.0_IN` label alone does not establish a safe pack voltage or current rating.

## Verify a download

Extract the complete repository. From the folder containing this README, run `python3 tools/verify_repo.py` or `py -3 .\tools\verify_repo.py` on Windows. The [checker](tools/verify_repo.py) verifies the original files and local Markdown links without connecting to the board. Intentional edits change the corresponding checksums.

## Design files and credits

[Components](hardware/Components.csv) · [Pad map](hardware/Pad-map.csv) · [Stack pinout](hardware/Stack.csv) · [Hole locations](hardware/Holes.csv) · [Rendering gallery](docs/images/) · [Checksums](SHA256SUMS)

QuayeWorks designed QW Hawk. The probe uses [Hybridlink](https://github.com/STM32World/hybridlink) and [TinyUSB](https://github.com/hathach/tinyusb). See the [probe notices](firmware/BUILD.md) and [H7 dependency notices](firmware/h7/NOTICES.md) for license details. The companion application is maintained in [QuayeWorks/Aero](https://github.com/QuayeWorks/Aero).
