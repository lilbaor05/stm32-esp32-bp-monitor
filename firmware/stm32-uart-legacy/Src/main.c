#include <stdint.h>
#include "hw.h"
#include "st7789.h"
#include "agr12.h"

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
#define BASELINE_SUBTRACT_TENTHS 0 /* test without the old -30 mmHg display shift; not calibrated */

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
        has_valid=0u;          /* Wait for a NEW valid sample */
    } else if(i==1u) {         /* STOP */
        run_state=2u;
    } else if(i==2u) {         /* RESET */
        run_state=0u;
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
static const char *state_text(void) {
    if(run_state==1u) return "MEASURING";
    if(run_state==2u) return "STOPPED";
    return "READY";
}
/* UI: draw static elements once; update only dirty fields afterwards.
 * ST7789 is not double-buffered, so never clear the whole display in loop.
 */
static void draw_static_ui(void) {
    lcd_clear(COLOR_BLACK);             /* ONLY once after lcd_init() */
    lcd_text(10,8,"CUFF PRESSURE",COLOR_CYAN,2);
    lcd_text(10,31,"TEST ONLY / UNCALIBRATED",COLOR_YELLOW,1);
    lcd_text(8,56,"STATE:",COLOR_WHITE,2);
    lcd_text(9,88,"PRESSURE (mmHg)",COLOR_WHITE,1);
    lcd_text(8,171,"OK:",COLOR_WHITE,2);
    lcd_text(8,193,"CRC:",COLOR_WHITE,2);
    lcd_text(8,215,"I2C:",COLOR_WHITE,2);
    lcd_text(6,233,"START  STOP  RESET",COLOR_WHITE,1);
}

static void refresh_lcd(void) {
    static uint8_t first = 1u;
    static uint8_t prev_state = 255u;
    static uint8_t prev_valid = 255u;
    static uint8_t prev_pressure_state = 255u;
    static int32_t prev_pressure = INT32_MIN;
    static uint32_t prev_ok = UINT32_MAX;
    static uint32_t prev_crc = UINT32_MAX;
    static uint32_t prev_i2c = UINT32_MAX;
    char str[24];

    /* State and HOLD label only change when pressing buttons. */
    if (first || run_state != prev_state) {
        lcd_rect(105,56,130,20,COLOR_BLACK);
        lcd_text(105,56,state_text(),
                 run_state==2u ? COLOR_YELLOW : COLOR_GREEN,2);

        lcd_rect(11,151,225,13,COLOR_BLACK);
        if (run_state==2u)
            lcd_text(11,151,"HOLD / NOT LIVE",COLOR_YELLOW,1);
        prev_state=run_state;
    }

    /* Erase only the number field when the number/status really changes. */
    int32_t show_value = (run_state==0u) ? 0 : latest_base10;
    uint8_t show_valid = (run_state==0u) ? 1u : has_valid;
    if (first || show_valid != prev_valid ||
        (show_valid && show_value != prev_pressure) ||
        run_state != prev_pressure_state) {
        lcd_rect(9,106,227,40,COLOR_BLACK);
        if (show_valid) {
            dec1_signed(show_value,str);
            lcd_text(11,110,str,
                     run_state==2u ? COLOR_YELLOW : COLOR_GREEN,4);
        } else {
            lcd_text(11,110,"NO DATA",COLOR_RED,2);
        }
        prev_valid=show_valid;
        prev_pressure=show_value;
        prev_pressure_state=run_state;
    }

    /* Diagnostic counters are only repainted while not measuring;
       this avoids continuous redraws outside the pressure number area. */
    if (run_state != 1u) {
        if (first || ok_count != prev_ok) {
            u32str(ok_count,str);
            lcd_rect(105,171,130,19,COLOR_BLACK);
            lcd_text(105,171,str,COLOR_GREEN,2);
            prev_ok=ok_count;
        }
        if (first || crc_count != prev_crc) {
            u32str(crc_count,str);
            lcd_rect(105,193,130,19,COLOR_BLACK);
            lcd_text(105,193,str,COLOR_YELLOW,2);
            prev_crc=crc_count;
        }
        if (first || i2c_count != prev_i2c) {
            u32str(i2c_count,str);
            lcd_rect(105,215,130,16,COLOR_BLACK);
            lcd_text(105,215,str,COLOR_RED,2);
            prev_i2c=i2c_count;
        }
    }
    first=0u;
}
static void read_pressure(void) {
    uint8_t b[3]={0,0,0};
    int rc=agr_read3(b);
    if(rc!=0) {
        i2c_count++;last_err=rc;
        if(run_state==1u) has_valid=0u;
        return;
    }
    if((uint8_t)(b[0]^b[1])!=b[2]) {
        crc_count++;last_err=-50;
        if(run_state==1u) has_valid=0u;
        return;
    }
    int16_t raw=(int16_t)(((uint16_t)b[0]<<8)|b[1]);
    if(raw<0 || raw>400) {
        range_count++;last_err=-51;
        if(run_state==1u) has_valid=0u;
        return;
    }
    ok_count++;last_err=0;
    /* Pressure in tenths of mmHg. Keep the previous 30 mmHg test shift disabled.
     * This is NOT a calibrated blood pressure reading. */
    uint32_t mmhg10=((uint32_t)raw*750062u+50000u)/100000u;
    if(run_state==1u) {
        latest_base10=(int32_t)mmhg10-BASELINE_SUBTRACT_TENTHS;
        has_valid=1u;
        uart1_send_pressure10(latest_base10); /* Forward LCD value to ESP32-S3 */
    }
}
int main(void) {
    uart1_init();
    buttons_init();
    lcd_init();
    agr_init();
    draw_static_ui();
    refresh_lcd();
    for(;;) {
        /* Continue validating sensor data even when not measuring. */
        read_pressure();
        for(unsigned j=0;j<10u;j++) {
            buttons_poll();
            delay_ms(20);
        }
        refresh_lcd();
    }
}
