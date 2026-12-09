#ifndef USER_SETUP_H
#define USER_SETUP_H

#define USER_SETUP_LOADED

// ---------------------------------------------------------------
// SELEÇÃO DO DRIVER DO DISPLAY (ESP32-2432S028R - CYD 2.8")
// ---------------------------------------------------------------
#define ILI9341_DRIVER      // Troque para ST7789_DRIVER apenas se sua revisão usar ST7789

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ---------------------------------------------------------------
// MAPEAMENTO DE PINOS SPI NO ESP32 CYD 2.8"
// ---------------------------------------------------------------
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1
#define TFT_BL   21

#define TFT_BACKLIGHT_ON HIGH
#define TOUCH_CS 33

// ---------------------------------------------------------------
// FONTES E FREQUÊNCIA DE COMUNICAÇÃO
// ---------------------------------------------------------------
#define LOAD_GLCD   1
#define LOAD_FONT2  1
#define LOAD_FONT4  1
#define LOAD_FONT6  1
#define LOAD_FONT7  1
#define LOAD_FONT8  1
#define LOAD_GFXFF  1
#define SMOOTH_FONT 1

#define SPI_FREQUENCY        40000000
#define SPI_READ_FREQUENCY   20000000
#define SPI_TOUCH_FREQUENCY   2500000

#endif // USER_SETUP_H
