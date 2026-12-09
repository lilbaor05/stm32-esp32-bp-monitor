#ifndef ST7789_H
#define ST7789_H
#include <stdint.h>
#define COLOR_BLACK 0x0000u
#define COLOR_WHITE 0xFFFFu
#define COLOR_RED 0xF800u
#define COLOR_GREEN 0x07E0u
#define COLOR_CYAN 0x07FFu
#define COLOR_YELLOW 0xFFE0u
void lcd_init(void);
void lcd_clear(uint16_t color);
void lcd_text(uint16_t x,uint16_t y,const char *s,uint16_t color,uint8_t scale);
void lcd_rect(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint16_t color);
#endif
