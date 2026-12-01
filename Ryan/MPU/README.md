# STM32 USB CDC 與 SPI Flash 整合實驗

## 專案簡介

本專案使用 STM32F407VET6，實作原生 USB CDC 通訊與外部 SPI Flash 記憶體的整合。

STM32 作為 USB CDC 裝置（Virtual COM Port），讓電腦不需要透過額外的 USB-to-UART 模組，即可直接與微控制器交換資料。

將電腦傳送的資料寫入 SPI Flash，再從 Flash 讀取資料並回傳至電腦，以驗證資料傳輸與儲存功能。

## 硬體設備

| 元件 | 型號 |
|---|---|
| 微控制器 | STM32F407VET6 |
| SPI Flash | Winbond W25Q128JV（16 MiB） |
| 燒錄器 | ST-LINK V2 |
| 外部晶振 | 8 MHz |

### 腳位配置

| 介面 | 訊號 | STM32 腳位 |
|---|---|---|
| SPI1 | CS | PA4 |
| SPI1 | SCK | PA5 |
| SPI1 | MISO | PA6 |
| SPI1 | MOSI | PA7 |
| USB_OTG_FS | DM | PA11 |
| USB_OTG_FS | DP | PA12 |

## 開發環境

- STM32CubeIDE
- STM32CubeMX
- STM32 HAL Library
- STM32 USB Device CDC Middleware
- VS Code Serial Monitor（Microsoft）

## 已實作功能

- 原生 USB CDC 通訊
- Virtual COM Port 虛擬序列埠
- USB 資料接收與傳送
- SPI Flash 狀態暫存器讀取
- Flash Write Enable 與 BUSY 狀態檢查
- 4 KB Sector Erase
- Flash 資料寫入與讀取
- 基於中斷與 Callback 的 USB 通訊
- 有限狀態機（FSM）管理通訊流程

## 系統架構

```text
PC / Serial Monitor
        |
        | USB CDC
        v
CDC_Receive_FS()
        |
        | RX Buffer + State
        v
USB_FlashTask()
        |
        +--> Sector Erase
        +--> Write Data
        +--> Read Data
        |
        v
CDC_Transmit_FS()
        |
        | USB CDC
        v
PC / Serial Monitor
```

USB Callback 負責接收資料及管理傳輸狀態，Flash 的擦除、寫入與讀取則由主迴圈（Main Loop）執行，避免耗時的 Flash 操作阻塞 USB 中斷處理程序。

### Module 分工

| 檔案 | 職責 |
|---|---|
| `usbd_cdc_if.c` | USB 資料接收、傳送與狀態管理 |
| `main.c` | Flash 操作與應用程式流程 |
| `board_pins.h` | 硬體腳位定義 |
| `tft.c / tft.h` | TFT 顯示器驅動（本次暫停使用） |

### 通訊狀態機（FSM）

```text
IDLE (0)
   |
   | 收到 USB 資料
   v
RECEIVED (1)
   |
   | Flash 擦除、寫入、讀取
   v
TRANSMITTING (2)
   |
   | USB 傳輸完成
   v
IDLE (0)
```

使用獨立的 RX Buffer 與 TX Buffer，避免資料在處理或非同步傳輸期間被覆寫。

透過 `volatile` 修飾共用狀態變數，避免編譯器最佳化時省略必要的讀寫操作；並使用 `extern` 讓不同程式檔案存取共用變數。

## USB 設定

| 參數 | 設定值 |
|---|---|
| Peripheral | USB_OTG_FS |
| Mode | Device Only |
| Device Class | CDC |
| USB Clock | 48 MHz |
| USB Signaling Rate | 12 Mbit/s |
| VBUS Sensing | Disabled |
| SOF | Disabled |
| SYSCLK | 16 MHz（HSI） |
| PLL Source | HSE |
| PLLM | 8 |
| PLLN | 192 |
| PLLP | 2 |
| PLLQ | 4 |

USB 所需的 48 MHz Clock 由外部 8 MHz 晶振經過 PLL 產生。

```text
HSE = 8 MHz

PLL VCO = (8 / 8) × 192 = 192 MHz

USB Clock = 192 / 4 = 48 MHz
```

## SPI Flash 設定

| 參數 | 設定值 |
|---|---|
| Peripheral | SPI1 |
| Mode | Master |
| SPI Mode | Mode 0 |
| Data Size | 8-bit |
| First Bit | MSB First |
| Prescaler | 64 |
| SPI Clock | 250 kHz |
| JEDEC ID | EF 40 18 |

### Flash 指令

| Opcode | 功能 |
|---|---|
| `0x9F` | 讀取 JEDEC ID |
| `0x05` | 讀取 Status Register |
| `0x06` | Write Enable |
| `0x04` | Write Disable |
| `0x03` | 讀取資料 |
| `0x02` | Page Program |
| `0x20` | Sector Erase |

### Status Register

| Bit | 名稱 | 功能 |
|---|---|---|
| 0 | BUSY | 判斷 Flash 是否正在執行操作 |
| 1 | WEL | 判斷是否已啟用寫入 |

### Flash 函式

| 函式 | 功能 |
|---|---|
| `readFlashStatus()` | 讀取 Flash 狀態暫存器 |
| `waitFlashReady()` | 等待 Flash 結束忙碌狀態 |
| `readMemory()` | 從指定地址讀取 4 bytes |
| `writeMemory()` | 向指定地址寫入 1 byte |
| `eraseSector()` | 擦除 4 KB Sector |
| `USB_FlashTask()` | 處理 USB 資料與 Flash 操作流程 |

### Flash 資料處理流程

1. 接收電腦傳送的資料。
2. 擦除指定的 Flash Sector。
3. 逐 byte 寫入接收到的資料。
4. 每次讀取 4 bytes，直到取得完整資料。
5. 將 Flash 實際讀出的資料透過 USB 回傳。

NOR Flash 的寫入操作只能將 bit 從 1 改為 0，因此重新寫入任意資料前，需要先執行擦除操作。

## 使用方式

1. 使用 STM32CubeIDE 編譯專案。
2. 透過 ST-LINK 將程式燒錄至 STM32。
3. 將開發板的 USB 接口連接至電腦。
4. 開啟 VS Code Serial Monitor。
5. 選擇 STM32 對應的 COM Port。
6. 將 Baud Rate 設定為 115200。
7. 傳送一段短字串。
8. 等待 STM32 回傳從 Flash 讀出的資料。

注意：本專案使用原生 USB CDC，而非實體 UART，因此 Baud Rate 設定不會決定實際的 USB 傳輸速率。

## 實驗結果

測試日期：2026/12/01

```text
---- Opened the serial port COM5 ----
---- Sent utf8 encoded message: "test" ----
test
---- Sent utf8 encoded message: "hello" ----
hello
---- Sent utf8 encoded message: "stm32@home" ----
stm32@home
```

### 里程碑

- [x] M1：建立 USB CDC Virtual COM Port
- [x] M2：實現 PC → STM32 → PC Echo
- [x] M3：實現 PC → STM32 → Flash Write → Flash Read → PC

三筆不同內容與長度的測試資料均成功寫入 Flash、讀取並回傳至電腦。

## 目前限制

- 單次接收上限為 64 bytes。
- 一次只處理一個 USB 接收區塊。
- 電腦必須等待回傳後再傳送下一筆資料。
- 尚未實作長資料的封包重組與通訊協定。
- 尚未實作 USB 斷線恢復及傳輸重試機制。
- Flash 操作目前集中於 `main.c`，尚未封裝為獨立 Library。
- TFT 與 Keypad 功能暫時停用，原始程式碼仍保留。
- 尚未獨立驗證斷電後的資料保存功能。

### Flash 儲存區域

```c
#define FLASH_TEST_ADDR 0x124000U
```

本實驗使用固定的 Flash 測試地址。

**注意：每次處理接收資料時，都會擦除 `0x124000` 至 `0x124FFF` 的完整 4 KB Sector，請勿在此區域儲存重要資料。**

## 後續改進方向

- [ ] 將 SPI Flash 操作封裝為獨立 Driver。
- [ ] 建立獨立的 Read、Write、Erase 指令。
- [ ] 驗證斷電後的資料保存功能。
- [ ] 使用 Enum 管理 USB 通訊狀態。
- [ ] 改善 Buffer 管理與錯誤處理。
- [ ] 建立完整的 USB 資料傳輸協定。
- [ ] 恢復 TFT 與 Keypad 功能。
- [ ] 整合感測器資料擷取、Flash 儲存與 USB 資料下載。
