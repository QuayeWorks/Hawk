/*
 * Cube Programmer
 * Copyright (c) 2025 QuayeWorks
 *
 * Licensed under the MIT License.
 * See Legacy-MIT.txt for details.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT ANY WARRANTY.
 */

#pragma once
/* Preserve the legacy bit positions on the wire. No flight-state transitions
 * are implemented in the QWH1 bench application. See PROTOCOL.md. */
#define FS_HEALTH_IMU_OK_BIT      (1u << 0)  /* usable attitude */
#define FS_HEALTH_COMPASS_OK_BIT  (1u << 1)  /* tilt-compensated heading */
#define FS_HEALTH_SONAR_OK_BIT    (1u << 2)  /* at least one usable range */
#define FS_HEALTH_GPS_OK_BIT      (1u << 3)  /* recent GGA meeting limits */
#define FS_HEALTH_RC_OK_BIT       (1u << 4)  /* recent valid PPM frame */
#define FS_HEALTH_BATT_OK_BIT     (1u << 5)  /* cell-count and voltage check */
#define FS_HEALTH_EKF_OK_BIT      (1u << 6)  /* reserved, always clear */
#define FS_HEALTH_BARO_OK_BIT     (1u << 7)  /* usable pressure */
#define FS_READY_BIT              (1u << 8)  /* reserved, always clear */
#define FS_ARMED_BIT              (1u << 9)  /* reserved, always clear */
#define FS_BATTERY_OK_BIT         (1u << 10) /* reserved, always clear */
