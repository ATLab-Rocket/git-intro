# 自我介紹
- 你的名字:一句話自我介紹
-
# 12/28進度
更新SD_CARD檔案
## 說明
- CSV 寫入：每秒把 `count,tick,alt,temp` 寫進 FLIGHT.CSV（alt、temp 目前是用 count 算出來的假資料）
  - 用 `snprintf` 把數字組成一行文字，`sizeof` 防止寫超過，回傳值 `len` 決定要寫幾個 byte
- 把寫入整理成函式：
  - `csv_open()`：開機時開檔一次（`FA_OPEN_APPEND`），之後一直開著
  - `csv_write_row(count, tick, alt, temp)`：寫一行，回傳 FatFs 錯誤碼
    - 檢查字串有沒有被截斷（`len >= sizeof(line)`），以及有沒有寫完整（`bw != len`，例如卡滿）
    - 每 10 行呼叫一次 `f_sync` 存檔（不關檔）
  - 用獨立的 `FIL csv_file`，不跟自檢、讀 DATA.CSV 共用 `USERFile`
- 速度：每行從約 55 ms（每次開檔、關檔）降到約 0 ms
  - `f_sync` 那一行約 30 ms；FatFs 的 512 byte 緩衝區裝滿、整頁寫進卡的那一行約 15 ms
- 斷電測試：跑到 row 20 之後直接拔 USB，檔案最後一行是 row 19（最後一次 `f_sync`），符合預期
  - 取捨：存檔越少寫得越快，但斷電時會丟掉還沒存檔的資料
- CSV 讀取整理成函式：
  - `csv_load(name, t[], alt[], temp[], max)`：讀檔、跳過標題，好的行存進陣列，回傳讀到幾行（打不開回傳 -1）
  - `csv_parse_row(line, ...)`：用 `strtof` 的 `end` 檢查每一欄
    - `end == p`：沒讀到數字（例如 `abc`）
    - 前兩欄後面必須是 `,`，最後一欄後面必須是行尾（欄位太少或太多都算壞行）
  - 測試：在 DATA.CSV 加入 3 行壞資料，全部被擋下，rows 仍然是 4

### 序列埠輸出格式
- 開機時：
  - `[1]`～`[4]`、`SELFTEST PASS`：自檢結果（同 12/05）
  - `bad line N: ...`：DATA.CSV 第 N 行有壞欄位，被跳過
  - `csv_load rows=4`：成功讀到幾行好資料
  - `rowN: t=... alt=... temp=...`：讀到的每一筆資料
- 之後每秒：`row 3 fr=0 dt=0`
  - `fr`：這一行寫入 FLIGHT.CSV 的結果（0 = 成功）
  - `dt`：寫這一行花了幾 ms

### FLIGHT.CSV 格式
```
0,11544,0.00,25.00
1,12552,1.50,24.99
2,13559,3.00,24.98
```
（count, 開機後毫秒數, 高度, 溫度）

## 下一步
- CAN 板對板：需要 2 個 SN65HVD230 收發器模組和第二塊板子
- 之後接上真的感測器，把假的 alt、temp 換成真實數據


- 
# 11/23進度
更新SD_CARD檔案
## 說明
- 開啟 USB 虛擬序列埠（CDC），STM32 可以透過 Mini USB 把文字傳到電腦
  （時鐘改用 HSE 8MHz → 168MHz，USB 48MHz）
- 用 VS Code Serial Monitor（COM 埠）查看輸出
- 把 SD 卡程式整理成三個函式：
  - `sd_init()`：初始化 SD 卡（CMD0 → CMD8 → ACMD41 → CMD58）
  - `sd_read_sector(n, buf)`：讀第 n 頁（CMD17）
  - `sd_write_sector(n, buf)`：寫第 n 頁（CMD24）
- 測試：寫入 "Hello SD card from STM32!" 到第 20000 頁，再讀回來，內容正確
- 解讀卡上資料：MBR（第 0 頁）、FAT32 開機磁區（第 8192 頁）、根目錄（第 16384 頁，目前是空的）

### 序列埠輸出格式
- `init=0 write=0 read=0`：全部成功（0 = 成功）
- `init` 不是 0：數字代表卡在第幾步（1=CMD0, 2=CMD8, 3=ACMD41, 4=CMD58）
- 下面接著印出讀到的 512 bytes（hex dump）

## 下一步
- 接上 FatFs（user_diskio.c），用檔案的方式讀寫 test.txt


# 11/16進度
上傳SD_CARD檔案
## 說明
透過SPI跟MicroSD卡溝通，完成初始化，讀出卡上第 0 頁的資料
並且透過LED閃爍呈現結果
### LED 燈號
- D2 + D3 都亮：成功
- 只有 D2：CMD8 或 ACMD41 失敗
- 只有 D3：CMD0 失敗或讀取失敗
---
陳依彤:中央資工大二

張庭瑜:化學系大二
