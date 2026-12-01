#ifndef BOARD_PINS_H
#define BOARD_PINS_H

#include "stm32f4xx_hal.h"

/* ===== W25Q128 Flash ===== */
#define FLASH_CS_GPIO_Port GPIOA
#define FLASH_CS_Pin       GPIO_PIN_4

/* ===== TFT ===== */
#define TFT_CS_GPIO_Port   GPIOE
#define TFT_CS_Pin         GPIO_PIN_7

#define TFT_RST_GPIO_Port  GPIOB
#define TFT_RST_Pin        GPIO_PIN_0

#define TFT_DC_GPIO_Port   GPIOB
#define TFT_DC_Pin         GPIO_PIN_1

/* ===== Keypad：依 keypadMap 的列、行順序 ===== */
#define KEY_ROW1_GPIO_Port GPIOD
#define KEY_ROW1_Pin       GPIO_PIN_13

#define KEY_ROW2_GPIO_Port GPIOD
#define KEY_ROW2_Pin       GPIO_PIN_15

#define KEY_ROW3_GPIO_Port GPIOC
#define KEY_ROW3_Pin       GPIO_PIN_7

#define KEY_ROW4_GPIO_Port GPIOC
#define KEY_ROW4_Pin       GPIO_PIN_9

#define KEY_COL1_GPIO_Port GPIOB
#define KEY_COL1_Pin       GPIO_PIN_15

#define KEY_COL2_GPIO_Port GPIOD
#define KEY_COL2_Pin       GPIO_PIN_9

#define KEY_COL3_GPIO_Port GPIOD
#define KEY_COL3_Pin       GPIO_PIN_11

/* PA9：目前鍵盤程式未使用 */

/* ==================== MPU6050 ==================== */

#define MPU6050_I2C             hi2c1

#define MPU6050_SCL_GPIO_Port   GPIOB
#define MPU6050_SCL_Pin         GPIO_PIN_6

#define MPU6050_SDA_GPIO_Port   GPIOB
#define MPU6050_SDA_Pin         GPIO_PIN_7

#endif /* BOARD_PINS_H */