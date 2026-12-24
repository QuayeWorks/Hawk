/* QW Hawk, USB Rev 4. Read-only MSP v1 and board-specific diagnostics.
 * No transport state is shared across ports. Wire integers are little-endian.
 */
#include "hawk.h"
#include "flight_state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int32_t scaled(float x, int32_t lo, int32_t hi) {
    if (!isfinite(x)) return 0;
    if (x >= (float)hi) return hi;
    if (x <= (float)lo) return lo;
    return (int32_t)lroundf(x);
}
static int32_t signed16(float x) { return scaled(x,-32768,32767); }
static int32_t unsigned16(float x) { return scaled(x,0,65535); }
static bool has_imu(const Hawk *h) {
    return h->selected_imu<2 && (h->health & FS_HEALTH_IMU_OK_BIT) != 0;
}
static bool has_baro(const Hawk *h) {
    return h->selected_baro<2 && (h->health & FS_HEALTH_BARO_OK_BIT) != 0;
}
static bool has_gps(const Hawk *h) {
    return h->selected_gps<2 && (h->health & FS_HEALTH_GPS_OK_BIT) != 0;
}
static uint8_t sensors(const Hawk *h) {
    return (has_imu(h) ? 33 : 0) | (has_baro(h) ? 2 : 0) |
        ((h->health & FS_HEALTH_COMPASS_OK_BIT) ? 4 : 0) |
        (has_gps(h) ? 8 : 0) | ((h->health & FS_HEALTH_SONAR_OK_BIT) ? 16 : 0);
}

typedef struct { uint8_t *data; unsigned n; } Writer;
static void b(Writer *w, uint8_t x) { if (w->n<255) w->data[w->n++]=x; }
static void le16(Writer *w, uint16_t x) { b(w,x); b(w,x>>8); }
static void le32(Writer *w, uint32_t x) { le16(w,x); le16(w,x>>16); }
static void string(Writer *w,const char *s) { while (*s) b(w,(uint8_t)*s++); }
static void counted(Writer *w,const char *s) { b(w,strlen(s)); string(w,s); }

static bool answer(Writer *w, uint8_t id, const Hawk *h) {
    bool voltage_ok=h->core_power && h->adc_ok && h->volts>0.5f;
    float volts=voltage_ok?h->volts:0, amps=voltage_ok?h->amps:0;
    switch(id) {
    case 1: b(w,0); b(w,1); b(w,45); break;
    case 2: string(w,"QWHK"); break;
    case 3: b(w,0); b(w,1); b(w,0); break;
    case 4:
        string(w,"QWH1"); le16(w,4); b(w,0); b(w,0);
        counted(w,"QUAYEWORKS_HAWK_H7"); counted(w,"QW Hawk v1.0"); counted(w,"QWRK");
        for(unsigned i=0;i<32;i++) b(w,0); /* no board signature */
        b(w,255); b(w,0); le16(w,0); le32(w,3); /* uncalibrated, propulsion disabled */
        b(w,h->imu[0].s.online+h->imu[1].s.online);
        b(w,h->baro[0].s.online+h->baro[1].s.online+h->mag.online);
        break;
    case 5: string(w,__DATE__); string(w,__TIME__); string(w,"0000000"); break;
    case 10: string(w,"QW Hawk v1.0"); break;
    case 58:
        if (!(h->health & FS_HEALTH_SONAR_OK_BIT) || !h->sonar[2]) return false;
        le32(w,(h->sonar[2]+5)/10); break;
    case 101: case 150:
        le16(w,h->loop_us>65535u?65535u:h->loop_us);
        le16(w,0); le16(w,sensors(h)); le32(w,0);
        b(w,0); le16(w,0);
        if(id==150){ b(w,1); b(w,0); } else le16(w,0);
        b(w,0); b(w,1); le32(w,1); b(w,0); /* bit 0 in QWHK = bench interlock */
        break;
    case 102: {
        if (!has_imu(h)) return false;
        const Imu *s=&h->imu[h->selected_imu];
        for(unsigned i=0;i<3;i++) le16(w,signed16(s->a[i]*4096));
        for(unsigned i=0;i<3;i++) le16(w,signed16(s->g[i]));
        for(unsigned i=0;i<3;i++) le16(w,(h->health & FS_HEALTH_COMPASS_OK_BIT)?h->field[i]:0);
        break;
    }
    case 103:
        for(unsigned i=0;i<8;i++) le16(w,i<4?h->servos[i]:0);
        break;
    case 104:
        for(unsigned i=0;i<8;i++) le16(w,h->motors[i]);
        break;
    case 105:
        if (!(h->health & FS_HEALTH_RC_OK_BIT) || !h->ppm.count || h->ppm.count>12) return false;
        for(unsigned i=0;i<h->ppm.count;i++) le16(w,h->ppm.channel[i]);
        break;
    case 106: {
        const Gps *g=has_gps(h)?&h->gps[h->selected_gps]:NULL;
        if (!g) { for(unsigned i=0;i<18;i++) b(w,0); break; }
        b(w,1); b(w,g->sats); le32(w,g->lat); le32(w,g->lon);
        le16(w,unsigned16(g->altitude)); le16(w,g->motion_ok?unsigned16(g->speed*100):0);
        le16(w,g->motion_ok?unsigned16(g->course*10):0); le16(w,0); /* no PDOP from GGA */
        break;
    }
    case 108:
        if (!has_imu(h) || !h->attitude.initialized) return false;
        le16(w,signed16(10*h->attitude.roll)); le16(w,signed16(10*h->attitude.pitch));
        le16(w,signed16(h->attitude.yaw)); break;
    case 109:
        if (!has_baro(h)) return false;
        le32(w,scaled(h->altitude*100,-2000000000,2000000000));
        le16(w,signed16(h->vz*100)); break;
    case 110:
        b(w,scaled(volts*10,0,255)); le16(w,unsigned16(h->mah)); le16(w,0);
        le16(w,signed16(amps*100)); le16(w,unsigned16(volts*100)); break;
    case 116: string(w,"ARM;"); break;
    case 119: b(w,0); break;
    case 130: {
        unsigned cells=voltage_ok?h->cfg.cells:0;
        uint8_t state=!voltage_ok?3:!cells?4:volts<=cells*h->cfg.critical?2:volts<=cells*h->cfg.warning?1:0;
        b(w,cells); le16(w,0); b(w,scaled(volts*10,0,255)); le16(w,unsigned16(h->mah));
        le16(w,signed16(amps*100)); b(w,state); le16(w,unsigned16(volts*100)); break;
    }
    case 160:
        for(unsigned i=0;i<3;i++) le32(w,h->uid[i]);
        break;
    default: return false;
    }
    return true;
}

size_t msp_byte(Msp *p,uint8_t ch,const Hawk *h,uint8_t out[261]) {
    if (p->mode && !recent(h->now,p->at,100)) p->mode=0;
    p->at=h->now;
    switch (p->mode) {
    case 0: p->mode=ch=='$'; break;
    case 1: p->mode=ch=='M'?2:ch=='$'; break;
    case 2: p->mode=ch=='<'?3:ch=='$'; break;
    case 3: p->len=p->check=ch; p->mode=4; break;
    case 4: p->id=ch; p->check^=ch; p->pos=0; p->mode=p->len?5:6; break;
    case 5: /* Discard every request body, including text or nested frames. */
        p->check^=ch; if (++p->pos==p->len) p->mode=6;
        break;
    case 6: {
        p->mode=0;
        if (ch!=p->check) return 0;
        Writer w={out+5,0};
        bool ok=!p->len && answer(&w,p->id,h);
        out[0]='$'; out[1]='M'; out[2]=ok?'>':'!';
        out[3]=ok?(uint8_t)w.n:0; out[4]=p->id;
        uint8_t sum=out[3]^out[4];
        for(unsigned i=0;i<out[3];i++) sum^=out[5+i];
        out[5+out[3]]=sum;
        return 6u+out[3];
    }
    default: p->mode=0;
    }
    return 0;
}

static float finite_or_zero(float x){return isfinite(x)?x:0.0f;}
size_t legacy(const Hawk *h,char *s,size_t cap) {
    int n=snprintf(s,cap,"HS:%08lX\r\n",(unsigned long)h->health);
    if (n<0 || (size_t)n>=cap) return 0;
    if (has_imu(h) && h->attitude.initialized) {
        int a=snprintf(s+n,cap-n,"ATT:%.2f,%.2f,%.2f\r\n",finite_or_zero(h->attitude.roll),
                       finite_or_zero(h->attitude.pitch),finite_or_zero(h->attitude.yaw));
        if (a<0 || (size_t)a>=cap-n) return 0;
        n+=a;
    }
    return (size_t)n;
}

/* One JSON line. Return zero on any truncation, never a partial frame. */
#define PUT(...) do { int used=snprintf(s+n,cap-n,__VA_ARGS__); \
    if(used<0 || (size_t)used>=cap-n) return 0; \
    n+=(size_t)used; } while(0)
#define U(x) ((unsigned)(x))
#define F(x) finite_or_zero(x)
#define ST(x) U((x).id),U((x).online),U((x).samples),U((x).faults),U(h->now-(x).at)
size_t snapshot(const Hawk *h,char *s,size_t cap) {
    if (!cap) return 0;
    size_t n=0;
    PUT("{\"schema\":1,\"board\":\"QWH1\",\"mode\":\"bench\",\"armed\":false,"
        "\"ms\":%u,\"seq\":%u,\"health\":%u,\"error\":%u,\"drops\":%u,\"loop_us\":%u,"
        "\"src\":[%u,%u,%u],\"conflict\":[%u,%u],\"delta\":[%.4f,%.3f,%.1f],"
        "\"att\":[%.2f,%.2f,%.2f],\"heading\":[%u,%.2f],\"alt\":[%.2f,%.2f],",
        U(h->now),U(h->seq),U(h->health),U(h->hw_error),U(h->uart_drop),U(h->loop_us),
        U(h->selected_imu),U(h->selected_baro),U(h->selected_gps),U(h->imu_conflict),
        U(h->baro_conflict),F(h->imu_da),F(h->imu_dg),F(h->baro_dp),
        F(h->attitude.roll),F(h->attitude.pitch),F(h->attitude.yaw),
        U(h->heading_ok),F(h->heading),F(h->altitude),F(h->vz));
    PUT("\"imu\":[");
    for(unsigned i=0;i<2;i++){
        const Imu *v=&h->imu[i];
        PUT("%s[%u,%u,%u,%u,%u,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f]",i?",":"",ST(v->s),
            F(v->a[0]),F(v->a[1]),F(v->a[2]),F(v->g[0]),F(v->g[1]),F(v->g[2]));
    }
    PUT("],\"baro\":[");
    for(unsigned i=0;i<2;i++){
        const Baro *v=&h->baro[i];
        PUT("%s[%u,%u,%u,%u,%u,%.2f,%.2f]",i?",":"",ST(v->s),F(v->pa),F(v->temp));
    }
    PUT("],\"mag\":[%u,%u,%u,%u,%u,%d,%d,%d],\"gps\":[",ST(h->mag),h->field[0],h->field[1],h->field[2]);
    for(unsigned i=0;i<2;i++){
        const Gps *v=&h->gps[i];
        PUT("%s[%u,%u,%u,%u,%u,%.2f,%ld,%ld,%.2f,%.2f,%.1f,%u]",i?",":"",
            U(v->sentences),U(v->bad),U(h->now-v->time),U(v->quality),U(v->sats),
            F(v->hdop),(long)v->lat,(long)v->lon,F(v->altitude),F(v->speed),F(v->course),U(v->motion_ok));
    }
    PUT("],\"power\":[%u,%u,%u,%u,%.3f,%.3f,%.2f,%u,%u],\"sd\":[%u,%u,%u,%u,%u],"
        "\"can\":[%u,%u,%u],\"echo_mm\":[%u,%u,%u,%u],\"ppm\":[",
        U(h->core_power),U(h->adc_ok),h->adc[0],h->adc[1],F(h->volts),F(h->amps),F(h->mah),h->cfg.cells,h->rails,
        U(h->inserted),h->sd,U(h->log_on),U(h->sd_rows),h->config_state,U(h->can_ok),
        U(h->can_frames),U(h->can_id),h->sonar[0],h->sonar[1],h->sonar[2],h->sonar[3]);
    for(unsigned i=0;i<h->ppm.count && i<12;i++) PUT("%s%u",i?",":"",h->ppm.channel[i]);
    PUT("],\"motor_us\":[");
    for(unsigned i=0;i<8;i++) PUT("%s%u",i?",":"",h->motors[i]);
    PUT("],\"servo_us\":[%u,%u,%u,%u],\"events\":[%u,%u,%u,%u],\"i2c3\":[%u,%u,%u,%u],\"fence_enabled\":%u,\"fence\":%u}\r\n",
        h->servos[0],h->servos[1],h->servos[2],h->servos[3],
        U(h->pulses[0]),U(h->pulses[1]),U(h->pulses[2]),U(h->pulses[3]),
        U(h->ext_mask[0]),U(h->ext_mask[1]),U(h->ext_mask[2]),U(h->ext_mask[3]),U(h->cfg.fence),U(h->fence_breach));
    return n;
}
