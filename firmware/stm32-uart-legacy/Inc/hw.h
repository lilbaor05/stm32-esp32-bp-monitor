#ifndef HW_H
#define HW_H
#include <stdint.h>
#define REG32(a) (*(volatile uint32_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define RCC_APB2ENR REG32(0x40021018u)
#define RCC_APB1ENR REG32(0x4002101Cu)
#define GPIOA_BASE 0x40010800u
#define GPIOB_BASE 0x40010C00u
#define GPIO_CRL(p) REG32((p)+0x00u)
#define GPIO_CRH(p) REG32((p)+0x04u)
#define GPIO_IDR(p) REG32((p)+0x08u)
#define GPIO_ODR(p) REG32((p)+0x0Cu)
#define GPIO_BSRR(p) REG32((p)+0x10u)
#define GPIO_BRR(p) REG32((p)+0x14u)
#define SPI1_BASE 0x40013000u
#define SPI1_CR1 REG16(SPI1_BASE+0x00u)
#define SPI1_SR REG16(SPI1_BASE+0x08u)
#define SPI1_DR REG16(SPI1_BASE+0x0Cu)
#define I2C1_BASE 0x40005400u
#define I2C_CR1 REG16(I2C1_BASE+0x00u)
#define I2C_CR2 REG16(I2C1_BASE+0x04u)
#define I2C_DR REG16(I2C1_BASE+0x10u)
#define I2C_SR1 REG16(I2C1_BASE+0x14u)
#define I2C_SR2 REG16(I2C1_BASE+0x18u)
#define I2C_CCR REG16(I2C1_BASE+0x1Cu)
#define I2C_TRISE REG16(I2C1_BASE+0x20u)
#define USART1_BASE 0x40013800u
#define USART1_SR REG32(USART1_BASE+0x00u)
#define USART1_DR REG32(USART1_BASE+0x04u)
#define USART1_BRR REG32(USART1_BASE+0x08u)
#define USART1_CR1 REG32(USART1_BASE+0x0Cu)
void delay_ms(uint32_t ms);
void gpio_mode(uint32_t port, uint8_t pin, uint8_t mode);
static inline void pin_hi(uint32_t p,uint8_t n){GPIO_BSRR(p)=1u<<n;}
static inline void pin_lo(uint32_t p,uint8_t n){GPIO_BRR(p)=1u<<n;}
#endif
