/* Host exercise of the same link parser and protocol used on target. */
#include "board.h"
#include "flight_state.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

Hawk hawk;
UART_HandleTypeDef ports[UARTS];
static uint8_t *rx[UARTS], wire[UARTS][8192];
static unsigned count[UARTS], pulses, scans;
static uint32_t now;
int HAL_UART_Receive_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n){
    assert(n==1);rx[u-ports]=p;u->RxState=1;return HAL_OK;
}
int HAL_UART_Transmit_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n){
    unsigned k=u-ports;
    assert(count[k]+n<sizeof wire[k]);
    memcpy(wire[k]+count[k],p,n); count[k]+=n;
    return HAL_OK;
}
uint32_t HAL_GetTick(void){return now;}
void output_stop(void){memset(hawk.motors,0,sizeof hawk.motors);}
bool test_pwm(char kind,unsigned channel,unsigned pulse){
    assert(kind=='M' && channel==8 && pulse==1050);
    pulses++; hawk.motors[channel-1]=pulse;
    return true;
}
void storage_eject(void){hawk.sd=SD_EJECTED;}
bool log_start(void){return hawk.log_on=true;}
void log_stop(void){hawk.log_on=false;}
void uart_retime(uint8_t n,uint32_t baud){ports[n].Init.BaudRate=baud;}
void rail_set(uint8_t mask){hawk.rails=mask;}
void i2c_scan(void){scans++;}
void gps_byte(Gps *g,uint8_t byte,uint32_t t){(void)t;g->n=byte;}

static void feed(unsigned k,const void *data,size_t len){
    const uint8_t *s=data;
    count[k]=0;
    for(size_t i=0;i<len;i++){
        *rx[k]=s[i];
        ports[k].RxState=0;
        HAL_UART_RxCpltCallback(&ports[k]);
    }
    for(size_t i=0;i<len/96+3;i++) link_poll();
    wire[k][count[k]]=0;
}
static void send_line(unsigned k,const char *s){feed(k,s,strlen(s));}
static uint8_t *request(unsigned k,uint8_t id,int len){
    uint8_t msg[]={'$','M','<',0,id,id};
    feed(k,msg,sizeof msg);
    uint8_t *r=wire[k],sum=0;
    assert(!memcmp(r,len<0?"$M!":"$M>",3));
    assert(r[3]==(len<0?0:len) && r[4]==id && count[k]==r[3]+6u);
    for(unsigned i=3;i<count[k];i++) sum^=r[i];
    assert(!sum);
    return r+5;
}
/* Synthetic schema fixture shared with the AERO adapter test. */
static void populate_fixture(void){
    hawk=(Hawk){
        .now=60000,.seq=32000,.loop_us=1875,
        .health=FS_HEALTH_IMU_OK_BIT|FS_HEALTH_BARO_OK_BIT|FS_HEALTH_COMPASS_OK_BIT|
            FS_HEALTH_GPS_OK_BIT|FS_HEALTH_BATT_OK_BIT,
        .selected_imu=0,.selected_baro=0,.selected_gps=0,
        .imu={
            {.s={.id=0x6a,.online=true,.samples=12469,.at=59998},
             .a={-.0924f,-.0209f,.9955f},.g={.10f,-.12f,.07f}},
            {.s={.id=0x6a,.online=true,.samples=12466,.at=59997},
             .a={-.0934f,-.0204f,.9950f},.g={.08f,-.11f,.10f}}
        },
        .attitude={.roll=-1.2f,.pitch=5.3f,.yaw=90,.initialized=true},
        .imu_da=.001225f,.imu_dg=.0374f,
        .baro={
            {.s={.id=0x50,.online=true,.samples=2996,.at=59990},.pa=98840,.temp=23.7f},
            {.s={.id=0x50,.online=true,.samples=2995,.at=59991},.pa=98843,.temp=23.5f}
        },
        .baro_dp=3,.altitude=208.97f,.vz=.03f,
        .mag={.id=0x80,.online=true,.samples=2998,.at=59986},
        .field={380,-210,585},.heading_ok=true,.heading=24.55f,
        .gps={
            {.sentences=118,.time=59800,.quality=1,.sats=9,.hdop=.9f,
             .lat=120000000,.lon=-340000000,.altitude=209,.speed=2.5f,.course=12.5f,.motion_ok=true},
            {.sentences=119,.time=59825,.quality=1,.sats=8,.hdop=1.1f,
             .lat=120000090,.lon=-340000030,.altitude=210}
        },
        .core_power=true,.adc_ok=true,.adc={21136,583},.volts=12.5f,.amps=1.199f,.mah=19.98f,
        .cfg={.cells=3,.baud={57600,57600},.fence=true},.rails=NAV,
        .inserted=true,.sd=SD_MOUNTED,.config_state=1,
        .pulses={12469,12466,2996,2995}
    };
}
int main(void){
    link_init();
    hawk.cfg.baud[0]=hawk.cfg.baud[1]=57600;
    link_poll();
    assert(ports[GNSS1].Init.BaudRate==57600);
    for(unsigned i=0;i<GNSS1;i++){
        assert(!memcmp(request(i,1,3),"\0\1\55",3));
        assert(!memcmp(request(i,2,4),"QWHK",4));
        request(i,108,-1);
        request(i,214,-1);
        assert(request(i,106,18)[0]==0);
        feed(i,"$M<\0\1\2",6); assert(count[i]==0);
    }
    uint8_t big[261]={'$','M','<',255,1};
    memcpy(big+5,"QW BENCH\nQW SCAN\n",17);
    for(unsigned i=3;i<260;i++) big[260]^=big[i];
    feed(CONSOLE,big,sizeof big);
    assert(count[CONSOLE]==6 && wire[CONSOLE][2]=='!' && !scans);
    hawk.health=FS_HEALTH_IMU_OK_BIT|FS_HEALTH_GPS_OK_BIT;
    hawk.attitude=(Attitude){.roll=-1.2f,.pitch=5.3f,.yaw=90,.initialized=true};
    assert(!memcmp(request(RADIO,108,6),"\xf4\xff\x35\0\x5a\0",6));
    hawk.gps[0]=(Gps){.speed=2.5f,.course=12.5f,.lon=-123,.sats=9};
    assert(request(COMPANION,106,18)[12]==0);
    hawk.gps[0].motion_ok=true;
    uint8_t *g=request(COMPANION,106,18);
    assert(g[0]==1 && g[1]==9 && g[6]==133 && g[9]==255 && g[12]==250 && g[14]==125);
    hawk.volts=12.5f;
    assert(request(RADIO,130,11)[8]==3);
    hawk.core_power=hawk.adc_ok=true;
    assert(request(RADIO,130,11)[8]==4);
    send_line(CONSOLE,"QW LEGACY\r\n");
    assert(!strcmp((char*)wire[0],"HS:00000009\r\nATT:-1.20,5.30,90.00\r\n"));
    for(unsigned i=1;i<UARTS;i++){
        send_line(i,"QW BENCH\nQW RAIL 15\nQW BENCH\nQW TEST M 8 1050\n");
        assert(!count[i] && !hawk.rails && !pulses);
    }
    assert(hawk.gps[1].n=='\n');
    send_line(CONSOLE,"QW BENCH\nQW TEST M 8 1051\nQW TEST M 8 1050\n");
    send_line(CONSOLE,"QW BENCH\nQW TEST M 8 1050x\nQW RAIL 15\n");
    send_line(CONSOLE,"QW BENCH\nQW TEST S 0 1500\n");
    assert(!pulses && !hawk.rails);
    now=UINT32_MAX-5;
    send_line(CONSOLE,"QW BENCH\n");
    now+=5000;
    send_line(CONSOLE,"QW RAIL 15\n");
    assert(!hawk.rails);
    send_line(CONSOLE,"QW BENCH\nQW RAIL 2\nQW BENCH\nQW TEST M 8 1050\nQW TEST M 8 1050\n");
    assert(hawk.rails==2 && pulses==1 && hawk.motors[7]==1050);
    send_line(CONSOLE,"QW STOP\n");
    assert(!hawk.rails && !hawk.motors[7]);
    send_line(CONSOLE,"QW BENCH\n");
    request(CONSOLE,1,3);
    send_line(CONSOLE,"QW SCAN\n");
    assert(!scans);
    send_line(CONSOLE,"QW BENCH\nQW SCAN\n");
    assert(scans==1);
    char shortbuf[8];
    assert(!snapshot(&hawk,shortbuf,sizeof shortbuf) && !legacy(&hawk,shortbuf,sizeof shortbuf));
    hawk.imu[1].a[0]=NAN;
    send_line(CONSOLE,"QW STATUS\n");
    assert(!strstr((char*)wire[0],"nan"));
    populate_fixture();
    for(unsigned i=0;i<10;i++) send_line(CONSOLE,"QW STATUS\n");
    assert(count[0]>500 && !hawk.uart_drop);
    fputs((char*)wire[0],stdout);
    return 0;
}
