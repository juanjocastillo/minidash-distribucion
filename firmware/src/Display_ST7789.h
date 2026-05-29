#pragma once
#include <Arduino.h>

#define LCD_WIDTH   172
#define LCD_HEIGHT  320

#define VERTICAL   0
#define HORIZONTAL 1

#define EXAMPLE_PIN_NUM_MISO           3
#define EXAMPLE_PIN_NUM_MOSI           2
#define EXAMPLE_PIN_NUM_SCLK           1
#define EXAMPLE_PIN_NUM_LCD_CS         14
#define EXAMPLE_PIN_NUM_LCD_DC         15
#define EXAMPLE_PIN_NUM_LCD_RST        22
#define EXAMPLE_PIN_NUM_BK_LIGHT       23

void LCD_Init(void);
void LCD_SetRotate180(uint8_t enable);
void LCD_ClearBlack(void);
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend,uint16_t* color);

void Backlight_Init(void);
void Set_Backlight(uint8_t Light);

uint16_t LCD_GetRotation(void);
