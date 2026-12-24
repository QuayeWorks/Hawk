/* QuayeWorks QW Hawk v1.0. Parse a temporary copy before committing it. */
#include "hawk.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>

void config_defaults(Config *c) {
    *c = (Config){
        .cells=0, .gps_min=6, .baud={57600,57600}, .hdop=2.0f,
        .vref=3.3f, .divider=11.74468f, .slope=0.024479167f,
        .warning=3.50f, .critical=3.30f, .p0=101325.0f,
        .mag_gain={1,1,1}, .radius=500, .ceiling=120
    };
}

static char *trim(char *p) {
    while (isspace((unsigned char)*p)) p++;
    size_t n=strlen(p);
    while (n && isspace((unsigned char)p[n-1])) p[--n]=0;
    return p;
}

static bool baud_ok(uint32_t b) {
    return b==4800 || b==9600 || b==19200 || b==38400 || b==57600 ||
           b==115200 || b==230400;
}

/* Each row supplies the file key, C member, range and whole-number flag. */
#define FIELDS(X) \
    X(cells, cells, 0, 6, 1) \
    X(gps_min, gps_min, 3, 60, 1) \
    X(gps1_baud, baud[0], 4800, 230400, 1) \
    X(gps2_baud, baud[1], 4800, 230400, 1) \
    X(hdop, hdop, 0.1, 50, 0) \
    X(vref, vref, 2.7, 3.6, 0) \
    X(divider, divider, 8, 16, 0) \
    X(zero, zero, 0, 0.5, 0) \
    X(slope, slope, 0.01, 0.05, 0) \
    X(warning, warning, 2.8, 4.4, 0) \
    X(critical, critical, 2.5, 4.3, 0) \
    X(p0, p0, 80000, 110000, 0) \
    X(mag_bias_x, mag_bias[0], -32768, 32767, 0) \
    X(mag_bias_y, mag_bias[1], -32768, 32767, 0) \
    X(mag_bias_z, mag_bias[2], -32768, 32767, 0) \
    X(mag_gain_x, mag_gain[0], 0.01, 100, 0) \
    X(mag_gain_y, mag_gain[1], 0.01, 100, 0) \
    X(mag_gain_z, mag_gain[2], 0.01, 100, 0) \
    X(gyro1_x, gyro_bias[0][0], -100, 100, 0) \
    X(gyro1_y, gyro_bias[0][1], -100, 100, 0) \
    X(gyro1_z, gyro_bias[0][2], -100, 100, 0) \
    X(gyro2_x, gyro_bias[1][0], -100, 100, 0) \
    X(gyro2_y, gyro_bias[1][1], -100, 100, 0) \
    X(gyro2_z, gyro_bias[1][2], -100, 100, 0) \
    X(fence, fence, 0, 1, 1) \
    X(lat, lat, -90, 90, 0) \
    X(lon, lon, -180, 180, 0) \
    X(ground, ground, -500, 9000, 0) \
    X(radius, radius, 1, 1000000, 0) \
    X(ceiling, ceiling, 1, 20000, 0) \
    X(logging, logging, 0, 1, 1)

bool config_line(Config *c,char *line) {
    if (!line || !c) return false;
    line[strcspn(line,";#")]=0;
    char *key=trim(line);
    if (!*key || !strcmp(key,"[hawk]")) return true;
    char *rhs=strchr(key,'=');
    if (!rhs) return false;
    *rhs++=0;
    key=trim(key);
    rhs=trim(rhs);
    if (!*rhs || strspn(rhs,"0123456789+-.eE")!=strlen(rhs)) return false;
    char *end=NULL;
    errno=0;
    double v=strtod(rhs,&end);
    if (errno || *end || !isfinite(v)) return false;
#define SET(k,m,lo,hi,whole) if (!strcmp(key,#k)) { \
        if (v<(lo) || v>(hi) || ((whole) && v!=trunc(v))) return false; \
        c->m=v; return true; \
    }
    FIELDS(SET)
#undef SET
    return false;
}

static bool in_range(double v,double lo,double hi) {
    /* Fractional limits are stored with the precision of Config floats. */
    return v>=(float)lo && v<=(float)hi;
}

bool config_valid(const Config *c) {
    if (!c) return false;
#define CHECK(k,m,lo,hi,whole) if (!in_range(c->m,(lo),(hi))) return false;
    FIELDS(CHECK)
#undef CHECK
    return c->critical<c->warning && baud_ok(c->baud[0]) && baud_ok(c->baud[1]);
}
