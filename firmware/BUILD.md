# QW Hawk probe build

**Target** is the QuayeWorks QW Hawk v1.0 flight controller, USB Rev 4, PCB1 U2. The part is a GigaDevice GD32F103CBT6, LQFP48, Arm Cortex-M3. This independent port is a bench candidate. Use the [flashing guide](../docs/QW-Hawk-Hybridlink-Flashing-Guide.pdf) for first installation by serial wire debug.

## Rebuild the supplied binary

The build uses a GNU/Linux shell, GNU Make, Python 3 and Debian arm-none-eabi packages. It was compiled with GCC 14.2.1 (20241119), GNU binutils 2.44 and picolibc-arm-none-eabi 1.8.10. The build uses the Thumb v7-M software floating-point multilib. Different tool versions may produce different code. All project source dependencies used by the build are included. No Git submodule initialization is required.

From the top level of the extracted package, with the Debian tools installed and on PATH, run the following.

```sh
make -C firmware/source clean
make -C firmware/source -j4 all
cmp firmware/source/build/hybridlink-full.bin firmware/QW-Hawk-GD32F103CBT6.bin
sha256sum firmware/source/build/hybridlink-full.bin
python3 tools/hawk.py check
```

If the C library is installed elsewhere, set `PICO` to the directory containing `picolibc.specs`, `include` and `lib/thumb/v7-m/nofp` before building. The default is `/usr/lib/picolibc/arm-none-eabi`. Do not flash an intermediate ELF or an unstamped application binary. The final image includes the loader, erased settings and the stamped application.

| Property | Release value |
| --- | --- |
| File | `QW-Hawk-GD32F103CBT6.bin` |
| Start / end exclusive | `0x08000000` / `0x0800BCC0` |
| Size | 48,320 bytes |
| SHA-256 | `fff42ad48c13603a8a3a046e4276436ccb10fd525f4b9c9da9fa3f39dfd28972` |
| Loader | 11,180 bytes within 15 KiB |
| Settings | 1,024 bytes at `0x08003C00`, erased on full install |
| Application | 31,936 bytes at `0x08004000` |
| Stack top | `0x20004FF0` with 16 bytes reserved for the loader mailbox |
| Application static RAM | 17,212 bytes. 3,252 bytes remain below the mailbox for stack growth. This is a link-time margin, not a stack high-water measurement |

The release utility pins this specific binary by hash. A rebuilt image from modified code needs separate review, a new hash and fresh tests.

## Hardware port

| Signal | GD32 pin | Detail |
| --- | --- | --- |
| Crystal | PD0, PD1 | X3 at 8 MHz. PLL ×9. AHB 72 MHz, APB1 36 MHz, APB2 72 MHz, USB 48 MHz |
| USB | PA11, PA12 | D− and D+. TinyUSB uses the compatible FSDEV register layout |
| D+ attach | PA15 | Open drain. Hold low to detach. Release through R23 to U13 and Q1. VBUS also gates attachment |
| Probe programming input | PA13, PA14 | TP1 SWDIO, TP2 SWCLK, ground TP5 |
| Target SWD | PB13, PB14, PB12 | H7 clock, data drive and data sense through R15 respectively |
| Target reset | PB0 | Open drain through P1.14 |
| Serial console | PA2, PA3 | GD32 USART1 TX and RX. P1.4 and P1.6 |
| Trace | PA10 | GD32 USART0 RX on P1.12. 3 KiB trace ring |
| Voltage monitor | PA0 | Local +3.3 divided by two. No independent donor-to-target voltage sense |
| Status | PA9 | High lights red, low lights green. The upstream color name LED_BLUE selects physical green LED3 |

The build flags select a GD32F10x medium-density target. The STM32F1 macros select TinyUSB's compatible peripheral implementation. Hardware-specific initialization and pin definitions are in [the GD32 port](source/port/gd32f103/hal.c) and [the board header](source/boards/hawk/board.h). The pin assignment differs from generic F103 probes.

The default mode implements the ST-Link-compatible protocol with CDC serial, `0483:3752`. CMSIS-DAP v2 and J-Link-compatible modes are compiled in and exercised via simulated saved settings. The installation instructions assume the default mode. WCH support, mass storage and the vendor firmware updater are excluded. Do not allow vendor software to update this probe. A 1 MHz nominal SWD request limit is used for the probe’s output. Measured bus rate, trace performance and host interoperability remain unverified.

## Loader and recovery

The loader checks vector bounds, an HLNK marker, the QWH4 board tag, application size and CRC32. The checksum detects corruption and does not authenticate the sender. The inactive loader path retains the GD32’s SWD pads. A missing or invalid application, or a valid mailbox request, enters a DFU-only recovery interface, `0483:3748`. A vendor utility may misidentify that USB ID.

The loader writer is restricted to application space. The running application writer is restricted to the 1 KiB configuration page. For this release use the documented full SWD installation for recovery. Keep the original private backup. Avoid writing a raw full image at the application offset. The flash utility never requests option-byte changes or mass erase.

## Verification performed

- A clean build of the packaged source matched the release binary byte for byte. The link map, vectors, stack reservation, size, default configuration, board stamp and CRC were checked.
- Python with Unicorn 2.1.4 and pyelftools 0.33 executed the compiled loader and application until the first TinyUSB task. The harness supplies clock-ready status, virtual time and example density and UID data. It calls compiled descriptor functions for the default, CMSIS-DAP and J-Link modes and recovery for a mailbox request, missing image and a deliberately corrupted image.
- The emulator calls the compiled version and mode commands. A simulated target returns bits on PB12. Cases cover a valid read, wrong parity, WAIT, FAULT and no acknowledgement. The register tests check that PB14 releases and then restores its output. Invalid writes outside the allowed ranges were rejected.
- OpenOCD 0.12.0 parsed the SWD configurations offline. A simulated target in its Jim Tcl interpreter exercised wrong core, density, device, UID, option error, protection and backup mismatch cases before a write. Python also rejected a corrupted image and unexpected readback changes.

Repeat after compiling, with optional test packages installed. The test harnesses need no hardware. Run Python without optimization so assertions remain active.

```sh
python3 -m pip install unicorn==2.1.4 pyelftools==0.33
python3 firmware/source/tests/emulate.py
python3 -B tools/test_hawk.py
```

The tests do not establish real oscillator startup, USB packet exchanges, electrical timing, programming of a GD32 by a particular donor, actual H7 communication, on-chip flash endurance or operation in flight. The host uses OpenOCD’s STM32F1-compatible driver with conservative GD32 identification checks. If identification fails, stop and retain the log. A supported external GD32 probe may be necessary.

## Upstream and notices

- [STM32World Hybridlink 0.9.9](https://github.com/STM32World/hybridlink/tree/bb073d41d6d29b8f3b51692bb940fcb8ae2146bd) · [MIT license](source/LICENSE). Hawk-specific target, loader, settings bounds, descriptors, build and tests are included here.
- [TinyUSB](https://github.com/hathach/tinyusb/tree/26adc208a2bf6a6b3e582c1d72867008f1fbb3b1) · [MIT license](source/lib/tinyusb/LICENSE). The files needed by this target are vendored.
- [Picolibc package notices](Picolibc-Notices.txt) cover the linked library.
- Hardware reference sources are linked in both PDFs. The included firmware licenses pertain to their respective code. They do not assign a USB vendor ID or set license terms for the board design.

The compatibility modes use upstream third-party VID/PID values and protocol names. This independent development build is not issued by ST, Arm, SEGGER or GigaDevice. Obtain appropriate USB identifiers and check host-tool permissions before public hardware distribution.
