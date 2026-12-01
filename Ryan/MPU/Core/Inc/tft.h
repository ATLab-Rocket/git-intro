#ifndef TFT_H
#define TFT_H

#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TFT_WIDTH 128U
#define TFT_HEIGHT 160U
#define TFT_COLUMNS 21U
#define TFT_LINES 16U
#define TFT_BLACK  0x0000U
#define TFT_WHITE  0xFFFFU
#define TFT_RED    0xF800U
#define TFT_GREEN  0x07E0U
#define TFT_BLUE   0x001FU
#define TFT_CYAN   0x07FFU
#define TFT_YELLOW 0xFFE0U
#define TFT_GRAY   0x8410U

/* Single display. Call after GPIO/SPI init; GPIO configuration is caller-owned.
 * Blocking, main-loop use only; do not call concurrently or inside an ISR.
 * All drawing functions propagate HAL errors; a failed draw may be partial.
 * Init sets white text on black and clears the screen.
 */
HAL_StatusTypeDef TFT_Init(SPI_HandleTypeDef *spi);
HAL_StatusTypeDef TFT_Clear(void);
void TFT_SetColors(uint16_t foreground, uint16_t background);
/* Clears this line and moves the stream cursor to its beginning. 0..15. */
HAL_StatusTypeDef TFT_SetLine(uint8_t line);
/* Print: ASCII 32..126, LF = next line, CR = column 0; others become '?'.
 * Wrap after column 20; clear only when output actually needs a 17th line.
 */
HAL_StatusTypeDef TFT_Print(const char *text);
HAL_StatusTypeDef TFT_PrintLine(const char *text);
/* Formatted text must fit in 255 bytes; oversize returns HAL_ERROR, no draw. */
HAL_StatusTypeDef TFT_Printf(const char *format, ...);
/* Fixed line: clears the full row, leaves stream cursor unchanged.
 * Maximum 21 printable ASCII bytes; invalid input returns HAL_ERROR, no draw.
 */
HAL_StatusTypeDef TFT_PrintLineAt(uint8_t line, const char *text);
HAL_StatusTypeDef TFT_PrintfAt(uint8_t line, const char *format, ...);

#ifdef __cplusplus
}
#endif
#endif
