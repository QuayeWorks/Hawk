# QW Hawk v1.0 sensor checks

Use these checks on a stationary, unpowered propulsion system. The estimates are for bench inspection. They do not establish flight readiness, command actuators or trigger a return to home.

## Configuration

Copy [QWHAWK.INI](QWHAWK.INI) to the root of a FAT32 card. Start with the sample file. Keys are lowercase and values are numeric. Use `#` or `;` for comments. Unknown keys, malformed numbers and out-of-range settings invalidate the configuration. The [parser](Core/Src/config.c) lists every supported range. Do not carry over a previous board’s current scale, cell count, offsets or fence center without checking them.

| Input | Fresh data required | What to verify |
| --- | --- | --- |
| Dual IMU | Under 50 ms | With each face up, compare both accelerometers with gravity. Rotate each axis separately and compare gyro signs. |
| Dual pressure | Under 250 ms | Compare both pressures in still air. Set `p0` to local sea-level pressure in Pa for altitude. |
| Compass | Under 250 ms, valid attitude | Check cardinal directions and repeat after tilting the board. |
| GPS 1 and GPS 2 | Under 1.5 s | Feed each port a known GGA fix, then disconnect the selected receiver and observe the change. |
| PPM | Under 150 ms | Verify each channel moves independently and the RC flag clears when pulses stop. |
| Power ADC | Under 250 ms | Check voltage and current independently against meters. A full-scale reading invalidates the pair. |

## Interpreting the readings

The selected source stays in use while eligible. If two fresh IMUs differ by more than 0.35 g or 40 °/s in vector magnitude of the difference, the estimator rejects both. A pressure difference above 250 Pa also rejects both barometers. A single eligible source can be used after the other expires. Two sensors cannot identify the faulty member from disagreement alone.

IMU decoding assumes ±4 g and ±500 °/s. Set `gyro1_*` and `gyro2_*` to measured stationary biases in °/s. A small-angle complementary filter corrects roll and pitch from gravity only at 0.8–1.2 g. Yaw is relative, drifts over time and resets on reinitialization or a source change. Magnetic heading is a separate tilt-compensated estimate. The code assumes aligned sensor axes. Confirm physical orientation on the assembled PCB before relying on signs. Compass calibration subtracts `mag_bias_*` in raw counts and multiplies by `mag_gain_*` on each axis. No declination correction is applied.

Pressure readings outside 30,000–125,000 Pa or temperatures outside −40 to 85 °C are rejected. Filtered pressure altitude is measured in metres and vertical speed in m/s. Changing the selected barometer resets vertical speed.

H8 and H9 default to 57600 baud. Each supports 4800, 9600, 19200, 38400, 57600, 115200 or 230400. Position requires a checksummed NMEA GGA fix of quality 1–5. Defaults require six satellites and HDOP at most 2. Optional RMC supplies speed in m/s and course in degrees, which expire independently. The receiver selection uses eligibility and freshness. It does not compare coordinates across receivers.

The advisory fence defaults off. Before enabling it, set `lat` and `lon` in decimal degrees, `ground` in metres above mean sea level, `radius` in metres and `ceiling` in metres above that ground reference. A clear breach flag with no valid GPS fix means the fence cannot be evaluated.

PPM frames use 4–12 channels of 850–2150 µs each, separated by sync gaps of 3000–30000 µs. Echo distance uses 343 m/s and accepts round trips of 100–35000 µs. Zero denotes no usable echo.

## Power calibration

Both ADC inputs are 16-bit. The starting reference is 3.300 V. Voltage uses the measured ADC pin voltage times `divider` (11.74468). Current uses the current-sense pin voltage minus `zero` in volts, divided by `slope` (0.024479167 V/A). Negative results clamp to zero. The mAh counter skips gaps of 250 ms or more and includes only loads that pass through the shunt.

The default `cells=0` suppresses the battery health bit. Values 1–6 enable per-cell arithmetic and do not specify an electrical rating. The health bit requires core power and a fresh, valid reading at or above `warning` and no higher than 4.4 V per cell. Keep `critical` below `warning`. No automatic cutoff is implemented. Logging defaults off.
