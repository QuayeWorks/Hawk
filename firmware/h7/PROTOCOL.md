# QW Hawk v1.0 serial reference

The H743 bench application answers requests. It sends no unsolicited stream. All ports use 8 data bits, no parity, one stop bit and no flow control. Pins in the table are named from the H743 side.

| Port | TX / RX | Default baud | Traffic |
| --- | --- | ---: | --- |
| USART1 via Hybridlink | PB14 / PB15 | 115200 | Console text and read-only MSP v1 |
| USART2 | PD5 / PD6 | 115200 | Read-only MSP v1 |
| UART8 | PE1 / PE0 | 115200 | Read-only MSP v1 |
| USART3 | PD8 / PD9 | 57600 | GNSS 1 NMEA input |
| USART6 | PC6 / PC7 | 57600 | GNSS 2 NMEA input |

PCB2 H8, H9 and H10 share 5V_NAV. Their UART pins stay disconnected in firmware until the NAV rail is requested. Follow the bench precautions below before enabling it. Set the entire mask with `QW BENCH` followed by `QW RAIL 8` for NAV alone. Power for the ports requires PCB2. The request expires after 30 seconds, which may be too short for a cold satellite fix. Use a known NMEA test source for the initial check.

Connect a single terminal to the Hybridlink serial port with the UART path fitted. Send `QW STATUS` with Enter. Expect one JSON line containing `"board":"QWH1"` and `"armed":false`. Wait for the full answer before polling again. Start at 2 Hz. A serial bridge can forward any console command, so keep USART1 on a trusted bench connection.

## Console

Use uppercase ASCII, single spaces, at most 63 characters per line and a CR, LF or CRLF terminator. Finish each line within 2 seconds. Text and MSP share USART1. Close the terminal before starting a second application on that port.

| Request | Result |
| --- | --- |
| `QW HELP` | Command summary |
| `QW STATUS` | One complete schema 1 record |
| `QW LEGACY` | `HS:00000009` style hexadecimal health mask, followed by `ATT:-1.20,5.30,90.00` style roll, pitch and relative yaw in degrees when attitude is valid |
| `QW STOP` | Stops test PWM, clears the switched rail mask and cancels the bench permit |
| `QW LOG OFF` | Closes the log |
| `QW EJECT` | Stops storage access. Wait for OK before removing the card |
| `QW BENCH` | Permits a single action from the next table for 5 seconds |

**Use only on a secured test fixture.** Remove propellers and disconnect ESCs, motors and servos. Check signals with an oscilloscope. Verify rail voltages and allowable load before attaching peripherals. The permit limits accidental commands. Anyone with USART1 access can request one. A line containing an MSP request cancels the permit.

| One permitted action | Limits |
| --- | --- |
| `QW RAIL 2` | Sets the entire rail mask. Add AUX 1, servo 2, sonar 4 and NAV 8 as needed. Decimal 0–15. Stops PWM and starts a 30 s rail timeout |
| `QW TEST M 1 1000` | M1–M8, 1000–1050 µs at 50 Hz |
| `QW TEST S 1 1500` | S1–S4, 1000–2000 µs at 50 Hz. Set the servo rail first and request another permit |
| `QW LOG ON` | Starts a CSV log on a mounted card |
| `QW SCAN` | Probes external I²C3 addresses. Check connected devices tolerate an address scan first |

A test drives one channel for up to 500 ms. An overlapping test is refused. Expect `OK` or an `ERR` line. If a reply gets lost, issue `QW STOP` and check status before retrying. The software timeouts depend on a functioning clock and interrupt system. Keep a physical power disconnect available.

## Status schema 1

The arrays have a fixed field order. Use health, validity and age before displaying measurements. An unavailable source can retain its last numbers. The board never declares flight readiness.

| Fields | Units and interpretation |
| --- | --- |
| `ms`, `seq`, `loop_us` | Uptime in milliseconds, sequence counter and loop interval in microseconds |
| `health` | Bits 0–5 indicate IMU, magnetic heading, any sonar, GNSS, PPM and battery checks. Bit 7 indicates barometer. Bits 6, 8 and 9 for EKF, ready and armed stay clear |
| `error`, `drops` | Initialization fault mask for I²C1–4, SPI buses, ADC and CAN in bits 0–7 respectively. Aggregate UART losses and refused TX frames |
| `src`, `conflict`, `delta` | Selected IMU, barometer and GNSS indices (0, 1 or 255 unavailable). IMU and barometer disagreement flags. Differences in g, °/s and Pa |
| `att`, `heading`, `alt` | Roll, pitch and relative yaw in degrees. Magnetic validity and degrees. Barometric altitude in m and vertical velocity in m/s |
| `imu`, `baro`, `mag` | Each sensor record starts with ID, online flag, sample count, fault count and age in ms. Each IMU adds XYZ g then XYZ °/s. Each barometer adds Pa and °C. Magnetometer adds XYZ counts |
| `gps` | Per receiver, sentence count, bad count, GGA age in ms, quality, satellites, HDOP, signed latitude and longitude × 10⁷, altitude in m, speed in m/s, course in degrees and motion-valid flag |
| `power` | Core power indication, ADC validity, two raw ADC codes, volts, amps, mAh, configured cell count (0 unknown) and switched rail mask |
| `sd` | Card indication, state (0 empty, 1 mounted, 2 error, 3 ejected), logging flag, rows and configuration state (0 defaults, 1 loaded, 2 rejected) |
| `can`, `echo_mm`, `ppm` | CAN monitor initialized, received count and last ID. Front, left, down, right range in mm (0 unavailable). Last PPM frame in µs |
| `motor_us`, `servo_us` | Eight motor and four servo commands in µs. Zero indicates inactive |
| `events`, `i2c3`, `fence_enabled`, `fence` | Two IMU interrupt counts then two barometer read counts. I²C address A acknowledged if word A / 32 has bit A % 32 set. Fence enabled and advisory breach flags. Only evaluate when enabled with a valid position |

## MSP v1 for AERO integration

Use binary `$M<` followed by length, command, payload and a one-byte XOR over length, command and payload. Send empty requests. Replies use `$M>` on success and `$M!` with zero length on unsupported commands, unavailable data or any nonempty request. Bad checksums are ignored. A gap of 100 ms expires an incomplete frame. Multibyte numbers are little-endian.

For example, send `24 4D 3C 00 02 02` in hex to query the firmware identity. Expect `24 4D 3E 04 02 51 57 48 4B 03` for `QWHK`.

| IDs | Reply |
| --- | --- |
| 1, 2, 3, 4, 5, 10, 160 | API layout 1.45, QWHK variant, firmware 0.1.0, QWH1 board revision 4, build time, board name, 96-bit UID |
| 58 | Downward range in cm when available |
| 101, 150 | Status and extended status. Arming disabled, no active modes, unavailable load metrics zero. QWHK disable bit 0 means bench lock |
| 102 | XYZ acceleration at 4096 counts/g, angular rate in °/s and compass counts (zero without valid heading) |
| 103, 104, 105 | Servo slots (four used), motor channels and fresh PPM channels in µs |
| 106 | GNSS fix, satellites, signed coordinates × 10⁷, nonnegative altitude in m, speed in cm/s, course in tenths of a degree, unavailable PDOP zero. No fix gives a zero record |
| 108, 109 | Roll and pitch in tenths of a degree, relative yaw in degrees. Barometric altitude in cm and climb in cm/s |
| 110, 130 | Analog and battery state. Use the trailing centivolt field for voltage. Current in centiamps. Capacity and RSSI unavailable |
| 116, 119 | ARM mode name and ID. Always inactive |

This interface implements only the listed reads. AERO may require a source update to accept QWHK and handle missing commands. Windows application compatibility has not been verified. There is no MSP configuration, arming, motor control, flash or passthrough command.

Run `sh tests/test-link.sh` from this directory with a host C compiler and Python 3. It exercises the real parser, serialization and command routing with simulated UART callbacks. The resulting example in `build/status.json` uses synthetic readings. Electrical behavior, interrupt timing, ADC calibration and actuator safety require independent hardware checks.
