#include "hw.h"
// Internal HSI 8 MHz, default after reset; no PLL/HSE dependency.
void gpio_mode(uint32_t port, uint8_t pin, uint8_t mode){
 volatile uint32_t *reg=(volatile uint32_t *)(port+(pin<8?0u:4u));
 uint32_t sh=(pin&7u)*4u;
 *reg=(*reg&~(15u<<sh))|((uint32_t)(mode&15u)<<sh);
}
void delay_ms(uint32_t ms){
 // SysTick core-clock, one-shot polling; 8000 cycles = 1 ms @ HSI 8 MHz.
 volatile uint32_t *load=(volatile uint32_t*)0xE000E014u;
 volatile uint32_t *val=(volatile uint32_t*)0xE000E018u;
 volatile uint32_t *ctrl=(volatile uint32_t*)0xE000E010u;
 *ctrl=0u;
 *load=7999u; *val=0u; *ctrl=5u;
 while(ms--){while(!(*ctrl&(1u<<16))){} }
 *ctrl=0u;
}
