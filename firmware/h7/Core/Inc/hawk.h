#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* All state shared with the UI is physical data or explicitly marked invalid.
 * Angular units are degrees, pressure Pa, altitude m, position signed E7. */
typedef struct {
    uint8_t cells, gps_min;
    uint32_t baud[2];
    float vref, divider, zero, slope, warning, critical, p0, hdop;
    float mag_bias[3], mag_gain[3], gyro_bias[2][3];
    double lat,lon;
    float radius, ceiling, ground;
    bool fence, logging;
} Config;
typedef struct {
    uint32_t at, samples, faults;
    uint8_t id;
    bool online;
} Sensor;
typedef struct {
    Sensor s;
    float a[3],g[3];
} Imu;
typedef struct {
    Sensor s;
    float pa, temp;
} Baro;
typedef struct {
    uint32_t time, sentences, bad;
    int32_t lat,lon;
    float altitude,hdop,course,speed;
    uint8_t sats,quality;
    char line[106];
    uint8_t n;
    uint32_t motion_ms;
    bool motion_ok;
} Gps;
typedef struct {
    float roll,pitch,yaw,tilt,rate;
    uint32_t us;
    bool initialized;
} Attitude;
typedef struct {
    uint16_t staged[12],channel[12];
    uint8_t n,count;
    uint32_t last,frames;
    bool sync,invalid;
} Ppm;
typedef struct {
    uint32_t now, health, hw_error, uart_drop, can_frames, can_id, sd_rows;
    uint32_t pulses[4], ext_mask[4], seq, last_adc, last_mag, loop_us, uid[3];
    uint16_t motors[8], servos[4], sonar[4], adc[2];
    volatile uint8_t rails; /* updated by the SysTick rail cutoff */
    uint8_t sd,selected_imu,selected_baro,selected_gps,config_state;
    bool inserted,core_power,adc_ok,imu_conflict,baro_conflict,fence_breach;
    bool heading_ok,can_ok,log_on,sd_inhibit;
    Imu imu[2];
    Baro baro[2];
    Sensor mag;
    int16_t field[3];
    float heading,pressure,altitude,vz,volts,amps,mah;
    float imu_dg,imu_da,baro_dp;
    Attitude attitude;
    Gps gps[2];
    Ppm ppm;
    Config cfg;
    /* Per-board estimator state. These fields are never serialized directly. */
    uint32_t attitude_seq, pressure_seq, pressure_ms;
    bool pressure_init;
} Hawk;
enum { NO_SOURCE=255, SD_EMPTY=0, SD_MOUNTED=1, SD_ERROR=2, SD_EJECTED=3 };
enum { AUX=1, SERVO=2, SONAR=4, NAV=8 };
enum {CONSOLE, COMPANION, RADIO, GNSS1, GNSS2, UARTS};
typedef struct { uint8_t mode,len,id,pos,check,payload[255]; uint32_t at; } Msp;
static inline bool recent(uint32_t now,uint32_t then,uint32_t ms) {
    return (uint32_t)(now-then)<ms;
}
void config_defaults(Config *c);
bool config_line(Config *c,char *line);
bool config_valid(const Config *c);
void decode_imu(Imu *s,const uint8_t *data,const float bias[3],uint32_t now);
bool decode_baro(Baro *s,const uint8_t *data,uint32_t now);
void gps_byte(Gps *g,uint8_t byte,uint32_t now);
void ppm_interval(Ppm *p,uint32_t dt,uint32_t now);
void estimate(Hawk *h,uint32_t us);
void power_convert(Hawk *h,uint16_t v,uint16_t i);
uint16_t distance_mm(uint32_t dt);
size_t msp_byte(Msp *p,uint8_t ch,const Hawk *h,uint8_t out[261]);
size_t snapshot(const Hawk *h,char *s,size_t cap);
size_t legacy(const Hawk *h,char *s,size_t cap);

