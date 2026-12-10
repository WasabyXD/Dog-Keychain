// User_Setup_Keychain.h para Waveshare ESP32-S3-LCD-1.28 (SEM TOUCH - GC9A01)
#define USER_SETUP_INFO "Waveshare_ESP32S3_NoTouch_GC9A01"

#define GC9A01_DRIVER
#define TFT_WIDTH  240
#define TFT_HEIGHT 240

// Pinagem oficial da Waveshare ESP32-S3-LCD-1.28 (sem touch)
#define TFT_MOSI 11
#define TFT_SCLK 10
#define TFT_MISO -1
#define TFT_CS    9
#define TFT_DC    8
#define TFT_RST  12

#define TFT_BL   40
#define TFT_BACKLIGHT_ON HIGH
#define TFT_RGB_ORDER TFT_BGR

#define USE_HSPI_PORT

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  20000000