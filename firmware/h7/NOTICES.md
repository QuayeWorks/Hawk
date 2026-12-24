# H7 software provenance

The H7 development project started with the QuayeWorks Hawk H7 application for STM32H743IIT6. It retains the STM32 startup, system initialization, parts of the C runtime and the original health-bit convention. Its geofence helper now uses relative altitude. Sensor, timing, I/O, configuration and communications paths have been reworked for the Rev 4 layout.

| Component | Source revision | Notice |
| --- | --- | --- |
| Original Hawk H7 code carrying the MIT notice | [QuayeWorks/Hawk-H7](https://github.com/QuayeWorks/Hawk-H7) | [QuayeWorks MIT notice](Legacy-MIT.txt) |
| STM32H7 HAL drivers | [v1.11.5](https://github.com/STMicroelectronics/stm32h7xx-hal-driver/tree/57ed86b4c358e2333a71fd895b17f1ccdb68739e) | [License](vendor/hal/LICENSE.md) |
| STM32H7 device definitions | [v1.10.6](https://github.com/STMicroelectronics/cmsis-device-h7/tree/e8d40ae6e2fa06afe5b46d24756f141b363342a7) | [License](vendor/device/LICENSE.md) |
| Arm CMSIS Core headers | [5.9.0](https://github.com/ARM-software/CMSIS_5/tree/2b7495b8535bdcb306dac29b9ded4cfb679d7e5c) | [License](vendor/arm/LICENSE.txt) |
| FatFs R0.16 | [STM32 middleware](https://github.com/STMicroelectronics/stm32-mw-fatfs/tree/620520d23f72b49503f7cd030a14197a3598a36a) | [License](vendor/fatfs/LICENSE.md) and the ChaN notice in [ff.c](vendor/fatfs/ff.c) |

Only the required portions of upstream packages are bundled. Preserve the file-level notices. Check the distribution terms for the compiler runtime when distributing compiled images. The original MIT license applies to the legacy material bearing that notice. This document assigns no new license to other project files, logos, board artwork or the separate AERO product.

## Engineering references

- [STM32H743 datasheet](https://www.st.com/resource/en/datasheet/stm32h743ii.pdf) and [RM0433](https://www.st.com/resource/en/reference_manual/rm0433-stm32h742-stm32h743753-and-stm32h750-value-line-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)
- [LSM6DS3TR-C](https://www.st.com/resource/en/datasheet/lsm6ds3tr-c.pdf), [Bosch BMP5 SensorAPI register definitions](https://github.com/boschsensortec/BMP5_SensorAPI/blob/master/bmp5_defs.h) and [QMC5883P reference](https://github.com/adafruit/Adafruit_QMC5883P)
- [MSP message identifiers](https://github.com/betaflight/betaflight/blob/4.5.2/src/main/msp/msp_protocol.h) for message layout interoperability. This application reports its own variant.
- [Board wiring](../../docs/Board-reference.md) and [probe notices](../BUILD.md)
