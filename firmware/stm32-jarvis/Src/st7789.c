#include "hw.h"
#include "st7789.h"
// Hardware SPI1: PA5 SCK, PA7 MOSI; PA4 CS, PA3 DC, PA2 RES.
#define TFT_CS 4u
#define TFT_DC 3u
#define TFT_RES 2u
static void spi_tx(uint8_t v){
 uint32_t timeout=100000u;
 while(!(SPI1_SR&(1u<<1))&&timeout--){}
 *(volatile uint8_t *)(SPI1_BASE+0x0Cu)=v;
 timeout=100000u;
 while(!(SPI1_SR&(1u<<0))&&timeout--){}
 (void)*(volatile uint8_t *)(SPI1_BASE+0x0Cu);
}
static void spi_done(void){uint32_t t=100000u;while((SPI1_SR&(1u<<7))&&t--){} }
static void lcd_cmd(uint8_t c){pin_lo(GPIOA_BASE,TFT_DC);pin_lo(GPIOA_BASE,TFT_CS);spi_tx(c);spi_done();pin_hi(GPIOA_BASE,TFT_CS);}
static void lcd_data(uint8_t d){pin_hi(GPIOA_BASE,TFT_DC);pin_lo(GPIOA_BASE,TFT_CS);spi_tx(d);spi_done();pin_hi(GPIOA_BASE,TFT_CS);}
static void lcd_window(uint16_t x0,uint16_t y0,uint16_t x1,uint16_t y1){
 lcd_cmd(0x2Au);lcd_data(x0>>8);lcd_data(x0);lcd_data(x1>>8);lcd_data(x1);
 lcd_cmd(0x2Bu);lcd_data(y0>>8);lcd_data(y0);lcd_data(y1>>8);lcd_data(y1);
 lcd_cmd(0x2Cu);
}
void lcd_init(void){
 RCC_APB2ENR|=(1u<<2)|(1u<<12); // GPIOA and SPI1
 gpio_mode(GPIOA_BASE,2,3u);gpio_mode(GPIOA_BASE,3,3u);gpio_mode(GPIOA_BASE,4,3u);
 gpio_mode(GPIOA_BASE,5,0xBu);gpio_mode(GPIOA_BASE,7,0xBu);
 pin_hi(GPIOA_BASE,TFT_CS);pin_hi(GPIOA_BASE,TFT_RES);
 // Master, software NSS, baud 8MHz/4=2MHz, 8-bit, mode 0.
 SPI1_CR1=(1u<<2)|(1u<<8)|(1u<<9)|(1u<<3);
 SPI1_CR1|=(1u<<6);
 pin_lo(GPIOA_BASE,TFT_RES);delay_ms(30);pin_hi(GPIOA_BASE,TFT_RES);delay_ms(150);
 lcd_cmd(0x01);delay_ms(150); // SWRESET
 lcd_cmd(0x11);delay_ms(120); // SLPOUT
 lcd_cmd(0x3A);lcd_data(0x55); // 16 bit RGB565
 lcd_cmd(0x36);lcd_data(0x00); // orientation 0; adjust if flipped
 lcd_cmd(0x21); // INVON common ST7789 variant
 lcd_cmd(0x13); // NORON
 lcd_cmd(0x29);delay_ms(30); // DISPON
}
void lcd_rect(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint16_t color){
 if(x>=240||y>=240||!w||!h)return;
 if((uint32_t)x+w>240)w=240-x;
 if((uint32_t)y+h>240)h=240-y;
 lcd_window(x,y,x+w-1,y+h-1);
 pin_hi(GPIOA_BASE,TFT_DC);pin_lo(GPIOA_BASE,TFT_CS);
 for(uint32_t i=0;i<(uint32_t)w*h;i++){spi_tx(color>>8);spi_tx(color&255);}
 spi_done();pin_hi(GPIOA_BASE,TFT_CS);
}
void lcd_clear(uint16_t color){lcd_rect(0,0,240,240,color);}
// Compact glyphs for required diagnostics; uppercase ASCII, digits and punctuation.
static const uint8_t glyphs[][5]={
 {0x7E,0x11,0x11,0x11,0x7E}, // A
 {0x7F,0x49,0x49,0x49,0x36}, // B
 {0x3E,0x41,0x41,0x41,0x22}, // C
 {0x7F,0x41,0x41,0x22,0x1C}, // D
 {0x7F,0x49,0x49,0x49,0x41}, // E
 {0x7F,0x09,0x09,0x09,0x01}, // F
 {0x3E,0x41,0x49,0x49,0x7A}, // G
 {0x7F,0x08,0x08,0x08,0x7F}, // H
 {0x41,0x41,0x7F,0x41,0x41}, // I
 {0x20,0x40,0x41,0x3F,0x01}, // J
 {0x7F,0x08,0x14,0x22,0x41}, // K
 {0x7F,0x40,0x40,0x40,0x40}, // L
 {0x7F,0x02,0x0C,0x02,0x7F}, // M
 {0x7F,0x04,0x08,0x10,0x7F}, // N
 {0x3E,0x41,0x41,0x41,0x3E}, // O
 {0x7F,0x09,0x09,0x09,0x06}, // P
 {0x3E,0x41,0x51,0x21,0x5E}, // Q
 {0x7F,0x09,0x19,0x29,0x46}, // R
 {0x46,0x49,0x49,0x49,0x31}, // S
 {0x01,0x01,0x7F,0x01,0x01}, // T
 {0x3F,0x40,0x40,0x40,0x3F}, // U
 {0x1F,0x20,0x40,0x20,0x1F}, // V
 {0x7F,0x20,0x18,0x20,0x7F}, // W
 {0x63,0x14,0x08,0x14,0x63}, // X
 {0x03,0x04,0x78,0x04,0x03}, // Y
 {0x61,0x51,0x49,0x45,0x43}, // Z
};
static const uint8_t digits[][5]={
 {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
 {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
 {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},
 {0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
 {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E}
};
static void char_glyph(char c,uint8_t dst[5]){
 const uint8_t *src=0;
 if(c>='a'&&c<='z')c-=32;
 if(c>='A'&&c<='Z')src=glyphs[c-'A'];
 if(c>='0'&&c<='9')src=digits[c-'0'];
 if(src){for(int i=0;i<5;i++)dst[i]=src[i];return;}
 for(int i=0;i<5;i++)dst[i]=0;
 if(c=='.')dst[2]=0x40;
 if(c==':')dst[2]=0x14;
 if(c=='-')dst[2]=0x08;
 if(c=='/')dst[1]=0x60,dst[2]=0x18,dst[3]=0x06;
}
void lcd_text(uint16_t x,uint16_t y,const char *s,uint16_t color,uint8_t scale){
 if(scale<1||scale>5)return;
 while(*s&&x<235){uint8_t g[5];char_glyph(*s++,g);
  for(uint8_t cx=0;cx<5;cx++)for(uint8_t cy=0;cy<7;cy++)
   if(g[cx]&(1u<<cy))lcd_rect(x+cx*scale,y+cy*scale,scale,scale,color);
  x+=(uint16_t)6*scale;
 }
}
