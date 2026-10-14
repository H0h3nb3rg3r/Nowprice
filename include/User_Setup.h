#ifndef USER_SETUP_H
#define USER_SETUP_H

// ---------------------------------------------------------------
// SELEÇÃO DO DRIVER DO DISPLAY
// Ajuste o driver de acordo com o modelo do seu display (ex: ST7789, ILI9341, ST7735)
// ---------------------------------------------------------------
#define ST7789_DRIVER      // Altere para ILI9341_DRIVER se o seu visor for ILI9341

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ---------------------------------------------------------------
// MAPEAMENTO DE PINOS SPI NO ESP32
// ---------------------------------------------------------------
#define TFT_MISO 19
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4
#define TFT_BL   15       // Pino de controle de iluminação do fundo (Backlight)

#define TFT_BACKLIGHT_ON HIGH

// ---------------------------------------------------------------
// FONRES E FREQUÊNCIA DE COMUNICAÇÃO
// ---------------------------------------------------------------
#define LOAD_GLCD    // Fonte 1
#define LOAD_FONT2   // Fonte 2
#define LOAD_FONT4   // Fonte 4
#define SMOOTH_FONT

#define SPI_FREQUENCY  27000000
#define SPI_READ_FREQUENCY  20000000

#endif // USER_SETUP_H