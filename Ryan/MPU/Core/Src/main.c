/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "usb_device.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "board_pins.h"
#include "tft.h"
#include "usbd_cdc_if.h"
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/*
 * has_ 欄位表示資料是否有效：
 * 0：尚未取得資料，顯示 N/A，
 * 1：已取得資料，顯示實際數值
 */
typedef struct
{
    uint8_t id[3];
    uint8_t status;
    uint32_t address;
    uint8_t data[4];

    uint8_t has_id;
    uint8_t has_status;
    uint8_t has_address;
    uint8_t has_data;

} FlashInfo;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define KEY_ROW_COUNT    4U
#define KEY_COL_COUNT    3U
#define KEY_DEBOUNCE_MS  30U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
#define SEL_FLASH()   HAL_GPIO_WritePin(FLASH_CS_GPIO_Port, FLASH_CS_Pin, GPIO_PIN_RESET)
#define UNSEL_FLASH()   HAL_GPIO_WritePin(FLASH_CS_GPIO_Port, FLASH_CS_Pin, GPIO_PIN_SET)
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

SPI_HandleTypeDef hspi1;

/* USER CODE BEGIN PV */
// usb
extern uint8_t usbRxData[64];
extern uint32_t usbRxLen;
extern volatile uint8_t usbState;

static uint8_t usbTxData[64];

#define FLASH_TEST_ADDR 0x124000U

// P1 (PA9) is unused; the measured row-column contacts suffice.
// 0-based keypad pins: P5/P4/P3/P2 = rows; P8/P7/P6 = columns.
static GPIO_TypeDef *const keypadRowPorts[KEY_ROW_COUNT] = {
    KEY_ROW1_GPIO_Port,
    KEY_ROW2_GPIO_Port,
    KEY_ROW3_GPIO_Port,
    KEY_ROW4_GPIO_Port
};

static const uint16_t keypadRowPins[KEY_ROW_COUNT] = {
    KEY_ROW1_Pin,
    KEY_ROW2_Pin,
    KEY_ROW3_Pin,
    KEY_ROW4_Pin
};

static GPIO_TypeDef *const keypadColPorts[KEY_COL_COUNT] = {
    KEY_COL1_GPIO_Port,
    KEY_COL2_GPIO_Port,
    KEY_COL3_GPIO_Port
};

static const uint16_t keypadColPins[KEY_COL_COUNT] = {
    KEY_COL1_Pin,
    KEY_COL2_Pin,
    KEY_COL3_Pin
};

static const char keypadMap[KEY_ROW_COUNT][KEY_COL_COUNT] = {
    {'1', '2', '3'},
    {'4', '5', '6'},
    {'7', '8', '9'},
    {'R', '0', '#'} // R = REDIAL; preserve the existing keypad mapping.
};

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
static void App_ShowFlashInfo(const FlashInfo *info);
static void App_ShowKeypad(char key);
static void Keypad_Init(void);
static char Keypad_Read(void);
static char Keypad_ReadDebounced(void);
static HAL_StatusTypeDef readFlashStatus(FlashInfo *flash);
static HAL_StatusTypeDef readMemory(FlashInfo *flash, uint32_t address);
static HAL_StatusTypeDef waitFlashReady(FlashInfo *flash, uint32_t timeout);
static HAL_StatusTypeDef writeMemory(FlashInfo *flash, uint32_t address, uint8_t data);
static void Flash_RunDemo(void);
static void Display_Check(HAL_StatusTypeDef status);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void Keypad_SetRowInput(uint8_t row)
{
    GPIO_InitTypeDef cfg = {0};
    cfg.Pin = keypadRowPins[row];
    cfg.Mode = GPIO_MODE_INPUT;
    cfg.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(keypadRowPorts[row], &cfg);
}

static void Keypad_Init(void)
{
    for (uint8_t r = 0; r < KEY_ROW_COUNT; r++)
        Keypad_SetRowInput(r);

    GPIO_InitTypeDef cfg = {0};
    cfg.Mode = GPIO_MODE_INPUT;
    cfg.Pull = GPIO_PULLUP;
    for (uint8_t c = 0; c < KEY_COL_COUNT; c++) {
        cfg.Pin = keypadColPins[c];
        HAL_GPIO_Init(keypadColPorts[c], &cfg);
    }
}

static char Keypad_Read(void)
{
    for (uint8_t r = 0; r < KEY_ROW_COUNT; r++) {
        Keypad_Init();
        HAL_GPIO_WritePin(keypadRowPorts[r], keypadRowPins[r], GPIO_PIN_RESET);
        GPIO_InitTypeDef cfg = {0};
        cfg.Pin = keypadRowPins[r];
        cfg.Mode = GPIO_MODE_OUTPUT_OD;
        cfg.Pull = GPIO_NOPULL;
        cfg.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(keypadRowPorts[r], &cfg);
        HAL_Delay(1);

        for (uint8_t c = 0; c < KEY_COL_COUNT; c++) {
            if (HAL_GPIO_ReadPin(keypadColPorts[c], keypadColPins[c]) == GPIO_PIN_RESET) {
                Keypad_Init();
                return keypadMap[r][c];
            }
        }
    }
    Keypad_Init();
    return '\0';
}

// Debounce state update; row scanning itself uses short HAL_Delay calls.
static char Keypad_ReadDebounced(void)
{
    static char candidate = '\0';
    static char stable = '\0';
    static uint32_t changedAt = 0;
    char raw = Keypad_Read();
    uint32_t now = HAL_GetTick();

    if (raw != candidate) {
        candidate = raw;
        changedAt = now;
    }
    if ((uint32_t)(now - changedAt) >= KEY_DEBOUNCE_MS)
        stable = candidate;
    return stable;
}

/* read status register*/
static HAL_StatusTypeDef readFlashStatus(FlashInfo* flash){
	if (flash == NULL)
	    return HAL_ERROR;

	flash->has_status = 0;

	SEL_FLASH();
	uint8_t command = 0x05;
	HAL_StatusTypeDef commute_status = HAL_SPI_Transmit(&hspi1, &command, 1, 1000);
	if (commute_status == HAL_OK) {
		commute_status = HAL_SPI_Receive(&hspi1, &flash->status, 1, 1000);
	}
	UNSEL_FLASH();

	if (commute_status == HAL_OK) {
		flash->has_status = 1;
	}
	return commute_status;
}

static HAL_StatusTypeDef readMemory(FlashInfo* flash, uint32_t address){
	if (flash == NULL || address > 0xFFFFFC)
	    return HAL_ERROR;
	flash->has_data = 0;
	flash->has_address = 0;

	uint8_t command[4] = {
			0x03,
			(uint8_t)(address >> 16),
			(uint8_t)(address >> 8),
			(uint8_t)address
	};
	SEL_FLASH();
	HAL_StatusTypeDef status = HAL_SPI_Transmit(&hspi1, command, 4, 1000);
	if (status == HAL_OK) {
		status = HAL_SPI_Receive(&hspi1, flash->data, 4, 1000);
	}
	if (status == HAL_OK) {
		flash->has_data = 1;
		flash->address = address;
		flash->has_address = 1;
	}
	UNSEL_FLASH();
	return status;
}

static HAL_StatusTypeDef waitFlashReady(FlashInfo *flash, uint32_t timeout)
{
    uint32_t start = HAL_GetTick();

    while (1)
    {
        HAL_StatusTypeDef result = readFlashStatus(flash);

        if (result != HAL_OK)
            return result;

        if (!(flash->status & 0x01))
            return HAL_OK;

        if (HAL_GetTick() - start >= timeout)
            return HAL_TIMEOUT;
    }
}

static HAL_StatusTypeDef writeMemory(FlashInfo* flash, uint32_t address, uint8_t data){
	if (flash == NULL || address > 0xFFFFFC)
	    return HAL_ERROR;

	// until not busy
	HAL_StatusTypeDef readStat;
	readStat = waitFlashReady(flash, 1000);
	if (readStat != HAL_OK) return readStat;

	// write enable
	SEL_FLASH();
	uint8_t command = 0x06;
	readStat = HAL_SPI_Transmit(&hspi1, &command, 1, 1000);
	UNSEL_FLASH();
	if (readStat != HAL_OK) return readStat;

	// until enable
	uint32_t start = HAL_GetTick();
	while(1){
		readStat = readFlashStatus(flash);
		if (readStat != HAL_OK)
			return readStat;

		if (flash->status & 0x02) break;

		if (HAL_GetTick() - start >= 1000)
			return HAL_TIMEOUT;
	}

	// write
	SEL_FLASH();
	uint8_t writeCmd[5] = {
			0x02,
			(uint8_t)(address >> 16),
			(uint8_t)(address >> 8),
			(uint8_t)address,
			data
	};
	readStat = HAL_SPI_Transmit(&hspi1, writeCmd, 5, 1000);
	UNSEL_FLASH();
	if (readStat != HAL_OK) return readStat;

	// until not busy
	return waitFlashReady(flash, 1000);
}

static HAL_StatusTypeDef eraseSector(
    FlashInfo *flash, uint32_t address)
{
    HAL_StatusTypeDef status;

    status = waitFlashReady(flash, 1000);
    if (status != HAL_OK) return status;

    // Write Enable
    uint8_t enable = 0x06;

    SEL_FLASH();
    status = HAL_SPI_Transmit(&hspi1, &enable, 1, 1000);
    UNSEL_FLASH();

    if (status != HAL_OK) return status;

    status = readFlashStatus(flash);
    if (status != HAL_OK) return status;
    if (!(flash->status & 0x02)) return HAL_ERROR;

    // Sector Erase (4 KB)
    uint8_t cmd[4] = {
        0x20,
        (uint8_t)(address >> 16),
        (uint8_t)(address >> 8),
        (uint8_t)address
    };

    SEL_FLASH();
    status = HAL_SPI_Transmit(&hspi1, cmd, 4, 1000);
    UNSEL_FLASH();

    if (status != HAL_OK) return status;

    return waitFlashReady(flash, 1000);
}

static void USB_FlashTask(void)
{
    if (usbState != 1)
        return;

    FlashInfo flash = {0};
    uint32_t len = usbRxLen;

    // 1. Erase
    if (eraseSector(&flash, FLASH_TEST_ADDR) != HAL_OK)
        goto fail;

    // 2. Write
    for (uint32_t i = 0; i < len; i++)
    {
        if (writeMemory(&flash,
                        FLASH_TEST_ADDR + i,
                        usbRxData[i]) != HAL_OK)
            goto fail;
    }

    // 3. Read
    for (uint32_t i = 0; i < len; i += 4)
    {
        if (readMemory(&flash,
                       FLASH_TEST_ADDR + i) != HAL_OK)
            goto fail;

        uint32_t count = len - i;
        if (count > 4)
            count = 4;

        memcpy(&usbTxData[i], flash.data, count);
    }

    // 4. Transmit actual Flash data
    usbState = 2;

    if (CDC_Transmit_FS(usbTxData, len) != USBD_OK)
        usbState = 0;

    return;

fail:
    memcpy(usbTxData, "FLASH ERROR\r\n", 13);
    usbState = 2;

    if (CDC_Transmit_FS(usbTxData, 13) != USBD_OK)
        usbState = 0;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_I2C1_Init();
  MX_USB_DEVICE_Init();
  /* USER CODE BEGIN 2 */
  /* Deselect both devices on the shared SPI bus before TFT initialization. */
  UNSEL_FLASH();
  HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_SET);
//  Display_Check(TFT_Init(&hspi1));
//
//  /* Existing startup Flash demo, followed by keypad mode. */
//  Flash_RunDemo();
//  Keypad_Init();
//  Display_Check(TFT_Clear());
//  App_ShowKeypad('\0');
  
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  USB_FlashTask();
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 192;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(FLASH_CS_GPIO_Port, FLASH_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, TFT_RST_Pin|TFT_DC_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : FLASH_CS_Pin */
  GPIO_InitStruct.Pin = FLASH_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(FLASH_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : TFT_RST_Pin TFT_DC_Pin */
  GPIO_InitStruct.Pin = TFT_RST_Pin|TFT_DC_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : TFT_CS_Pin */
  GPIO_InitStruct.Pin = TFT_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(TFT_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : keypad_Pin */
  GPIO_InitStruct.Pin = keypad_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(keypad_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : keypadD9_Pin keypadD11_Pin keypadD13_Pin keypadD15_Pin */
  GPIO_InitStruct.Pin = keypadD9_Pin|keypadD11_Pin|keypadD13_Pin|keypadD15_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : keypadC7_Pin keypadC9_Pin */
  GPIO_InitStruct.Pin = keypadC7_Pin|keypadC9_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : keypadA9_Pin */
  GPIO_InitStruct.Pin = keypadA9_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(keypadA9_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/* Application UI; all low-level TFT operations are in tft.c. */
static void Display_Check(HAL_StatusTypeDef status)
{
    if (status != HAL_OK) {
        Error_Handler();
    }
}

static void App_ShowFlashInfo(const FlashInfo *info)
{
    if (info == NULL) {
        return;
    }
    TFT_SetColors(TFT_WHITE, TFT_BLACK);
    Display_Check(TFT_Clear());
    TFT_SetColors(TFT_CYAN, TFT_BLACK);
    Display_Check(TFT_PrintLineAt(0, "SPI FLASH MONITOR"));
    TFT_SetColors(TFT_GRAY, TFT_BLACK);
    Display_Check(TFT_PrintLineAt(1, "W25Q128JV / SPI1"));

    TFT_SetColors(TFT_WHITE, TFT_BLACK);
    if (info->has_id) {
        Display_Check(TFT_PrintfAt(3, "ID:%02X %02X %02X",
                      (unsigned)info->id[0], (unsigned)info->id[1],
                      (unsigned)info->id[2]));
    } else {
        Display_Check(TFT_PrintLineAt(3, "ID:N/A"));
    }

    TFT_SetColors(TFT_GREEN, TFT_BLACK);
    if (info->has_status) {
        Display_Check(TFT_PrintfAt(5, "STATUS:%02X", (unsigned)info->status));
        Display_Check(TFT_PrintfAt(6, "BUSY:%u WEL:%u",
                      (unsigned)(info->status & 0x01U),
                      (unsigned)((info->status >> 1) & 0x01U)));
    } else {
        Display_Check(TFT_PrintLineAt(5, "STATUS:N/A"));
        Display_Check(TFT_PrintLineAt(6, "BUSY:N/A WEL:N/A"));
    }

    TFT_SetColors(TFT_YELLOW, TFT_BLACK);
    if (info->has_address) {
        Display_Check(TFT_PrintfAt(9, "ADDR:%06lX",
                      (unsigned long)(info->address & 0xFFFFFFU)));
    } else {
        Display_Check(TFT_PrintLineAt(9, "ADDR:N/A"));
    }

    TFT_SetColors(TFT_GRAY, TFT_BLACK);
    Display_Check(TFT_PrintLineAt(11, "DATA:"));
    TFT_SetColors(TFT_WHITE, TFT_BLACK);
    if (info->has_data) {
        Display_Check(TFT_PrintfAt(12, "%02X %02X %02X %02X",
                      (unsigned)info->data[0], (unsigned)info->data[1],
                      (unsigned)info->data[2], (unsigned)info->data[3]));
    } else {
        Display_Check(TFT_PrintLineAt(12, "N/A"));
    }
}

static void App_ShowKeypad(char key)
{
    TFT_SetColors(TFT_CYAN, TFT_BLACK);
    Display_Check(TFT_PrintLineAt(0, "KEYPAD TEST"));
    TFT_SetColors(TFT_GREEN, TFT_BLACK);
    if (key == '\0') {
        Display_Check(TFT_PrintLineAt(4, "KEY: NONE"));
    } else {
        Display_Check(TFT_PrintfAt(4, "KEY: %c", key));
    }
}

static void Flash_RunDemo(void)
{
    FlashInfo flash = {0};
    uint8_t command = 0x9F;

    SEL_FLASH();
    HAL_StatusTypeDef status = HAL_SPI_Transmit(&hspi1, &command, 1, 1000);
    if (status == HAL_OK) {
        status = HAL_SPI_Receive(&hspi1, flash.id, 3, 1000);
    }
    UNSEL_FLASH();
    if (status == HAL_OK) {
        flash.has_id = 1;
    }

    readFlashStatus(&flash);
    readMemory(&flash, 0x123410);
    App_ShowFlashInfo(&flash);
    HAL_Delay(5000);

    /* Preserve existing demo: write one byte, without erasing the sector. */
    writeMemory(&flash, 0x123410, 0xAB);
    readMemory(&flash, 0x123410);
    App_ShowFlashInfo(&flash);
    HAL_Delay(5000);
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
