/* One FatFs volume. No formatting, no implicit writes to configuration. */
#include "board.h"
#include "local.h"
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <string.h>

static FATFS fs;
static FIL file;
static uint32_t log_ms,sync_ms;
static bool initialized;
static bool card_high(void){ return (GPIOG->IDR&P(12))!=0; }

DSTATUS disk_status(BYTE n){
    if(n || !card_high()) return STA_NOINIT|STA_NODISK;
    return initialized ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE n){
    if(n || !hawk.inserted || !card_high() || hawk.sd_inhibit) return STA_NOINIT;
    if(!initialized){
        sd=(SD_HandleTypeDef){.Instance=SDMMC1,.Init={
            .ClockEdge=SDMMC_CLOCK_EDGE_RISING,.ClockPowerSave=SDMMC_CLOCK_POWER_SAVE_DISABLE,
            .BusWide=SDMMC_BUS_WIDE_4B,.HardwareFlowControl=SDMMC_HARDWARE_FLOW_CONTROL_ENABLE,
            .ClockDiv=4}};
        /* HAL identifies in 1-bit mode and then requests 4-bit operation. */
        initialized=HAL_SD_Init(&sd)==HAL_OK;
    }
    return disk_status(n);
}

static bool wait_ready(void){
    uint32_t start=HAL_GetTick();
    while(card_high() && recent(HAL_GetTick(),start,400)){
        HAL_SD_CardStateTypeDef state=HAL_SD_GetCardState(&sd);
        if(state==HAL_SD_CARD_TRANSFER) return true;
        if(state==HAL_SD_CARD_ERROR) break;
    }
    return false;
}
static DRESULT blocks(BYTE n, BYTE *data,LBA_t sector,UINT count,bool write){
    if(disk_status(n)) return RES_NOTRDY;
    uint32_t lim=sd.SdCard.LogBlockNbr;
    if(!data || !count || sector>=lim || count>lim-sector) return RES_PARERR;
    if(!wait_ready()) return RES_ERROR;
    HAL_StatusTypeDef ret=write?HAL_SD_WriteBlocks(&sd,data,sector,count,600):
                                HAL_SD_ReadBlocks(&sd,data,sector,count,600);
    return ret==HAL_OK && wait_ready()?RES_OK:RES_ERROR;
}
DRESULT disk_read(BYTE n,BYTE *data,LBA_t sector,UINT count){
    return blocks(n,data,sector,count,false);
}
DRESULT disk_write(BYTE n,const BYTE *data,LBA_t sector,UINT count){
    return blocks(n,(BYTE *)data,sector,count,true);
}
DRESULT disk_ioctl(BYTE n,BYTE cmd,void *arg){
    if(disk_status(n)) return RES_NOTRDY;
    if(cmd==CTRL_SYNC) return wait_ready()?RES_OK:RES_ERROR;
    if(!arg) return RES_PARERR;
    switch(cmd){
        case GET_SECTOR_SIZE: *(WORD*)arg=512; break;
        case GET_SECTOR_COUNT: *(LBA_t*)arg=sd.SdCard.LogBlockNbr; break;
        case GET_BLOCK_SIZE: *(DWORD*)arg=1; break;
        default: return RES_PARERR;
    }
    return RES_OK;
}

static void detach(uint8_t state){
    /* Never issue a last write after physical removal. */
    hawk.log_on=false;
    f_mount(NULL,"0:",0);
    if(sd.Instance){HAL_SD_DeInit(&sd); sd.Instance=NULL;}
    initialized=false;
    hawk.sd=state;
}
void log_stop(void){
    if(!hawk.log_on) return;
    hawk.log_on=false;
    if(!card_high() || f_close(&file)!=FR_OK) detach(SD_ERROR);
}
void storage_eject(void){
    if(!hawk.inserted) return;
    log_stop();
    hawk.sd_inhibit=true;
    detach(hawk.sd==SD_ERROR?SD_ERROR:SD_EJECTED);
}
static bool write_bytes(const char *data,UINT len){
    UINT written=0;
    return card_high() && f_write(&file,data,len,&written)==FR_OK && written==len;
}
bool log_start(void){
    if(hawk.log_on) return true;
    if(hawk.sd!=SD_MOUNTED || hawk.sd_inhibit || !card_high()) return false;
    if(f_open(&file,"0:/HAWK.CSV",FA_OPEN_APPEND|FA_WRITE)!=FR_OK) return false;
    static const char title[]="ms,health,imu,baro,gps,roll_deg,pitch_deg,yaw_deg,p1_pa,p2_pa,v,a,mah,front_mm,left_mm,down_mm,right_mm,can_frames,rails\r\n";
    if(!f_size(&file) && !write_bytes(title,sizeof title-1)){
        f_close(&file);
        detach(SD_ERROR);
        return false;
    }
    hawk.log_on=true;
    log_ms=sync_ms=HAL_GetTick();
    return true;
}
static void record(void){
    char line[384];
    int n=snprintf(line,sizeof line,
        "%lu,%08lX,%u,%u,%u,%.2f,%.2f,%.2f,%.1f,%.1f,%.3f,%.3f,%.2f,%u,%u,%u,%u,%lu,%u\r\n",
        (unsigned long)hawk.now,(unsigned long)hawk.health,hawk.selected_imu,hawk.selected_baro,
        hawk.selected_gps,hawk.attitude.roll,hawk.attitude.pitch,hawk.attitude.yaw,
        hawk.baro[0].pa,hawk.baro[1].pa,hawk.volts,hawk.amps,hawk.mah,
        hawk.sonar[0],hawk.sonar[1],hawk.sonar[2],hawk.sonar[3],(unsigned long)hawk.can_frames,hawk.rails);
    bool ok=n>0 && (size_t)n<sizeof line && write_bytes(line,(UINT)n);
    if(ok && !recent(hawk.now,sync_ms,1000)){
        ok=f_sync(&file)==FR_OK;
        sync_ms=hawk.now;
    }
    if(!ok){log_stop();detach(SD_ERROR);}
    else ++hawk.sd_rows;
}
static bool load_config(void){
    FIL ini;
    static char text[8193];
    FRESULT r=f_open(&ini,"0:/QWHAWK.INI",FA_READ);
    hawk.config_state=0;
    if(r==FR_NO_FILE) return true;
    if(r!=FR_OK) return false;
    const FSIZE_t len=f_size(&ini);
    UINT n=0;
    bool read_ok=len && len<sizeof text && f_read(&ini,text,len,&n)==FR_OK && n==len;
    if(f_close(&ini)!=FR_OK) return false;
    Config next;
    config_defaults(&next);
    hawk.config_state=2;
    if(!read_ok || memchr(text,0,n)) return true;
    text[n]=0;
    char *at=text;
    while(at && *at){
        char *end=strchr(at,'\n');
        if(end) *end++=0;
        if(!config_line(&next,at)) return true;
        at=end;
    }
    if(config_valid(&next)){
        hawk.cfg=next;
        hawk.config_state=1;
        hawk.adc_ok=false;
        hawk.pressure_init=false;
        hawk.attitude.initialized=false;
    }
    return true;
}
void storage_tick(void){
    static bool edge;
    static uint32_t at;
    bool now=card_high();
    if(now!=edge){edge=now; at=hawk.now;}
    if(hawk.inserted!=edge && !recent(hawk.now,at,35)){
        hawk.inserted=edge;
        if(!edge){
            detach(SD_EMPTY);
            hawk.sd_inhibit=false;
            return;
        }
        if(!hawk.sd_inhibit){
            if(f_mount(&fs,"0:",1)!=FR_OK || !load_config()){
                detach(SD_ERROR);
                return;
            }
            hawk.sd=SD_MOUNTED;
            if(hawk.config_state==1 && hawk.cfg.logging && !log_start()) detach(SD_ERROR);
        }
    }
    if(edge && hawk.log_on && !recent(hawk.now,log_ms,100)){
        log_ms=hawk.now;
        record();
    }
}
