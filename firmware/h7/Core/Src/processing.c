/* QW Hawk Rev 4. Sensor-frame estimates for bench comparison only. */
#include "hawk.h"
#include "flight_state.h"
#include "geofence.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define DEG 57.29577951308f
static int32_t signed16(const uint8_t *p) {
    uint32_t u=p[0]+256u*p[1];
    return (int32_t)(u^0x8000u)-32768;
}
static uint32_t raw24(const uint8_t *p) {
    return p[0]+256u*p[1]+65536u*p[2];
}
static void accepted(Sensor *s,uint32_t now) {
    s->at=now;
    if (!++s->samples) s->samples=1;
}
static void rejected(Sensor *s) {
    s->faults++;
    s->online=false;
}
void decode_imu(Imu *s,const uint8_t *data,const float bias[3],uint32_t now) {
    /* LSM6DS3TR-C OUTX_L_G ... OUTZ_H_XL, +/-500 dps and +/-4 g. */
    bool zero=true, high=true;
    for (unsigned j=0;j<12;j++) {
        zero &= data[j]==0;
        high &= data[j]==255;
    }
    if (zero || high) {rejected(&s->s);return;}
    for (unsigned i=0;i<3;i++) {
        s->g[i]=signed16(data+2*i)*0.01750f-bias[i];
        s->a[i]=signed16(data+6+2*i)*0.000122f;
    }
    accepted(&s->s,now);
}
bool decode_baro(Baro *s,const uint8_t *data,uint32_t now) {
    /* BMP580 temperature is signed Q16, pressure is unsigned Q6 in Pa. */
    float t=((int32_t)(raw24(data)^0x800000u)-8388608)/65536.0f;
    float pa=raw24(data+3)/64.0f;
    if (t < -40 || t > 85 || pa<30000 || pa>125000) {
        rejected(&s->s);
        return false;
    }
    s->temp=t;
    s->pa=pa;
    accepted(&s->s,now);
    return true;
}

void ppm_interval(Ppm *p,uint32_t dt,uint32_t now) {
    /* dt is the unsigned difference between two 1 MHz rising-edge stamps.
       Publish only after seeing a complete frame between two sync gaps. */
    if (dt>=3000) {
        if (dt<=30000 && p->sync && !p->invalid && p->n>=4) {
            for (unsigned k=0;k<12;k++) p->channel[k]=k<p->n?p->staged[k]:0;
            p->count=p->n;
            p->last=now;
            if (!++p->frames) p->frames=1;
        }
        p->sync=true;
        p->invalid=false;
        p->n=0;
    } else if (p->sync) {
        if (dt<850 || dt>2150 || p->n>=12) p->invalid=true;
        else p->staged[p->n++]=(uint16_t)dt;
    }
}
uint16_t distance_mm(uint32_t dt) {
    /* Air at ~20 C. Usable echo window 0.1 to 35 ms, round trip. */
    return dt<100 || dt>35000 ? 0 : (uint16_t)((343u*dt+1000u)/2000u);
}
void power_convert(Hawk *h,uint16_t v,uint16_t i) {
    const Config *c=&h->cfg;
    uint32_t interval=h->now-h->last_adc;
    bool prior=h->adc_ok;
    float previous=h->amps;
    h->adc[0]=v; h->adc[1]=i;
    h->last_adc=h->now;
    h->adc_ok=v<65535 && i<65535 && c->slope>0 && c->vref>0 && c->divider>0;
    if (!h->adc_ok) {h->volts=h->amps=0;return;}
    h->volts=(float)v*(c->vref/65535.0f)*c->divider;
    h->amps=fmaxf(0.f,(i*(c->vref/65535.0f)-c->zero)/c->slope);
    if (h->core_power && prior && interval<250) h->mah+=(previous+h->amps)*0.5f*(float)interval/3600.0f;
}

static int hex_digit(unsigned char c) {
    if (c>='0' && c<='9') return c-'0';
    c=(unsigned char)toupper(c);
    return c>='A' && c<='F'?c-'A'+10:-1;
}
static bool decimal(const char *s,double lo,double hi,double *out) {
    /* NMEA numbers use plain decimal ASCII only. */
    if (!s || !*s || strlen(s)>19) return false;
    const char *d=s+(*s=='-');
    if (!isdigit((unsigned char)*d)) return false;
    d+=strspn(d,"0123456789");
    if (*d=='.') {
        d++;
        if (!isdigit((unsigned char)*d)) return false;
        d+=strspn(d,"0123456789");
    }
    if (*d) return false;
    double v=strtod(s,NULL);
    if (!(v>=lo && v<=hi)) return false;
    *out=v;
    return true;
}
static bool uint_field(const char *s,unsigned maxv,uint8_t *out) {
    unsigned v=0;
    if (!*s || strlen(s)>3) return false;
    while (*s) {
        if (!isdigit((unsigned char)*s)) return false;
        v=v*10u+(unsigned)(*s++-'0');
    }
    if (v>maxv) return false;
    *out=(uint8_t)v;
    return true;
}
static bool coordinate(const char *s,const char *hem,bool longitude,int32_t *value) {
    double dm;
    const char *signs=longitude?"EW":"NS";
    if (!hem[0] || hem[1] || !strchr(signs,*hem) ||
        strspn(s,"0123456789")!=(size_t)(longitude?5:4) ||
        !decimal(s,0,longitude?18000:9000,&dm)) return false;
    int degrees=(int)(dm/100.0);
    double minutes=dm-100.0*degrees;
    if (minutes>=60) return false;
    int32_t scaled=(int32_t)llround((degrees+minutes/60)*1e7);
    *value=*hem==signs[0]?scaled:-scaled;
    return true;
}
static bool sentence(Gps *g,uint32_t now) {
    char *s=g->line+1;
    char *star=strchr(s,'*');
    if (!star || strlen(star)!=3 || star-s<6) return false;
    int a=hex_digit((unsigned char)star[1]),b=hex_digit((unsigned char)star[2]);
    if (a<0 || b<0) return false;
    uint8_t ck=0;
    for (char *p=s;p<star;p++) ck^=(uint8_t)*p;
    if (ck!=(a*16+b)) return false;
    *star=0;
    char *f[24]={s};
    unsigned n=1;
    for (char *p=s;p<star;p++) {
        if (*p!=',') continue;
        if (n>=24) return false;
        *p=0; f[n++]=p+1;
    }
    if (strlen(f[0])!=5 || !isupper((unsigned char)s[0]) || !isupper((unsigned char)s[1])) return false;
    if (!strcmp(s+2,"GGA")) {
        uint8_t q,sats;
        int32_t lat,lon;
        double hdop,alt;
        if (n<7 || !uint_field(f[6],8,&q)) return false;
        /* Dead reckoning, manual and simulation fixes are ineligible. */
        if (q==0 || q>=6) {g->quality=0;g->motion_ok=false;return true;}
        if (n<11 || !coordinate(f[2],f[3],false,&lat) ||
            !coordinate(f[4],f[5],true,&lon) || !uint_field(f[7],99,&sats) ||
            !decimal(f[8],0.01,100,&hdop) || !decimal(f[9],-1000,60000,&alt) ||
            strcmp(f[10],"M")) return false;
        g->lat=lat;g->lon=lon;g->altitude=(float)alt;g->hdop=(float)hdop;
        g->sats=sats;g->quality=q;g->time=now;
    } else if (!strcmp(s+2,"RMC")) {
        if (n<3) return false;
        if (!strcmp(f[2],"V")) {g->quality=0;g->motion_ok=false;return true;}
        double knots,course=0;
        if (n<9 || strcmp(f[2],"A") || !decimal(f[7],0,1200,&knots) ||
            (*f[8] && !decimal(f[8],0,360,&course))) return false;
        g->speed=(float)(knots*1852.0/3600.0);
        g->course=(float)course;
        g->motion_ms=now;
        g->motion_ok=true;
    }
    return true;
}
void gps_byte(Gps *g,uint8_t byte,uint32_t now) {
    if (byte=='$') { g->line[0]='$';g->n=1;return; }
    if (!g->n) return;
    if (byte=='\r' || byte=='\n') {
        g->line[g->n]=0;
        if (sentence(g,now)) g->sentences++;
        else g->bad++;
        g->n=0;
    } else if (byte<32 || byte>126 || g->n>=sizeof(g->line)-1) {
        g->n=0;g->bad++;
    } else g->line[g->n++]=(char)byte;
}

static bool fresh(const Sensor *s,uint32_t now,unsigned interval) {
    return s->online && s->samples && recent(now,s->at,interval);
}
static uint8_t choose(bool first,bool second,uint8_t prior) {
    if (second && (!first || prior==1)) return 1;
    return first?0:NO_SOURCE;
}
static float norm(float x,float y,float z) {
    return sqrtf(x*x+y*y+z*z);
}
static float delta(const float a[3],const float b[3]) {
    return norm(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
}
static float wrap(float v) {
    v=fmodf(v,360);
    return v>180?v-360:(v < -180?v+360:v);
}
static void inertial(Hawk *h,uint32_t us) {
    Imu *a=h->imu,*b=a+1;
    bool x=fresh(&a->s,h->now,50),y=fresh(&b->s,h->now,50);
    h->imu_da=x&&y?delta(a->a,b->a):0;
    h->imu_dg=x&&y?delta(a->g,b->g):0;
    /* Two disagreeing sensors do not form a majority. */
    h->imu_conflict=h->imu_da>0.35f || h->imu_dg>40.0f;
    uint8_t prev=h->selected_imu;
    h->selected_imu=h->imu_conflict?NO_SOURCE:choose(x,y,prev);
    Attitude *r=&h->attitude;
    if (h->selected_imu==NO_SOURCE) {r->initialized=false;return;}
    Imu *s=&h->imu[h->selected_imu];
    if (prev==h->selected_imu && r->initialized && h->attitude_seq==s->s.samples) return;
    float dt=(us-r->us)*1e-6f;
    float g=norm(s->a[0],s->a[1],s->a[2]);
    bool level_ref=g>=0.80f && g<=1.20f;
    float roll=atan2f(s->a[1],s->a[2])*DEG;
    float pitch=atan2f(-s->a[0],hypotf(s->a[1],s->a[2]))*DEG;
    if (!r->initialized || dt>0.050f || prev!=h->selected_imu) {
        if (!level_ref) {r->initialized=false;return;}
        r->roll=roll;r->pitch=pitch;r->yaw=0;
        r->initialized=true;
    } else {
        /* Small-angle complementary filter. Keep yaw relative to initialization. */
        r->roll=wrap(r->roll+s->g[0]*dt);
        r->pitch=wrap(r->pitch+s->g[1]*dt);
        r->yaw=wrap(r->yaw+s->g[2]*dt);
        if (level_ref) {
            float w=dt/(0.45f+dt);
            r->roll=wrap(r->roll+w*wrap(roll-r->roll));
            r->pitch=wrap(r->pitch+w*wrap(pitch-r->pitch));
        }
    }
    r->tilt=acosf(fminf(1,fmaxf(-1,cosf(r->roll/DEG)*cosf(r->pitch/DEG))))*DEG;
    r->rate=norm(s->g[0],s->g[1],s->g[2]);
    r->us=us;h->attitude_seq=s->s.samples;
}
static void pressure(Hawk *h) {
    Baro *a=h->baro,*b=a+1;
    bool x=fresh(&a->s,h->now,250),y=fresh(&b->s,h->now,250);
    h->baro_dp=x&&y?fabsf(a->pa-b->pa):0;
    h->baro_conflict=h->baro_dp>250;
    uint8_t prev=h->selected_baro;
    h->selected_baro=h->baro_conflict?NO_SOURCE:choose(x,y,prev);
    if (h->selected_baro==NO_SOURCE) {
        h->pressure_init=false;h->pressure=h->altitude=h->vz=0;return;
    }
    Baro *s=&h->baro[h->selected_baro];
    if (prev==h->selected_baro && h->pressure_init && h->pressure_seq==s->s.samples) return;
    float alt=44330.0f*(1.0f-powf(s->pa/h->cfg.p0,0.19029496f));
    float dt=(s->s.at-h->pressure_ms)*0.001f;
    if (prev!=h->selected_baro || !h->pressure_init || dt<=0 || dt>0.25f) {
        h->altitude=alt;h->vz=0;
    } else {
        float diff=(alt-h->altitude)*dt/(dt+0.2f);
        h->altitude+=diff;
        h->vz+=(diff/dt-h->vz)*dt/(dt+0.6f);
    }
    h->pressure=s->pa;
    h->pressure_seq=s->s.samples;
    h->pressure_ms=s->s.at;
    h->pressure_init=true;
}
static void compass(Hawk *h) {
    h->heading_ok=false;
    if (!fresh(&h->mag,h->now,250) || !h->attitude.initialized) return;
    float v[3];
    for (size_t i=0;i<3;i++) v[i]=(h->field[i]-h->cfg.mag_bias[i])*h->cfg.mag_gain[i];
    float r=h->attitude.roll/DEG,p=h->attitude.pitch/DEG;
    float x=v[0]*cosf(p)+(v[1]*sinf(r)+v[2]*cosf(r))*sinf(p);
    float y=v[1]*cosf(r)-v[2]*sinf(r);
    if (hypotf(x,y)<1) return;
    h->heading=fmodf(atan2f(-y,x)*DEG+360,360);
    h->heading_ok=true;
}
static void position(Hawk *h) {
    bool valid[2];
    for (size_t i=0;i<2;i++) {
        Gps *g=&h->gps[i];
        if (!(h->rails&NAV)) {
            g->quality=0;
            g->motion_ok=false;
            g->n=0;
        }
        if (!recent(h->now,g->time,1500)) g->quality=0;
        if (!recent(h->now,g->motion_ms,1500) || !g->motion_ok) {
            g->motion_ok=false;g->course=g->speed=0;
        }
        valid[i]=g->quality && g->sats>=h->cfg.gps_min && g->hdop>0 && g->hdop<=h->cfg.hdop;
    }
    h->selected_gps=choose(valid[0],valid[1],h->selected_gps);
    h->fence_breach=false;
    if (h->selected_gps!=NO_SOURCE && h->cfg.fence) {
        Gps *g=&h->gps[h->selected_gps];
        h->fence_breach=Geofence_Breached(g->lat/1e7,g->lon/1e7,g->altitude,
          h->cfg.lat,h->cfg.lon,h->cfg.ground,h->cfg.radius,h->cfg.ceiling);
    }
}
void estimate(Hawk *h,uint32_t us) {
    inertial(h,us);
    pressure(h);
    compass(h);
    position(h);
    if (!recent(h->now,h->last_adc,250)) h->adc_ok=false;
    uint32_t flags=0;
    if (h->attitude.initialized) flags|=FS_HEALTH_IMU_OK_BIT;
    if (h->heading_ok) flags|=FS_HEALTH_COMPASS_OK_BIT;
    if (h->selected_baro!=NO_SOURCE) flags|=FS_HEALTH_BARO_OK_BIT;
    if (h->selected_gps!=NO_SOURCE) flags|=FS_HEALTH_GPS_OK_BIT;
    if (h->ppm.frames && h->ppm.count>=4 && recent(h->now,h->ppm.last,150)) flags|=FS_HEALTH_RC_OK_BIT;
    if ((h->rails&SONAR) && (h->sonar[0] || h->sonar[1] || h->sonar[2] || h->sonar[3])) flags|=FS_HEALTH_SONAR_OK_BIT;
    if (h->core_power && h->adc_ok && h->cfg.cells && h->volts>=h->cfg.cells*h->cfg.warning &&
        h->volts<=h->cfg.cells*4.4f) flags|=FS_HEALTH_BATT_OK_BIT;
    /* No EKF convergence, battery-load validation, ready or armed assertion. */
    h->health=flags;
}
