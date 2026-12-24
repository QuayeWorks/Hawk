/* Rev 4. Only the physical USB console has a line-command parser.
 * USART2 and UART8 cannot invoke a diagnostic action, even via MSP writes. */
#include "board.h"
#include <string.h>
#include <stdio.h>

enum { RX_SIZE=1024, TX_SIZE=4096, TEXT_SIZE=64, LINE_TTL_MS=2000 };
typedef struct {
    uint8_t byte, buf[RX_SIZE];
    volatile uint16_t head,tail;
    volatile uint32_t lost;
    uint32_t seen;
} Rx;
typedef struct {
    uint8_t buf[TX_SIZE];
    uint16_t head,tail,active;
    Msp msp;
} Tx;
static const IRQn_Type vectors[UARTS]={USART1_IRQn,USART2_IRQn,UART8_IRQn,USART3_IRQn,USART6_IRQn};
static Rx input[UARTS];
static Tx output[GNSS1];
static uint32_t rejected;
static bool permit,discard;
static uint32_t permit_start,line_start;
static uint8_t length;
static char line[TEXT_SIZE];

void USART1_IRQHandler(void){HAL_UART_IRQHandler(&ports[CONSOLE]);}
void USART2_IRQHandler(void){HAL_UART_IRQHandler(&ports[COMPANION]);}
void UART8_IRQHandler(void) {HAL_UART_IRQHandler(&ports[RADIO]);}
void USART3_IRQHandler(void){HAL_UART_IRQHandler(&ports[GNSS1]);}
void USART6_IRQHandler(void){HAL_UART_IRQHandler(&ports[GNSS2]);}

static void receive(unsigned n){
    if (HAL_UART_Receive_IT(&ports[n],&input[n].byte,1)!=HAL_OK) input[n].lost++;
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *u){
    for(unsigned n=0;n<UARTS;n++){
        if(u!=&ports[n]) continue;
        Rx *r=&input[n];
        uint16_t next=(r->head+1u)&(RX_SIZE-1u);
        if(next==r->tail || u->ErrorCode) r->lost++;
        else {
            r->buf[r->head]=r->byte;
            __DMB();
            r->head=next;
        }
        receive(n);
        break;
    }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *u){
    for(unsigned n=0;n<UARTS;n++) if(u==&ports[n]){
        input[n].lost++;
        if(u->RxState==HAL_UART_STATE_READY) receive(n);
        break;
    }
}

/* TX uses whole frames and one in-flight contiguous span per port.
 * Only this foreground function releases the span after HAL signals TC. */
static void flush(unsigned n){
    Tx *t=&output[n];
    if(ports[n].gState!=HAL_UART_STATE_READY) return;
    t->tail=(t->tail+t->active)&(TX_SIZE-1);
    t->active=0;
    if(t->head==t->tail) return;
    uint16_t size=t->head>t->tail ? t->head-t->tail : TX_SIZE-t->tail;
    if(HAL_UART_Transmit_IT(&ports[n],t->buf+t->tail,size)==HAL_OK) t->active=size;
}
static void queue(unsigned n,const void *src,size_t size){
    Tx *t=&output[n];
    const uint8_t *b=src;
    if(size>((t->tail-t->head-1u)&(TX_SIZE-1u))){rejected++;return;}
    for(size_t i=0;i<size;i++){
        t->buf[t->head]=b[i];
        t->head=(t->head+1)&(TX_SIZE-1);
    }
}
static void say(const char *s){queue(CONSOLE,s,strlen(s));}
static void ack(bool ok){say(ok?"OK\r\n":"ERR refused\r\n");}

static bool number(const char **cursor,unsigned *value,char end){
    unsigned u=0;
    const char *p=*cursor;
    if(*p<'0'||*p>'9') return false;
    do{
        if (u>999) return false;
        u=10u*u+(*p++-'0');
    }while(*p>='0' && *p<='9');
    if(*p!=end) return false;
    *value=u; *cursor=p+1;
    return true;
}

static void command(void){
    static char json[3072];
    const char *p=line;
    if(strncmp(p,"QW ",3)) return;
    p+=3;
    if(!strcmp(p,"STOP")){
        permit=false;
        output_stop(); rail_set(0); ack(true);
    }else if(!strcmp(p,"STATUS")||!strcmp(p,"LEGACY")){
        size_t n=(*p=='S')?snapshot(&hawk,json,sizeof json):legacy(&hawk,json,sizeof json);
        if(n) queue(CONSOLE,json,n); else ack(false);
    }else if(!strcmp(p,"HELP")){
        say("QWH1 bench | QW STATUS / LEGACY / STOP / EJECT / LOG OFF\r\n"
            "QW BENCH then one QW action within 5 s: RAIL mask / TEST M|S channel us / LOG ON / SCAN\r\n");
    }else if(!strcmp(p,"EJECT")){
        permit=false;storage_eject();ack(hawk.sd==SD_EJECTED || !hawk.inserted);
    }else if(!strcmp(p,"LOG OFF")){
        log_stop();ack(!hawk.log_on && hawk.sd!=SD_ERROR);
    }else if(!strcmp(p,"BENCH")){
        permit=true; permit_start=HAL_GetTick();say("OK one action within 5 s\r\n");
    }else{
        bool authorized=permit && recent(HAL_GetTick(),permit_start,5000);
        permit=false;
        if(!authorized){say("ERR QW BENCH required\r\n");return;}
        if(!strncmp(p,"RAIL ",5)){
            unsigned mask;
            p+=5;
            if(!number(&p,&mask,0)||mask>15){ack(false);return;}
            output_stop();rail_set(mask);ack(hawk.rails==mask);
        }else if(!strncmp(p,"TEST ",5)){
            unsigned channel,pulse;
            char kind=p[5];
            if ((kind!='M' && kind!='S') || p[6]!=' '){ack(false);return;}
            p+=7;
            if(!number(&p,&channel,' ') || !number(&p,&pulse,0) || !channel ||
               channel>(kind=='M'?8u:4u) || pulse<1000u || pulse>(kind=='M'?1050u:2000u)){
                ack(false);return;
            }
            ack(test_pwm(kind,channel,pulse));
        }else if(!strcmp(p,"SCAN")){
            i2c_scan();say("OK read i2c3 in QW STATUS\r\n");
        }else if(!strcmp(p,"LOG ON")) ack(log_start());
        else ack(false);
    }
}

static void parse(unsigned n,uint8_t ch){
    if(n>=GNSS1){gps_byte(&hawk.gps[n-GNSS1],ch,hawk.now);return;}
    Msp *m=&output[n].msp;
    if(m->mode || ch=='$'){
        uint8_t response[261];
        if(n==CONSOLE){
            if (length) discard=true;
            permit=false; length=0;
        }
        size_t count=msp_byte(m,ch,&hawk,response);
        if(count) queue(n,response,count);
        return;
    }
    if(n!=CONSOLE) return;
    bool end=ch=='\n'||ch=='\r';
    if(length && !recent(HAL_GetTick(),line_start,LINE_TTL_MS)) discard=true;
    if(discard || (!end && (ch<32 || ch>126 || length>=sizeof(line)-1))){
        length=0; discard=!end; permit=false; return;
    }
    if(end){
        if(length){line[length]=0; command();}
        length=0;
    }else{
        if(!length) line_start=HAL_GetTick();
        line[length++]=(char)ch;
    }
}

void link_init(void){
    for(unsigned n=0;n<UARTS;n++){
        HAL_NVIC_SetPriority(vectors[n],6,0);
        receive(n);
        HAL_NVIC_EnableIRQ(vectors[n]);
    }
}
void link_poll(void){
    uint32_t lost=rejected;
    if (permit && !recent(HAL_GetTick(),permit_start,5000)) permit=false;
    for(unsigned n=0;n<UARTS;n++){
        Rx *r=&input[n];
        if (n>=GNSS1 && ports[n].Init.BaudRate!=hawk.cfg.baud[n-GNSS1]){
            HAL_NVIC_DisableIRQ(vectors[n]);
            uart_retime((uint8_t)n,hawk.cfg.baud[n-GNSS1]);
            r->tail=r->head;
            hawk.gps[n-GNSS1]=(Gps){0};
            receive(n);
            HAL_NVIC_EnableIRQ(vectors[n]);
        }
        if (ports[n].RxState==HAL_UART_STATE_READY){
            HAL_NVIC_DisableIRQ(vectors[n]);
            if(ports[n].RxState==HAL_UART_STATE_READY) receive(n);
            HAL_NVIC_EnableIRQ(vectors[n]);
        }
        lost+=r->lost;
        if (r->seen!=r->lost){
            r->seen=r->lost; r->tail=r->head;
            if(n==CONSOLE){permit=false;discard=true;length=0;}
            if(n<GNSS1) output[n].msp.mode=0;
            else hawk.gps[n-GNSS1].n=0;
        }
        /* A flooding peripheral cannot starve the other links. */
        for(unsigned k=0;k<96 && r->tail!=r->head && r->seen==r->lost;k++){
            __DMB();
            uint8_t c=r->buf[r->tail];
            __DMB();
            r->tail=(r->tail+1)&(RX_SIZE-1);
            parse(n,c);
        }
        if(n<GNSS1) flush(n);
    }
    hawk.uart_drop=lost;
}
