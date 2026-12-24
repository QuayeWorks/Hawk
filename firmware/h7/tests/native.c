#include "hawk.h"
#include "flight_state.h"
#include "geofence.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static Hawk blank(void) {
    Hawk h={0};
    config_defaults(&h.cfg);
    h.selected_imu=h.selected_baro=h.selected_gps=NO_SOURCE;
    return h;
}
static void line(Config *c,const char *s,bool expected) {
    char buf[128];
    assert(strlen(s)<sizeof(buf));
    strcpy(buf,s);
    assert(config_line(c,buf)==expected);
}
static void test_config(void) {
    Config c;
    config_defaults(&c);
    assert(config_valid(&c) && !c.cells && !c.fence && !c.logging);
    FILE *f=fopen("QWHAWK.INI","r");
    assert(f);
    char buf[128];
    while (fgets(buf,sizeof(buf),f)) assert(config_line(&c,buf));
    assert(!ferror(f));
    fclose(f);
    assert(config_valid(&c));
    line(&c,"  cells = 4 ; test\r\n",true);
    assert(c.cells==4);
    line(&c,"cells=5.6",false);
    line(&c,"gps1_baud=9600",true);
    line(&c,"gps2_baud=12345",true);
    assert(!config_valid(&c));
    line(&c,"gps2_baud=115200",true);
    line(&c,"logging=true",false);
    line(&c,"divider=nan",false);
    line(&c,"lat=1e999",false);
    line(&c,"slope=0",false);
    line(&c,"slope=0.01",true);
    assert(config_valid(&c));
    line(&c,"slope=0.05",true);
    assert(config_valid(&c));
    line(&c,"ground=-50.2",true);
    line(&c,"p0=101000xx",false);
    line(&c,"unknown=1",false);
    assert(c.cells==4 && c.baud[0]==9600 && config_valid(&c));
    line(&c,"critical=3.6",true);
    assert(!config_valid(&c));
}

static void test_imu(void) {
    Hawk h=blank();
    estimate(&h,0);
    assert(!h.health && h.selected_imu==NO_SOURCE && h.selected_baro==NO_SOURCE &&
           h.selected_gps==NO_SOURCE);
    uint8_t data[12]={0,0,0,0,0xe8,3,0,0,0,0,5,32};
    for (unsigned i=0;i<2;i++) {
        h.imu[i].s.online=true;
        decode_imu(&h.imu[i],data,h.cfg.gyro_bias[i],0);
    }
    estimate(&h,UINT32_MAX-4999u);
    assert(h.selected_imu==0 && h.attitude.initialized && h.attitude.tilt<.1f);
    h.now=10;
    decode_imu(&h.imu[0],data,h.cfg.gyro_bias[0],10);
    estimate(&h,5000);
    assert(fabsf(h.attitude.yaw-.175f)<.0001f);
    estimate(&h,6000);
    assert(fabsf(h.attitude.yaw-.175f)<.0001f);
    h.mag=(Sensor){.samples=1,.online=true,.at=10};
    h.field[1]=-500;
    h.field[0]=0;
    estimate(&h,6500);
    assert(h.heading_ok && fabsf(h.heading-90)<.01f);
    h.imu[1].a[0]=.5f;
    estimate(&h,7000);
    assert(h.imu_conflict && h.selected_imu==NO_SOURCE && !h.heading_ok);
    h.imu[1].a[0]=0;
    h.imu[1].g[1]=43;
    estimate(&h,7100);
    assert(h.imu_conflict && !(h.health&FS_HEALTH_IMU_OK_BIT));
    h.now=65;
    decode_imu(&h.imu[1],data,h.cfg.gyro_bias[1],65);
    estimate(&h,60000);
    assert(h.selected_imu==1 && !h.imu_conflict && h.attitude.initialized);
    h.now=115;estimate(&h,110000);
    assert(h.selected_imu==NO_SOURCE && !h.attitude.initialized);
    memset(data,255,sizeof(data));
    decode_imu(&h.imu[1],data,h.cfg.gyro_bias[1],116);
    assert(!h.imu[1].s.online && h.imu[1].s.faults==1);
}
static void test_pressure(void) {
    Hawk h=blank();
    unsigned raw=101325u*64u;
    uint8_t buf[6]={0,128,253,(uint8_t)raw,(uint8_t)(raw>>8),(uint8_t)(raw>>16)};
    for (unsigned i=0;i<2;i++) {
        h.baro[i].s.online=true;
        assert(decode_baro(&h.baro[i],buf,0));
    }
    estimate(&h,0);
    assert(h.baro[0].temp==-2.5f && h.pressure==101325 && fabsf(h.altitude)<.1f);
    h.baro[0].pa+=251;
    estimate(&h,1000);
    assert(h.baro_conflict && h.selected_baro==NO_SOURCE);
    memset(buf,0,6);
    assert(!decode_baro(&h.baro[0],buf,1));
    h.now=1;estimate(&h,1500);
    assert(!h.baro_conflict && h.selected_baro==1 && h.vz==0);
    h.now=250;estimate(&h,250000);
    assert(h.selected_baro==NO_SOURCE);
}
static void nmea(Gps *g,const char *body,uint32_t now,bool good) {
    unsigned char cs=0;
    for (const char *c=body;*c;c++) cs^=(unsigned char)*c;
    char linebuf[220];
    int n=snprintf(linebuf,sizeof(linebuf),"$%s*%02X\r\n",body,cs^!good);
    assert(n>0 && n<(int)sizeof(linebuf));
    for (int i=0;i<n;i++) gps_byte(g,(uint8_t)linebuf[i],now);
}
static void test_gps(void) {
    Hawk h=blank();
    h.rails=NAV;
    const char *gga="GNGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,";
    nmea(&h.gps[0],gga,0,false);
    assert(h.gps[0].bad==1 && !h.gps[0].quality);
    nmea(&h.gps[0],"GPGGA,123519,4860.01,N,01131.000,E,1,08,0.9,545.4,M",0,true);
    assert(h.gps[0].bad==2);
    nmea(&h.gps[0],gga,0,true);
    nmea(&h.gps[0],"GPRMC,123519,A,4807.038,N,01131.000,E,10,123.4,230394,,,A",0,true);
    h.cfg.fence=true;h.cfg.lat=48.1173;h.cfg.lon=11.5166667;h.cfg.ground=500;
    estimate(&h,1);
    assert(h.selected_gps==0 && !h.fence_breach && h.gps[0].lat==481173000);
    assert(fabsf(h.gps[0].speed-5.144444f)<.01f && h.gps[0].motion_ok);
    h.cfg.ground=400;
    estimate(&h,2);assert(h.fence_breach);
    nmea(&h.gps[1],"GPGGA,123519,4807.038,S,01131.000,W,1,09,1.0,12.0,M",1000,true);
    h.now=1500;estimate(&h,1500000);
    assert(h.selected_gps==1 && h.gps[1].lat<0 && h.gps[1].lon<0 && !h.gps[0].motion_ok);
    nmea(&h.gps[1],"GNGGA,123519,,,,,0,,,,,,,",1550,true);
    h.now=1550;estimate(&h,1550000);assert(h.selected_gps==NO_SOURCE && !h.fence_breach);
    gps_byte(&h.gps[0],'$',0);
    for (int i=0;i<500;i++) gps_byte(&h.gps[0],'A',0);
    assert(h.gps[0].bad==3);
    nmea(&h.gps[0],gga,1550,true);
    assert(h.gps[0].quality==1);
    h.rails=0;estimate(&h,1551000);assert(h.selected_gps==NO_SOURCE && !h.gps[0].quality);
}
static void test_io(void) {
    Hawk h=blank();
    uint32_t t=UINT32_MAX-100;
    ppm_interval(&h.ppm,4500,t);
    for (unsigned i=0;i<6;i++) ppm_interval(&h.ppm,1000+i*110,t);
    ppm_interval(&h.ppm,4200,t);
    assert(h.ppm.frames==1 && h.ppm.count==6 && h.ppm.channel[5]==1550);
    ppm_interval(&h.ppm,450,t);
    for (unsigned i=0;i<5;i++) ppm_interval(&h.ppm,1500,t);
    ppm_interval(&h.ppm,4200,t);
    assert(h.ppm.frames==1);
    h.now=10;
    estimate(&h,0);
    assert(h.health&FS_HEALTH_RC_OK_BIT);
    h.now=49;
    estimate(&h,1);
    assert(!(h.health&FS_HEALTH_RC_OK_BIT));
    h.core_power=true;
    power_convert(&h,42614,4861);
    assert(fabsf(h.volts-25.2f)<.02f && fabsf(h.amps-10)<.01f && h.mah==0);
    h.now+=100;power_convert(&h,42614,4861);
    assert(fabsf(h.mah-.277777f)<.001f);
    estimate(&h,2);assert(!(h.health&FS_HEALTH_BATT_OK_BIT));
    h.cfg.cells=6;
    estimate(&h,3);assert(h.health&FS_HEALTH_BATT_OK_BIT);
    h.core_power=false;estimate(&h,4);assert(!(h.health&FS_HEALTH_BATT_OK_BIT));
    h.now+=250;estimate(&h,4);assert(!h.adc_ok && !h.health);
    power_convert(&h,65535,0);assert(!h.adc_ok);
    assert(distance_mm(5831)==1000 && !distance_mm(0) && !distance_mm(40000));
}
int main(void) {
    test_config();
    test_imu();
    test_pressure();
    test_gps();
    test_io();
    puts("PASS Rev 4 config, redundant sensors, NMEA, fence, clocks, PPM, ADC and distance");
    return 0;
}
