#include "hw.h"
#include "agr12.h"
/* AGR12040C00, STM32F103RCT6 hardware I2C1 PB6/PB7, HSI 8MHz.
   Based on AGR12 manufacturer's 3-byte response protocol.
   STM32F1 N=3 master receiver sequence per RM0008 (polling).
   External bidirectional level shifter required if sensor's pullups are 5V.
*/
#define TMO 250000u
#define SB      (1u<<0)
#define ADDR    (1u<<1)
#define BTF     (1u<<2)
#define TXE     (1u<<7)
#define BERR    (1u<<8)
#define ARLO    (1u<<9)
#define AF      (1u<<10)
#define OVR     (1u<<11)
#define TOUT    (1u<<14)
#define PE      (1u<<0)
#define START   (1u<<8)
#define STOP    (1u<<9)
#define ACK     (1u<<10)
#define SWRST   (1u<<15)
#define AGR_ADDRESS 0x50u
static int wait_flag(uint16_t flag) {
    for(uint32_t i=0;i<TMO;i++) {
        uint16_t s=I2C_SR1;
        if(s&BERR) return -31;
        if(s&ARLO) return -32;
        if(s&OVR) return -33;
        if(s&TOUT) return -34;
        if(s&AF) return -2;
        if(s&flag) return 0;
    }
    return -1;
}
static int wait_free(void) {
    for(uint32_t i=0;i<TMO;i++) if(!(I2C_SR2&(1u<<1))) return 0;
    return -10;
}
static void clear_addr(void) {
    volatile uint16_t d=I2C_SR1;
    d=I2C_SR2;
    (void)d;
}
static void reset_i2c(void) {
    I2C_CR1=SWRST;
    delay_ms(1);
    I2C_CR1=0;
    I2C_CR2=8u;   /* APB1 = 8 MHz: HSI, no PLL */
    I2C_CCR=400u; /* 10 kHz standard mode */
    I2C_TRISE=9u;
    I2C_CR1=PE|ACK;
}
void agr_init(void) {
    RCC_APB2ENR|=1u<<3;
    RCC_APB1ENR|=1u<<21;
    gpio_mode(GPIOB_BASE,6,0xFu);
    gpio_mode(GPIOB_BASE,7,0xFu);
    reset_i2c();
}
int agr_read3(uint8_t out[3]) {
    int rc;
    if(out==0) return -40;
    rc=wait_free(); if(rc) goto fail;
    I2C_CR1|=ACK|START;
    rc=wait_flag(SB); if(rc) goto fail;
    I2C_DR=(AGR_ADDRESS<<1);
    rc=wait_flag(ADDR); if(rc) goto fail;
    clear_addr();
    rc=wait_flag(TXE); if(rc) goto fail;
    I2C_DR=0xACu;
    rc=wait_flag(TXE); if(rc) goto fail;
    I2C_DR=0x12u;
    rc=wait_flag(BTF); if(rc) goto fail;
    I2C_CR1|=STOP;
    rc=wait_free(); if(rc) goto fail;
    delay_ms(100); /* datasheet >= 80 ms */
    I2C_CR1|=ACK|START;
    rc=wait_flag(SB); if(rc) goto fail;
    I2C_DR=(AGR_ADDRESS<<1)|1u;
    rc=wait_flag(ADDR); if(rc) goto fail;
    /* N=3: Clear ADDR with ACK enabled; wait BTF (two bytes held).
       Disable ACK, read DATA0, generate STOP, read DATA1,
       wait RXNE, read CRC. Do not delay/UI-render inside this sequence. */
    clear_addr();
    rc=wait_flag(BTF); if(rc) goto fail;
    I2C_CR1 &= (uint16_t)~ACK;
    out[0]=(uint8_t)I2C_DR;
    I2C_CR1 |= STOP;
    out[1]=(uint8_t)I2C_DR;
    rc=wait_flag(1u<<6); if(rc) goto fail;
    out[2]=(uint8_t)I2C_DR;
    rc=wait_free(); if(rc) goto fail;
    I2C_CR1|=ACK;
    return 0;
fail:
    reset_i2c();
    return rc;
}
