/* Bench outputs are inactive until a bounded test is requested. No flight mixer. */
#include "local.h"
#include <string.h>

static volatile uint32_t test_start,rail_start;
static volatile bool active,rail_timer;
static volatile uint8_t echo_index=255;
static volatile uint32_t echo_start,echo_width;
static volatile bool have_rise;
static volatile uint32_t imu_count[2];
static Ppm ppm_isr;
static GPIO_TypeDef *const trigger[4]={GPIOF,GPIOF,GPIOG,GPIOF};
static const uint16_t trigpin[4]={P(11),P(12),P(2),P(10)};
static const uint16_t echopin[4]={P(11),P(12),P(10),P(0)};

void output_stop(void){
    uint32_t mask=__get_PRIMASK();
    __disable_irq();
    TIM1->CCER=0; TIM1->BDTR=0; TIM3->CCER=0; TIM5->CCER=0;
    TIM1->CR1=0; TIM3->CR1=0; TIM5->CR1=0;
    active=false;
    memset(hawk.motors,0,sizeof hawk.motors);
    memset(hawk.servos,0,sizeof hawk.servos);
    __set_PRIMASK(mask);
}

bool test_pwm(char kind,unsigned channel,unsigned pulse){
    bool servo=kind=='S';
    if((!servo && kind!='M') || channel==0 || channel>(servo?4u:8u) ||
        pulse<1000 || pulse>(servo?2000u:1050u)) return false;
    uint32_t mask=__get_PRIMASK();
    __disable_irq();
    if((servo && !(hawk.rails & SERVO)) || active){
        __set_PRIMASK(mask);
        return false;
    }
    output_stop();
    unsigned index=(channel-1)%4;
    TIM_TypeDef *tim=servo?TIM5:(channel<=4?TIM1:TIM3);
    tim->PSC=199; tim->ARR=19999; /* 1 MHz, 50 Hz. Scope checks only. */
    tim->CNT=0;
    tim->CCMR1=(6u<<4)|(6u<<12);
    tim->CCMR2=tim->CCMR1;
    switch(index){
        case 0:tim->CCR1=pulse; break;
        case 1:tim->CCR2=pulse; break;
        case 2:tim->CCR3=pulse; break;
        default:tim->CCR4=pulse; break;
    }
    tim->EGR=TIM_EGR_UG;
    tim->CCER=1u<<(4*index);
    if(tim==TIM1) tim->BDTR=TIM_BDTR_MOE;
    (servo?hawk.servos:hawk.motors)[channel-1]=pulse;
    test_start=HAL_GetTick();
    active=true;
    tim->CR1=TIM_CR1_CEN;
    __set_PRIMASK(mask);
    return true;
}

void rail_set(uint8_t bits){
    uint32_t mask=__get_PRIMASK();
    __disable_irq();
    uint16_t on=(bits&15u)<<4;
    if(!bits || (hawk.rails&~bits)) output_stop();
    if((hawk.rails & NAV) && !(bits & NAV)) nav_pins(false);
    GPIOI->BSRR=(RAIL_PINS & ~on)|((uint32_t)on<<16);
    if(!(hawk.rails & NAV) && (bits & NAV)) nav_pins(true);
    hawk.rails=bits&15u;
    rail_start=HAL_GetTick();
    rail_timer=on!=0;
    __set_PRIMASK(mask);
}

void io_deadlines(uint32_t now){
    if(active && !recent(now,test_start,500)) output_stop();
    if(rail_timer && !recent(now,rail_start,30000)) rail_set(0);
}

static void irq_on(IRQn_Type n){
    HAL_NVIC_SetPriority(n,3,0);
    HAL_NVIC_EnableIRQ(n);
}

void io_init(void){
    __HAL_RCC_TIM1_CLK_ENABLE(); __HAL_RCC_TIM3_CLK_ENABLE(); __HAL_RCC_TIM5_CLK_ENABLE();
    output_stop();
    gpio(GPIOA,P(8)|P(9)|P(10)|P(11),GPIO_MODE_AF_PP,GPIO_AF1_TIM1,GPIO_PULLDOWN);
    gpio(GPIOB,P(4)|P(5)|P(0)|P(1),GPIO_MODE_AF_PP,GPIO_AF2_TIM3,GPIO_PULLDOWN);
    gpio(GPIOA,P(0)|P(1)|P(2)|P(3),GPIO_MODE_AF_PP,GPIO_AF2_TIM5,GPIO_PULLDOWN);
    gpio(GPIOA,P(4),GPIO_MODE_INPUT,0,GPIO_NOPULL);
    gpio(GPIOF,P(9),GPIO_MODE_IT_RISING,0,GPIO_NOPULL);
    gpio(GPIOF,P(10)|P(11)|P(12),GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    gpio(GPIOG,P(2),GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    gpio(GPIOH,P(10)|P(11)|P(12),GPIO_MODE_IT_RISING_FALLING,0,GPIO_NOPULL);
    gpio(GPIOI,P(0),GPIO_MODE_IT_RISING_FALLING,0,GPIO_NOPULL);
    gpio(GPIOE,P(3)|P(4),GPIO_MODE_IT_RISING,0,GPIO_NOPULL);
    /* PI0 and PG0 cannot both use EXTI0. Barometers are polled independently. */
    gpio(GPIOG,P(0)|P(1),GPIO_MODE_INPUT,0,GPIO_NOPULL);
    irq_on(EXTI0_IRQn); irq_on(EXTI3_IRQn); irq_on(EXTI4_IRQn);
    irq_on(EXTI9_5_IRQn); irq_on(EXTI15_10_IRQn);

    gpio(GPIOB,P(6),GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    gpio(GPIOH,P(2),GPIO_MODE_ANALOG,0,GPIO_NOPULL);
    gpio(GPIOC,P(0),GPIO_MODE_ANALOG,0,GPIO_NOPULL);
    __HAL_RCC_ADC3_CLK_ENABLE();
    adc.Instance=ADC3;
    adc.Init=(ADC_InitTypeDef){.ClockPrescaler=ADC_CLOCK_ASYNC_DIV4,
        .Resolution=ADC_RESOLUTION_16B,.ScanConvMode=ADC_SCAN_DISABLE,
        .EOCSelection=ADC_EOC_SINGLE_CONV,.NbrOfConversion=1,
        .ExternalTrigConv=ADC_SOFTWARE_START,.ExternalTrigConvEdge=ADC_EXTERNALTRIGCONVEDGE_NONE,
        .ConversionDataManagement=ADC_CONVERSIONDATA_DR,.Overrun=ADC_OVR_DATA_OVERWRITTEN};
    if(HAL_ADC_Init(&adc)!=HAL_OK ||
       HAL_ADCEx_Calibration_Start(&adc,ADC_CALIB_OFFSET_LINEARITY,ADC_SINGLE_ENDED)!=HAL_OK)
        hawk.hw_error|=64;
    else GPIOB->BSRR=P(6); /* Shared TMUX1511 enable. Sample after settling. */
}

void EXTI3_IRQHandler(void){__HAL_GPIO_EXTI_CLEAR_IT(P(3)); ++imu_count[0];}
void EXTI4_IRQHandler(void){__HAL_GPIO_EXTI_CLEAR_IT(P(4)); ++imu_count[1];}
void EXTI9_5_IRQHandler(void){
    static uint32_t last;
    __HAL_GPIO_EXTI_CLEAR_IT(P(9));
    uint32_t now=micros();
    ppm_interval(&ppm_isr,now-last,HAL_GetTick());
    last=now;
}

static void echo(unsigned i){
    if(!__HAL_GPIO_EXTI_GET_IT(echopin[i])) return;
    __HAL_GPIO_EXTI_CLEAR_IT(echopin[i]);
    if(echo_index!=i) return;
    uint32_t t=micros();
    if((i==3?GPIOI:GPIOH)->IDR & echopin[i]) {
        echo_start=t;
        have_rise=true;
    } else if(have_rise) {
        echo_width=t-echo_start;
        echo_index=255;
        have_rise=false;
    }
}
void EXTI0_IRQHandler(void){echo(3);}
void EXTI15_10_IRQHandler(void){echo(0);echo(1);echo(2);}

static void sonar_step(void){
    static uint32_t t0,valid[4];
    static unsigned i=3;
    uint32_t t=micros();
    if(!(hawk.rails&SONAR)){
        echo_index=255; echo_width=0; have_rise=false;
        memset(hawk.sonar,0,sizeof hawk.sonar);
        t0=t;
        return;
    }
    for(unsigned j=0;j<4;j++)
        if(!recent(hawk.now,valid[j],450)) hawk.sonar[j]=0;
    if(echo_width){
        hawk.sonar[i]=distance_mm(echo_width);
        echo_width=0;
        valid[i]=hawk.now;
    }
    if(!recent(t,t0,38000) && echo_index==i){
        echo_index=255; hawk.sonar[i]=0;
    }
    if(!recent(t,t0,65000)){
        i=(i+1)%4;
        have_rise=false;
        echo_width=0;
        t0=t;
        trigger[i]->BSRR=trigpin[i];
        uint32_t start=micros();
        while(recent(micros(),start,12)) {}
        trigger[i]->BSRR=(uint32_t)trigpin[i]<<16;
        echo_index=(uint8_t)i;
    }
}

void io_service(void){
    uint32_t mask=__get_PRIMASK();
    __disable_irq();
    hawk.ppm=ppm_isr;
    __set_PRIMASK(mask);
    hawk.pulses[0]=imu_count[0]; hawk.pulses[1]=imu_count[1];
    hawk.core_power=(GPIOA->IDR&P(4))!=0;
    sonar_step();
    GPIOI->BSRR=(hawk.now%1000u<100u)?P(8):P(24);
}

static bool adc_sample(uint32_t ch,uint16_t *out){
    ADC_ChannelConfTypeDef sel={.Channel=ch,.Rank=ADC_REGULAR_RANK_1,
        .SamplingTime=ADC_SAMPLETIME_387CYCLES_5,.SingleDiff=ADC_SINGLE_ENDED,
        .OffsetNumber=ADC_OFFSET_NONE};
    if(HAL_ADC_ConfigChannel(&adc,&sel)!=HAL_OK) return false;
    uint32_t sum=0;
    for(unsigned j=0;j<5;j++){
        if(HAL_ADC_Start(&adc)!=HAL_OK || HAL_ADC_PollForConversion(&adc,2)!=HAL_OK){
            HAL_ADC_Stop(&adc);
            return false;
        }
        uint32_t sample=HAL_ADC_GetValue(&adc);
        if(j) sum+=sample;
        if(HAL_ADC_Stop(&adc)!=HAL_OK) return false;
    }
    *out=(uint16_t)((sum+2u)/4u);
    return true;
}

void read_battery(void){
    uint16_t v=0,i=0;
    if(!(hawk.hw_error&64u) && adc_sample(ADC_CHANNEL_13,&v) && adc_sample(ADC_CHANNEL_10,&i))
        power_convert(&hawk,v,i);
    else hawk.adc_ok=false;
}

void i2c_scan(void){
    memset(hawk.ext_mask,0,sizeof hawk.ext_mask);
    if(hawk.hw_error & 4u) return;
    for(unsigned a=8;a<=0x77;a++){
        if(HAL_I2C_IsDeviceReady(&buses[2],a<<1,1,2)==HAL_OK)
            hawk.ext_mask[a/32]|=1u<<(a%32);
        if(HAL_I2C_GetError(&buses[2])&HAL_I2C_ERROR_TIMEOUT) break;
    }
}
