# MiniPC-8：用組合語言打造的 8-bit 虛擬電腦

32-bit MASM 組合語言實作 CPU / ALU / 暫存器 / 堆疊 / 中斷控制 / ROM / RAM / I/O（鍵盤、亂數、VRAM），
C 語言寫監控面板、載入器、反組譯器與測試，Python 寫組譯器。

- **指令集 v2：32 條指令、5 種定址模式**（立即、暫存器、直接、暫存器間接、堆疊），Z / C 兩個旗標，完整的條件跳躍。
- **硬體中斷**：鍵盤按下 → CPU 自動推入 PC 與 FLAGS、跳到中斷服務程式，`IRET` 還原（跟 x86 `INT` / `IRET` 同一個觀念）。
- **CPU 解碼用「解碼 ROM」查表**：每個 Opcode 一筆控制字（執行程式、ALU 函式指標、控制位元），11 條 ALU 指令共用一段程式。
- **差分模糊測試**：獨立寫一顆 C 參考 CPU，跟組合語言 CPU 跑 100 萬條隨機指令（含隨機中斷）逐步比對，0 個不一致。
- **效能**：組合語言 CPU 每秒約 1 億條指令（~100 MIPS），是 1978 年 Intel 8086 的 300 倍。
- 能玩的程式：**貪食蛇**（鍵盤中斷控制）、**排序視覺化**（亂數 + 即時繪圖）、中斷示範。

## 快速開始

```
build.bat                               :: 組譯 + 編譯 + 全部測試 + 驗證示範程式輸出（需 Visual Studio 2022 + Python 3）
build\minipc.exe                        :: 互動模式（自動列出 programs\ 的程式，按 1-9、0 切換）
build\minipc.exe programs\snake.bin     :: 直接載入指定程式
build\minipc.exe --run programs\sort.bin   :: 不互動，印出逐步追蹤表（Z、C、SP）與最後的畫面
build\minipc.exe --bench                :: 效能測試：組合語言 CPU 每秒跑幾百萬條指令（MIPS）
python tools\mpcasm.py programs\xxx.mpc --list  :: 組譯自己寫的程式
python integrate.py <組員的 zip>        :: 整合組員交回的模組（失敗會自動還原）
```

玩貪食蛇：按 `5` 載入 snake → 按 `+` 調到 `20k/s` → 按 `R` 執行 → 方向鍵控制，`Esc` 暫停。

## 監控畫面

畫面做成一台實體電腦的前面板。開機先做燈號測試和 RAM 自我測試：把 256 bytes 逐格寫入再讀回（真的呼叫組合語言的 `WriteRAM` / `ReadRAM`），通過才進入面板。

| 區塊 | 看得到什麼 |
|---|---|
| 機殼上緣 | 銘牌、週期計數器、PWR / RUN / HALT / ERR 指示燈 |
| REGISTERS | R0–R3 各 8 顆 LED（亮 = 1）＋ 16 / 10 進位，上一步改變的反黃 |
| ALU | 上一次運算的直式二進位算式（+ − & \| ^ << >>）、Z / C 旗標燈、中斷允許 IE 燈與中斷向量 |
| CONTROL UNIT | PC、IR（opcode 黃燈 + 兩個運算元紅燈 + 反組譯）、SP 與堆疊內容、狀態 |
| BUS | 上一步用到哪些單元（FETCH / ALU / MEM RD / MEM WR / STACK / I/O / JUMP / IRQ 燈），位址與資料匯流排上的值 |
| FETCH / DECODE / EXECUTE | 上一條指令的三個階段，用 `R0 ← R0 + R1 = 5 + 3 = 8,  Z ← 0  C ← 0` 這種暫存器傳送語言（RTL）說明；進入中斷時顯示 INTERRUPT 階段 |
| ROM / RAM | 程式列表（`>` PC、`●` 中斷點）、256 bytes RAM（黃 = 剛寫入、紫 = 堆疊、綠 = VRAM） |
| CRT / OUT PORT | 16×10 綠色 CRT 螢幕（直接顯示 VRAM）、紅色 7 段顯示器（最後一個 OUT 的值）、KEY WAITING 燈（= 中斷請求線） |

按鍵（停止時）：`S` 單步、`R` 連續執行、`↑` `↓` 選擇程式列、`B` 設 / 取消中斷點、`+` `-` 調整速度、`T` 重設、`1`–`9`、`0` 切換程式、`Q` 離開。
執行中：`Esc` 或 `R` 暫停、`+` `-` 調速，**其他按鍵送進 MiniPC 的鍵盤 port**（方向鍵 = 1–4，字母 = 大寫 ASCII），會觸發鍵盤中斷。
速度：1000 ms ～ 0 ms 一步（教學用），以及加速模式 5k / 20k / 100k 條指令每秒（每秒畫 30 次）。
建議用 Windows Terminal（Windows 11 預設），視窗至少 120 × 30（太小會在訊息列提醒，調整視窗大小後畫面自動重畫）。

## 範例程式

| 程式 | 展示什麼 |
|---|---|
| `add` | 企劃書第 4 頁的 5 + 3，逐步對照表格 |
| `countdown` | 迴圈與 JNZ |
| `heart` | 只用 MOVI + STORE 在 VRAM 畫圖 |
| `subroutine` | CALL / RET / PUSH / POP，被呼叫者保存暫存器（同 cdecl） |
| `sort` | 泡沫排序視覺化：亂數產生 16 根長條，排序過程即時畫出，輸出交換次數 42 |
| `interrupt` | 主程式用進位旗標跑 16-bit 計數器；按鍵 → 中斷 → ISR 移動游標 → IRET 回去繼續數 |
| `snake` | 貪食蛇（145 條指令）：鍵盤中斷改方向、亂數放食物、環狀佇列存蛇身、AND 做碰撞偵測 |

## 檔案

| 檔案 | 語言 | 負責 | 內容 |
|---|---|---|---|
| `src/Constants.inc`、`src/minipc.h` | asm / C | 共同 | Opcode、尺寸、函式原型（asm 版 / C 版） |
| `src/Registers.asm` | asm | A | CPU 狀態 R0–R3、PC、IR、SP、Z、C、IE、中斷向量、週期數、CPU_Reset |
| `src/CPU.asm` | asm | A | Fetch → Decode（解碼 ROM 查表）→ Execute、堆疊、中斷進出、CPU_Step、CPU_Run |
| `src/monitor.c` | C | A | 實體電腦風格的監控面板、開機自我測試、中斷點、加速模式、鍵盤、`--run` 追蹤、`--bench` |
| `src/Memory.asm` | asm | B T1（暫代版） | ROM / RAM、Fetch、ReadRAM、WriteRAM |
| `src/IO.asm` | asm | B T2（暫代版） | 輸出緩衝區、IO_ToBinary、VRAM_Row、鍵盤控制器、LFSR 亂數 |
| `src/ALU.asm` | asm | B T3（暫代版） | 8-bit ADD SUB AND OR XOR SHL SHR、Z / C 旗標（MACRO 產生） |
| `src/loader.c` | C | B T4（暫代版） | 讀 `.bin` 程式檔 |
| `src/disasm.c` | C | B T5（暫代版） | 反組譯：機器碼 → 文字（格式字串查表） |
| `tools/mpcasm.py` | Python | B T6（暫代版，Codex 起稿） | 組譯器 `.mpc → .bin`：標籤、EQU 常數、運算式、負數常數 |
| `tests/test_core.c` | C | A | 138 項：企劃書表格逐列比對、錯誤處理、堆疊邊界、v2 指令、中斷、貪食蛇冒煙測試、cdecl 檢查 |
| `tests/test_b.c` | C | B 驗收 | 123 項：組員模組（含 v2 的鍵盤、亂數、邏輯運算、反組譯）驗收測試 |
| `tests/test_fuzz.c` | C | A | 黃金模型差分模糊測試：100 萬條隨機指令逐步比對 |
| `programs/*.mpc` | MiniPC | 共同 | 7 個範例程式 |
| `integrate.py` | Python | A | 整合組員 zip |

規格：`SPEC.md`（指令集、中斷、記憶體配置、組譯器語法）。
