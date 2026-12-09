#include <stdint.h>
#include "hw.h"
#include "st7789.h"
#include "agr12.h"
#include "filter.h"
#include "bp_live.h"
static bp_result demo;
static uint8_t demo_mode; /* 0=none, 1=bench result */
static uint32_t start_cycles;
#define MEASURE_MS 30000u
#define CUFF_SLOTS 30u
#define CUFF_INTERVAL_MS 1000u
static int32_t cuff_data[CUFF_SLOTS];
static uint8_t cuff_valid[CUFF_SLOTS];
static unsigned cuff_count;
static uint32_t latest_sample_ms;
static uint8_t have_slot_sample;
static uint32_t cycles(void){return REG32(0xE0001004u);}
static void clock_init(void){REG32(0xE000EDFCu)|=1u<<24;REG32(0xE0001004u)=0;REG32(0xE0001000u)|=1u;}

/* STM32F103RCT6 + ST7789 + AGR12040C00 (3-byte I2C).
 * PB0 START, PB1 STOP, PB10 RESET, each button to GND.
 * Inputs configured as pull-ups, active LOW.
 * IMPORTANT: this is a non-medical pressure prototype.
 * STOP only changes the software state. It DOES NOT release pressure.
 * An independent manual pressure release must be available.
 */

#define BTN_START 0u
#define BTN_STOP  1u
#define BTN_RESET 10u
#define BTN_COUNT 3u
#define BASELINE_SUBTRACT_TENTHS 300 /* 30.0 mmHg; experimental display shift */

static const uint8_t btn_pin[BTN_COUNT] = {
    BTN_START, BTN_STOP, BTN_RESET
};

/* Purely polled debounce; one event per press (no repeated presses). */
typedef struct {
    uint8_t last_raw;
    uint8_t stable;
    uint8_t count;
} button_t;
static button_t btn[BTN_COUNT];
static uint8_t run_state = 0u; /* 0=READY, 1=MEASURING, 2=STOPPED */
static uint8_t has_valid = 0u;
static int32_t latest_base10 = 0;
static uint32_t ok_count=0, crc_count=0, i2c_count=0, range_count=0;
static int last_err=0;

static void u32str(uint32_t n, char *out) {
    char reverse[12]; unsigned i=0,j=0;
    do {reverse[i++]=(char)('0'+ n%10u);n/=10u;} while (n && i<sizeof(reverse));
    while(i)out[j++]=reverse[--i];
    out[j]=0;
}

static void dec1_signed(int32_t value, char *out) {
    uint32_t absval = (value<0) ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
    char tmp[14]; unsigned i=0;
    u32str(absval/10u,tmp);
    if(value<0) out[i++]='-';
    for(unsigned k=0;tmp[k];k++) out[i++]=tmp[k];
    out[i++]='.'; out[i++]=(char)('0'+absval%10u); out[i]=0;
}
/* USART1 TX: STM32 PA9 -> ESP32-S3 GPIO1 (UART RX).
 * Assumes reset-default HSI 8 MHz (PCLK2 = 8 MHz), as in hw.c.
 * UART 115200 baud, 8 data bits, no parity, 1 stop bit.
 * Only valid live pressure values are sent, as: P:123.4\n
 */
static void uart1_init(void) {
    RCC_APB2ENR |= (1u << 2) | (1u << 14); /* GPIOA + USART1 clock */
    gpio_mode(GPIOA_BASE, 9u, 0xBu);       /* PA9: alternate push-pull, 50 MHz */
    USART1_CR1 = 0u;
    USART1_BRR = 0x45u;                    /* 8 MHz / 115200 -> BRR 0x45 */
    USART1_CR1 = (1u << 13) | (1u << 3);  /* USART enabled + TX enabled */
}

static void uart1_send_char(char ch) {
    uint32_t timeout = 100000u;
    while ((USART1_SR & (1u << 7)) == 0u && timeout != 0u) {
        --timeout;
    }
    if (timeout != 0u) USART1_DR = (uint8_t)ch;
}

static void uart1_send_pressure10(int32_t pressure10) {
    char number[24];
    dec1_signed(pressure10, number);
    uart1_send_char('P');
    uart1_send_char(':');
    for (unsigned i = 0; number[i] != '\0'; i++) {
        uart1_send_char(number[i]);
    }
    uart1_send_char('\n');
}

static void uart1_send_u32(uint32_t v) {
    char buf[16];
    u32str(v, buf);
    for (unsigned i = 0; buf[i] != '\0'; i++) {
        uart1_send_char(buf[i]);
    }
}

static void uart1_send_result(int sys, int dia, int pulse) {
    if (sys < 0) sys = 0;
    if (dia < 0) dia = 0;
    if (pulse < 0) pulse = 0;
    uart1_send_char('R');
    uart1_send_char(':');
    uart1_send_u32((uint32_t)sys);
    uart1_send_char(',');
    uart1_send_u32((uint32_t)dia);
    uart1_send_char(',');
    uart1_send_u32((uint32_t)pulse);
    uart1_send_char('\n');
}

static void buttons_init(void) {
    RCC_APB2ENR |= (1u<<3); /* GPIOB clock */
    for(unsigned i=0;i<BTN_COUNT;i++) {
        uint8_t pin=btn_pin[i];
        GPIO_BSRR(GPIOB_BASE)=1u<<pin; /* ODR=1 => internal pull-up */
        gpio_mode(GPIOB_BASE,pin,0x8u); /* input pull-up/down */
        btn[i].last_raw=0; btn[i].stable=0; btn[i].count=0;
    }
}
static uint8_t button_pressed(unsigned i) {
    return (GPIO_IDR(GPIOB_BASE)&(1u<<btn_pin[i])) ? 0u : 1u;
}
/* START starts updating measurement; STOP holds last displayed value.
 * RESET goes back to READY and sets displayed pressure to zero.
 * No button physically releases pressure or changes sensor calibration.
 */
static void button_action(unsigned i) {
    if(i==0u) {                 /* START */
        run_state=1u;
        demo_mode=0; demo=(bp_result){0};
        bp_live_reset(); start_cycles=cycles();
        cuff_count=0; have_slot_sample=0; latest_sample_ms=0; latest_base10=0;
        filter_reset();
        has_valid=0u;          /* Wait for a NEW valid sample */
    } else if(i==1u) {         /* STOP */
        if(run_state==1u){demo=(bp_result){0};demo_mode=0;} /* STOP cancels incomplete window */
        run_state=2u;
    } else if(i==2u) {         /* RESET */
        run_state=0u;
        demo_mode=0; demo=(bp_result){0};
        bp_live_reset(); start_cycles=cycles();
        cuff_count=0; have_slot_sample=0; latest_sample_ms=0; latest_base10=0;
        filter_reset();
        latest_base10=0;
        has_valid=1u;          /* READY screen displays 0.0 */
    }
}
static void buttons_poll(void) {
    for(unsigned i=0;i<BTN_COUNT;i++) {
        uint8_t raw=button_pressed(i);
        if(raw!=btn[i].last_raw) {
            btn[i].last_raw=raw;btn[i].count=0;
        } else if(btn[i].count<3u) {
            btn[i].count++;
            if(btn[i].count==3u && raw!=btn[i].stable) {
                btn[i].stable=raw;
                if(raw) button_action(i);
            }
        }
    }
}
/* JARVIS UI: measured CUFF statistics, not clinical BP. */
#define UI_BG 0x08A4u
#define UI_PANEL 0x19A8u
#define UI_MUTED 0x9DD9u
#define UI_LINE 0x294Au
#define UI_TEAL 0x27DDu
static void draw_static_ui(void) {
    lcd_clear(UI_BG);
    lcd_rect(0,0,240,30,UI_PANEL);
    lcd_text(66,5,"JARVIS",COLOR_WHITE,3);
    lcd_text(12,37,"SYS DEMO",UI_MUTED,2);
    lcd_text(142,75,"MMHG",UI_MUTED,1);
    lcd_rect(12,94,216,1,UI_LINE);
    lcd_text(12,101,"DIA DEMO",UI_MUTED,2);
    lcd_text(142,139,"MMHG",UI_MUTED,1);
    lcd_text(12,158,"CUFF TREND",UI_MUTED,1);
    lcd_rect(10,190,220,24,UI_PANEL);
    lcd_text(18,197,"CUFF",UI_TEAL,1);
    lcd_text(183,197,"MMHG",UI_MUTED,1);
    lcd_rect(0,218,240,22,UI_PANEL);
}
/* Display real one-second CUFF samples, fixed scale 0-300 mmHg.
 * Never display a fabricated ECG waveform. Missing samples break the line. */
static void trend_line(int x,int y,int ex,int ey) {
    int dx=ex-x,dy=ey-y,sy=1;
    if(dy<0){dy=-dy;sy=-1;}
    int err=dx-dy;
    for(;;){
        lcd_rect((uint16_t)x,(uint16_t)y,1,1,UI_TEAL);
        if(x==ex && y==ey)break;
        int e=2*err;
        if(e>-dy){err-=dy;x++;}
        if(e<dx){err+=dx;y+=sy;}
    }
}
static int trend_y(int32_t p){
    if(p<0)p=0;
    if(p>3000)p=3000;
    return 186-(int)(p*20/3000);
}
static void refresh_lcd(void) {
    static uint8_t ps=255,pv=255,pd=255;
    static unsigned old_sec=99;
    static int old_sys=-1,old_dia=-1,old_valid=-1;
    unsigned sec=cuff_count;
    if(sec>30u)sec=30u;
    uint8_t valid=sec?cuff_valid[sec-1]:1u;
    int32_t value=sec?cuff_data[sec-1]:0;
    if(value<0)value=0;
    char str[24];
    if(pd!=demo_mode || old_sys!=demo.sys || old_dia!=demo.dia || old_valid!=demo.valid){
        lcd_rect(12,53,126,35,UI_BG);
        lcd_rect(12,117,126,35,UI_BG);
        if(demo_mode && demo.valid){
            u32str(demo.sys,str);lcd_text(12,53,str,COLOR_WHITE,5);
            u32str(demo.dia,str);lcd_text(12,117,str,COLOR_WHITE,5);
        }else{
            lcd_text(12,53,"---",COLOR_WHITE,5);
            lcd_text(12,117,"---",COLOR_WHITE,5);
        }
    }
    if(ps!=run_state || old_sec!=sec || pv!=valid){
        lcd_rect(54,192,125,20,UI_PANEL);
        if(valid){dec1_signed(value,str);lcd_text(54,195,str,UI_TEAL,2);}
        else lcd_text(54,197,"NO DATA",COLOR_RED,1);
        if(old_sec!=sec || ps!=run_state){
            lcd_rect(12,166,216,21,UI_BG);
            for(unsigned i=0;i<sec;i++){
                if(!cuff_valid[i])continue;
                int x=12+(int)i*215/29, y=trend_y(cuff_data[i]);
                if(i && cuff_valid[i-1])trend_line(12+(int)(i-1)*215/29,trend_y(cuff_data[i-1]),x,y);
                else lcd_rect((uint16_t)x,(uint16_t)y,1,1,UI_TEAL);
            }
        }
        lcd_rect(0,218,240,22,UI_PANEL);
        unsigned remain=30u-sec;
        str[0]=(char)('0'+remain/10u);str[1]=(char)('0'+remain%10u);
        str[2]=' ';str[3]='S';str[4]='E';str[5]='C';str[6]=0;
        lcd_text(84,222,str,UI_TEAL,2);
    }
    ps=run_state;pv=valid;pd=demo_mode;old_sec=sec;
    old_sys=demo.sys;old_dia=demo.dia;old_valid=demo.valid;
}

static void capture_cuff_slots(uint32_t elapsed);
static void read_pressure(void) {
    uint8_t b[3]={0,0,0};
    int rc=agr_read3(b);
    if(rc!=0) {
        i2c_count++;last_err=rc;
        if(run_state==1u) { has_valid=0u; filter_reset(); bp_live_error(); demo=(bp_result){0}; }
        return;
    }
    if((uint8_t)(b[0]^b[1])!=b[2]) {
        crc_count++;last_err=-50;
        if(run_state==1u) { has_valid=0u; filter_reset(); bp_live_error(); demo=(bp_result){0}; }
        return;
    }
    int16_t raw=(int16_t)(((uint16_t)b[0]<<8)|b[1]);
    if(raw<0 || raw>400) {
        range_count++;last_err=-51;
        if(run_state==1u) { has_valid=0u; filter_reset(); bp_live_error(); demo=(bp_result){0}; }
        return;
    }
    ok_count++;last_err=0;
    /* Pressure in tenths of mmHg; -30 mmHg display shift ONLY.
     * This must not be treated as a calibrated blood pressure. */
    uint32_t mmhg10=((uint32_t)raw*750062u+50000u)/100000u;
    if(run_state==1u) {
        int32_t raw_pressure10=(int32_t)mmhg10-BASELINE_SUBTRACT_TENTHS;
        uint32_t elapsed=(cycles()-start_cycles)/8000u;
        capture_cuff_slots(elapsed);
        if(elapsed>=MEASURE_MS)return;
        bp_live_add(elapsed,(int32_t)mmhg10);
        latest_base10=filter_update((int32_t)mmhg10);
        has_valid=1u; have_slot_sample=1u; latest_sample_ms=elapsed;
        uart1_send_pressure10(raw_pressure10); /* Preserve unfiltered signed research data */
    }
}
/* One snapshot per completed second. Missing slots are marked invalid,
 * never filled with a repeated or fabricated sample. Fast samples go to bp_live_add for measured oscillation amplitudes and pulse. */
static void capture_cuff_slots(uint32_t elapsed) {
    while(cuff_count<CUFF_SLOTS && elapsed >= (cuff_count+1u)*CUFF_INTERVAL_MS){
        uint32_t lo=cuff_count*CUFF_INTERVAL_MS;
        uint32_t hi=lo+CUFF_INTERVAL_MS;
        cuff_valid[cuff_count]=(have_slot_sample && latest_sample_ms>=lo && latest_sample_ms<hi);
        cuff_data[cuff_count]=cuff_valid[cuff_count]?latest_base10:0;
        cuff_count++;
    }
}
int main(void) {
    clock_init();
    uart1_init();
    buttons_init();
    lcd_init();
    agr_init();
    draw_static_ui();
    refresh_lcd();
    unsigned displayed_slots=0;
    uint8_t displayed_state=0;
    for(;;) {
        buttons_poll();
        if(run_state==1u) capture_cuff_slots((cycles()-start_cycles)/8000u);
        if(run_state==1u && (cycles()-start_cycles)/8000u<MEASURE_MS) read_pressure();
        else delay_ms(20);
        buttons_poll();
        uint32_t now=cycles();
        /* Finish once, using samples acquired within the 30-second window. */
        if(run_state==1u) capture_cuff_slots((now-start_cycles)/8000u);
        if(run_state==1u && (now-start_cycles)/8000u>=MEASURE_MS){
            demo=bp_cuff_stats30(cuff_data,cuff_valid,cuff_count); demo_mode=1; run_state=2u;
            if(demo.valid){
                uart1_send_result(demo.sys, demo.dia, demo.pulse);
                delay_ms(50);
                uart1_send_result(demo.sys, demo.dia, demo.pulse);
            }
        }
        if(displayed_state!=run_state || displayed_slots!=cuff_count){
            refresh_lcd(); displayed_state=run_state; displayed_slots=cuff_count;
        }
    }
}
