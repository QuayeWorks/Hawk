/* Paired sensors have independent interfaces. Retry a failed device in place. */
#include "board.h"
#include "local.h"
#include <string.h>

enum { BMP=0x46, QMC=0x2c };
static bool rd(unsigned bus,unsigned addr,uint8_t reg,uint8_t *p,uint16_t n){
    return !(hawk.hw_error&(1u<<bus)) &&
        HAL_I2C_Mem_Read(&buses[bus],addr<<1,reg,I2C_MEMADD_SIZE_8BIT,p,n,4)==HAL_OK;
}
static bool wr(unsigned bus,unsigned addr,uint8_t reg,uint8_t data){
    return HAL_I2C_Mem_Write(&buses[bus],addr<<1,reg,I2C_MEMADD_SIZE_8BIT,&data,1,4)==HAL_OK;
}

static bool transfer(unsigned i,uint8_t reg,uint8_t *p,unsigned n,bool read){
    uint8_t tx[13]={0},rx[13]={0};
    if(n>12 || (hawk.hw_error & (16u<<i))) return false;
    tx[0]=reg|(read?0x80:0);
    if(!read) memcpy(tx+1,p,n);
    GPIOE->BSRR=P(i+24); /* PE8, PE9 active low */
    HAL_StatusTypeDef ret=HAL_SPI_TransmitReceive(&spis[i],tx,rx,n+1,3);
    GPIOE->BSRR=P(i+8);
    if(ret!=HAL_OK) return false;
    if(read) memcpy(p,rx+1,n);
    return true;
}
static bool imu_write(unsigned i,uint8_t reg,uint8_t data){
    return transfer(i,reg,&data,1,false);
}
static bool imu_init(unsigned i,Sensor *s){
    uint8_t conf[3];
    /* LSM6DS3TR-C BDU and address increment, +/-4 g, 500 dps, 208 Hz.
       Route both data-ready events to INT1. Verify setup over MISO. */
    return transfer(i,0x0f,&s->id,1,true) && s->id==0x6a &&
           imu_write(i,0x12,0x44) && imu_write(i,0x10,0x58) &&
           imu_write(i,0x11,0x54) && imu_write(i,0x0d,0x03) &&
           transfer(i,0x10,conf,3,true) && conf[0]==0x58 && conf[1]==0x54 && conf[2]==0x44;
}
static bool baro_init(unsigned i,Sensor *s){
    if(!rd(i,BMP,0x01,&s->id,1) || s->id!=0x50 || !wr(i,BMP,0x37,0x80)) return false;
    HAL_Delay(3);
    /* Standby to 50 Hz normal, temp x1, pressure x4, active-high DRDY. */
    return wr(i,BMP,0x36,0x50) && wr(i,BMP,0x14,0x0a) &&
           wr(i,BMP,0x15,0x01) && wr(i,BMP,0x37,0xbd);
}
static bool mag_init(Sensor *s){
    /* QMC5883P on I2C4. 8 G, 50 Hz continuous. */
    return rd(3,QMC,0,&s->id,1) && s->id==0x80 &&
           wr(3,QMC,0x0b,0x08) && wr(3,QMC,0x0a,0x07);
}

static Sensor *const sensors[5]={&hawk.imu[0].s,&hawk.imu[1].s,&hawk.baro[0].s,
                                 &hawk.baro[1].s,&hawk.mag};
static uint32_t attempt[5], poll_time[5], online_since[5], previous[5];

static void begin(unsigned k){
    Sensor *s=sensors[k];
    attempt[k]=HAL_GetTick();
    previous[k]=s->samples;
    s->id=0;
    s->online=k<2 ? imu_init(k,s) : k<4 ? baro_init(k-2,s) : mag_init(s);
    online_since[k]=HAL_GetTick();
    if(!s->online) s->faults++;
}
void sensors_init(void){
    HAL_Delay(30);
    for(unsigned k=0;k<5;k++) begin(k);
}
static bool sample(unsigned k,Sensor *s){
    uint8_t status,b[12];
    if(k<2){
        if(!transfer(k,0x1e,&status,1,true)) return false;
        if((status&3)!=3) return true;
        if(!transfer(k,0x22,b,12,true)) return false;
        decode_imu(&hawk.imu[k],b,hawk.cfg.gyro_bias[k],HAL_GetTick());
    } else if(k<4){
        if(!rd(k-2,BMP,0x27,&status,1)) return false;
        if(!(status&1)) return true;
        if(!rd(k-2,BMP,0x1d,b,6)) return false;
        hawk.pulses[k]++;
        decode_baro(&hawk.baro[k-2],b,HAL_GetTick());
    } else {
        if(!rd(3,QMC,0x09,&status,1)) return false;
        if(!(status&3)) return true;
        if(!rd(3,QMC,0x01,b,6) || (status&2)) return false;
        for(unsigned j=0;j<3;j++)
            hawk.field[j]=(int16_t)(b[2*j]|((uint16_t)b[2*j+1]<<8));
        s->at=hawk.last_mag=HAL_GetTick();
        if(!++s->samples) s->samples=1;
    }
    return true;
}
void sensors_poll(void){
    for(unsigned k=0;k<5;k++){
        Sensor *s=sensors[k];
        uint32_t now=HAL_GetTick();
        if(!s->online){
            if(!recent(now,attempt[k],1500)) begin(k);
            continue;
        }
        if(recent(now,poll_time[k],k<2?1:8)) continue;
        poll_time[k]=now;
        if(!sample(k,s) || !recent(HAL_GetTick(),previous[k]!=s->samples?s->at:online_since[k],500)){
            s->faults++;
            s->online=false;
        }
    }
}
