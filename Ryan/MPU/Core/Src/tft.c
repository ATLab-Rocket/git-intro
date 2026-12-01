#include "tft.h"
#include "board_pins.h"
#include "tft_font.h"
#include <stdarg.h>
#include <stdio.h>

#define TRY(call) do { HAL_StatusTypeDef s_ = (call); if (s_ != HAL_OK) return s_; } while (0)
#define LINE_HEIGHT 10U
#define CELL_WIDTH 6U
#define TIMEOUT_MS 1000U

static SPI_HandleTypeDef *bus;
static uint16_t fg = TFT_WHITE, bg = TFT_BLACK;
static uint8_t row, column, ready;

static HAL_StatusTypeDef transfer(uint8_t is_data, const uint8_t *bytes, uint16_t count)
{
    HAL_StatusTypeDef status;
    HAL_GPIO_WritePin(TFT_DC_GPIO_Port, TFT_DC_Pin,
                      is_data ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_Transmit(bus, (uint8_t *)bytes, count, TIMEOUT_MS);
    HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_SET);
    return status;
}

static HAL_StatusTypeDef command(uint8_t value)
{
    return transfer(0, &value, 1);
}

static HAL_StatusTypeDef window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t x[] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
    uint8_t y[] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
    TRY(command(0x2A));
    TRY(transfer(1, x, sizeof x));
    TRY(command(0x2B));
    TRY(transfer(1, y, sizeof y));
    return command(0x2C);
}

static HAL_StatusTypeDef fill(uint16_t y, uint16_t height)
{
    uint8_t pixels[TFT_WIDTH * 2U];
    for (unsigned i = 0; i < TFT_WIDTH; ++i) {
        pixels[2U*i] = (uint8_t)(bg >> 8);
        pixels[2U*i+1U] = (uint8_t)bg;
    }
    TRY(window(0, y, TFT_WIDTH-1U, y+height-1U));
    /* One scanline per transfer, rather than one HAL call per pixel. */
    for (unsigned i = 0; i < height; ++i) TRY(transfer(1, pixels, sizeof pixels));
    return HAL_OK;
}

static HAL_StatusTypeDef draw(uint8_t line, uint8_t col, unsigned char ch)
{
    uint8_t pixels[CELL_WIDTH * 8U * 2U];
    unsigned index = 0;
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *glyph = tft_font[ch-32];
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < CELL_WIDTH; ++x) {
            uint16_t color = (x < 5 && (glyph[x] & (1U << y))) ? fg : bg;
            pixels[index++] = (uint8_t)(color >> 8);
            pixels[index++] = (uint8_t)color;
        }
    }
    TRY(window(col*CELL_WIDTH, line*LINE_HEIGHT,
               col*CELL_WIDTH+5U, line*LINE_HEIGHT+7U));
    return transfer(1, pixels, sizeof pixels);
}

HAL_StatusTypeDef TFT_Init(SPI_HandleTypeDef *spi)
{
    ready = 0;
    if (spi == NULL) return HAL_ERROR;
    bus = spi;
    row = column = 0;
    fg = TFT_WHITE;
    bg = TFT_BLACK;
    HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(TFT_RST_GPIO_Port, TFT_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(TFT_RST_GPIO_Port, TFT_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(20);
    /* Preserve the supplied, working panel initialization and orientation. */
    TRY(command(0x01)); HAL_Delay(150);
    TRY(command(0x11)); HAL_Delay(120);
    TRY(command(0x3A));
    const uint8_t color_mode = 0x05, orientation = 0xC0;
    TRY(transfer(1, &color_mode, 1));
    TRY(command(0x36));
    TRY(transfer(1, &orientation, 1));
    TRY(command(0x13)); HAL_Delay(10);
    TRY(command(0x29)); HAL_Delay(100);
    TRY(fill(0, TFT_HEIGHT));
    ready = 1;
    return HAL_OK;
}

void TFT_SetColors(uint16_t foreground, uint16_t background)
{
    fg = foreground;
    bg = background;
}

HAL_StatusTypeDef TFT_Clear(void)
{
    if (!ready) return HAL_ERROR;
    TRY(fill(0, TFT_HEIGHT));
    row = column = 0;
    return HAL_OK;
}

HAL_StatusTypeDef TFT_SetLine(uint8_t line)
{
    if (!ready || line >= TFT_LINES) return HAL_ERROR;
    TRY(fill(line*LINE_HEIGHT, LINE_HEIGHT));
    row = line;
    column = 0;
    return HAL_OK;
}

HAL_StatusTypeDef TFT_Print(const char *text)
{
    if (!ready || text == NULL) return HAL_ERROR;
    while (*text) {
        unsigned char ch = (unsigned char)*text++;
        if (ch == '\n') { if (row < TFT_LINES) ++row; column = 0; continue; }
        if (ch == '\r') { column = 0; continue; }
        if (column == TFT_COLUMNS) { ++row; column = 0; }
        if (row >= TFT_LINES) TRY(TFT_Clear());
        TRY(draw(row, column, ch));
        ++column;
    }
    return HAL_OK;
}

HAL_StatusTypeDef TFT_PrintLine(const char *text)
{
    TRY(TFT_Print(text));
    return TFT_Print("\n");
}

static HAL_StatusTypeDef formatted(uint8_t fixed, uint8_t line, const char *format, va_list args)
{
    char buffer[256];
    if (!ready || format == NULL) return HAL_ERROR;
    int length = vsnprintf(buffer, sizeof buffer, format, args);
    if (length < 0 || (unsigned)length >= sizeof buffer) return HAL_ERROR;
    return fixed ? TFT_PrintLineAt(line, buffer) : TFT_Print(buffer);
}

HAL_StatusTypeDef TFT_Printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    HAL_StatusTypeDef status = formatted(0, 0, format, args);
    va_end(args);
    return status;
}

HAL_StatusTypeDef TFT_PrintLineAt(uint8_t line, const char *text)
{
    unsigned length = 0;
    if (!ready || line >= TFT_LINES || text == NULL) return HAL_ERROR;
    while (text[length]) {
        unsigned char ch = (unsigned char)text[length];
        if (length >= TFT_COLUMNS || ch < 32 || ch > 126) return HAL_ERROR;
        ++length;
    }
    TRY(fill(line*LINE_HEIGHT, LINE_HEIGHT));
    for (unsigned i = 0; i < length; ++i) TRY(draw(line, (uint8_t)i, (unsigned char)text[i]));
    return HAL_OK;
}

HAL_StatusTypeDef TFT_PrintfAt(uint8_t line, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    HAL_StatusTypeDef status = formatted(1, line, format, args);
    va_end(args);
    return status;
}
