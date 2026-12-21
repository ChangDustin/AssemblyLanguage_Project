# MiniPC-8 共同介面規格 v2（兩人都要遵守）

> 這份檔案 = 企劃書第 2、3 頁的「可執行版本」，v2 加上完整指令集、旗標 C、鍵盤 / 亂數 I/O 與中斷。
> **改規格前兩人要先講好**，因為 `src/Constants.inc` 和 `src/minipc.h` 要一起改。
> 規格的「標準答案」是 `tests/test_fuzz.c` 裡的參考 CPU（golden model）：組合語言版本每一步都要跟它一模一樣。

## 1. 開發環境

| 項目 | 內容 |
|---|---|
| 組合語言 | MASM（Visual Studio 2022 內建 `ml.exe`），**32-bit x86**、`.model flat, C` |
| 其他語言 | C（監控介面 `monitor.c`、測試）＋ Python 3（組譯器 `mpcasm.py`、打包腳本） |
| 編譯 | 執行 `build.bat`（組長）/ `build_test.bat`（組員）：自動找 VS、組譯、連結、跑測試 |

每個 `.asm` 檔開頭固定：

```asm
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc
```

## 2. 呼叫慣例（Calling Convention）＝ cdecl

- 參數**由右到左 push 到堆疊**，每個參數都是 32-bit `DWORD`（值只用到 0–255）。呼叫者清堆疊（MASM 的 `INVOKE` 會自動處理）。
- 回傳值放 **EAX**。
- **EBX、ESI、EDI、EBP 必須保存**（用到就寫 `USES esi edi`）；EAX、ECX、EDX 可以隨便用。
- 錯誤回報：回傳 **-1**（`0FFFFFFFFh`）。
- C 端看到的名字和 asm 一樣（MASM 會自動加底線 `_`，不用管）。
- `tests/check.h` 的 `preserves()` 會用 inline asm 檢查每個 asm 函式有沒有保存 EBX/ESI/EDI。

## 3. 模組與函式

### 組員 B：Memory.asm（ROM / RAM）

| 函式 | 說明 | 回傳 |
|---|---|---|
| `MEM_Reset()` | RAM 256 bytes 全部清 0（ROM 不動） | – |
| `ROM_Load(src, nInstr)` | 從位址 `src` 複製 `nInstr × 3` bytes 到 ROM，記住已載入指令數 | 0 成功；`nInstr > 256` 回 -1 |
| `ROM_Count()` | 已載入的指令數 | 0–256 |
| `Fetch(pc)` | 取第 `pc` 條指令（**指令索引，不是 byte 位址**） | `EAX = (Byte2 << 16) \| (Byte1 << 8) \| Opcode`；`pc >= ROM_Count()` 回 -1 |
| `ReadRAM(address)` | 讀 RAM（address 只取低 8 bits） | 0–255 |
| `WriteRAM(address, val)` | 寫 RAM（兩者都只取低 8 bits） | – |

### 組員 B：IO.asm（輸出、鍵盤、亂數）

| 函式 | 說明 | 回傳 |
|---|---|---|
| `IO_Reset()` | 清空輸出緩衝區、清掉鍵盤、亂數種子回到 `5Ah` | – |
| `Output(val)` | 把 `val`（低 8 bits）放進輸出緩衝區（最多 64 個，滿了就丟掉新的） | – |
| `IO_Count()` | 緩衝區目前幾個值 | 0–64 |
| `IO_Get(i)` | 第 `i` 個輸出值 | 0–255；`i >= IO_Count()` 回 -1 |
| `IO_ToBinary(val, buf)` | 把 `val` 轉成 8 個字元的二進位字串（如 `"00001000"`）寫到 `buf`，結尾補 `0` | – |
| `VRAM_Row(row)` | 透過 `ReadRAM` 讀 VRAM 第 `row` 列（0–9）的 2 bytes | `EAX = (RAM[E0h+row*2] << 8) \| RAM[E0h+row*2+1]`；超出 0–9 回 0 |
| `IO_KeyPress(code)` *(v2)* | 監控介面呼叫：有按鍵（`code` 低 8 bits，0 不算）。後按的蓋掉先按的 | – |
| `IO_KeyReady()` *(v2)* | 有按鍵在等 = 1（這就是**中斷請求線 IRQ**），沒有 = 0 | 0 / 1 |
| `IO_ReadKey()` *(v2)* | 回傳按鍵並清掉（沒有 = 0） | 0–255 |
| `IO_Random()` *(v2)* | 8-bit Galois LFSR 走一步：右移 1 位，移出的 bit 是 1 就 XOR `B8h`（x⁸+x⁶+x⁵+x⁴+1），回傳新值。週期 255，永遠不會是 0 | 1–255 |

開機種子 `5Ah` → 前幾個亂數固定是 `2Dh AEh 57h 93h …`，所以 `sort.mpc` 每次結果都一樣，可以自動測試。

### 組員 B：ALU.asm（運算單元）

| 函式 / 資料 | 說明 |
|---|---|
| `ALU_Add(x, y)` / `ALU_Sub(x, y)` | 8-bit 加 / 減（只看低 8 bits），回傳結果 0–255 |
| `ALU_And` / `ALU_Or` / `ALU_Xor(x, y)` *(v2)* | 8-bit 邏輯運算 |
| `ALU_Shl(x, y)` / `ALU_Shr(x, y)` *(v2)* | x 左移 / 右移 1 位（y 不使用） |
| `alu_op`、`alu_x`、`alu_y`、`alu_r` | 記錄上一次運算（`alu_op` = 該 ALU 函式對應的 Opcode：02 03 10 11 12 14 15），監控介面顯示 `5 + 3 = 8` |

**旗標**（每個 ALU 函式都要設，直接用 x86 指令後的 `SETZ` / `SETC`）：

| 旗標 | 意義 |
|---|---|
| `cpu_zf`（Z） | 結果 = 0 → 1，否則 0 |
| `cpu_cf`（C） | ADD：進位（x + y > 255）；SUB / CMP：借位（x < y）；SHL：移出的 bit 7；SHR：移出的 bit 0；AND / OR / XOR：一律 0 |

### 組員 B：loader.c / disasm.c（C 語言）

| 函式 | 說明 |
|---|---|
| `int load_bin(path, buf)` | 讀 `.bin` 到 `buf`（至少 768 bytes），回傳指令數 1–256；打不開、0 bytes、不是 3 的倍數、超過 768 bytes 回 -1 |
| `void disasm(ir, out, n)` | 把 `Fetch` 格式的 `ir` 轉成文字寫到 `out`（最多 `n` bytes，含結尾 0） |

`disasm` 輸出格式（數字大寫十六進位）：見第 4 節「disasm」欄；常數（imm、port）用十進位，位址、跳躍目標用 `%02Xh`。無效 Opcode：`??? (20h)`。

### 組員 A（主要部分）：Registers.asm / CPU.asm / monitor.c

| 函式 / 資料 | 說明 |
|---|---|
| `cpu_regs[4]`、`cpu_pc`、`cpu_ir`、`cpu_sp`、`cpu_zf`、`cpu_halted`、`cpu_err` | CPU 狀態（public 變數，C 監控介面直接讀） |
| `cpu_cf`、`cpu_ie`、`cpu_ivec`、`cpu_intr` *(v2)* | 進位旗標、中斷允許、中斷向量、「上一步是中斷」 |
| `cpu_cycles` | 已執行的指令數（每次成功 Fetch + 1），像真實 CPU 的週期計數器 |
| `CPU_Reset()` | 以上全部歸零；SP = `E0h`（堆疊空） |
| `CPU_Step()` | 執行一條指令（或進入一次中斷）：0 = 正常、1 = 已停止（HALT）、-1 = 錯誤（看 `cpu_err`） |
| `CPU_Run(maxSteps)` | 一直 Step 直到 HALT / 錯誤 / 跑滿 maxSteps（回傳最後狀態，跑滿回 0） |

錯誤碼 `cpu_err`：`1` 無效 Opcode、`2` 無效暫存器編號、`3` PC 超出已載入 ROM、`4` 堆疊溢位 / 下溢。**出錯時 PC 和其他狀態都不動**（只設錯誤碼）。

系統重設 = `CPU_Reset()` + `MEM_Reset()` + `IO_Reset()`（由 `monitor.c` 一起呼叫）。

## 4. 指令集 v2（每條固定 3 bytes：Opcode, Byte1, Byte2）

32 條指令，五種定址模式：**立即**（imm）、**暫存器**（Rs）、**直接**（[addr]）、**暫存器間接**（[Rs]）、**堆疊**（PUSH/POP/CALL/RET）。
`01h–0Bh`、`FFh` 是 v1 原本的指令，編碼完全不變，舊程式照跑。

| Opcode | 組合語言 | Byte1 / Byte2 | 功能 | 旗標 | disasm |
|---|---|---|---|---|---|
| `01h` | `MOVI Rd, imm` | Rd / imm | Rd = imm | – | `MOVI R0, 5` |
| `02h` | `ADD Rd, Rs` | Rd / Rs | Rd = Rd + Rs | Z C | `ADD R0, R1` |
| `03h` | `SUB Rd, Rs` | Rd / Rs | Rd = Rd − Rs | Z C | `SUB R0, R1` |
| `04h` | `LOAD Rd, [addr]` | Rd / addr | Rd = RAM[addr] | – | `LOAD R2, [10h]` |
| `05h` | `STORE Rs, [addr]` | Rs / addr | RAM[addr] = Rs | – | `STORE R0, [E0h]` |
| `06h` | `JNZ target` | target / 0 | Z = 0 時 PC = target | – | `JNZ 02h` |
| `07h` | `OUT Rs` | Rs / 0 | Output(Rs)（7 段顯示器） | – | `OUT R2` |
| `08h` | `PUSH Rs` | Rs / 0 | SP = SP − 1；RAM[SP] = Rs | – | `PUSH R1` |
| `09h` | `POP Rd` | Rd / 0 | Rd = RAM[SP]；SP = SP + 1 | – | `POP R2` |
| `0Ah` | `CALL target` | target / 0 | PUSH (PC + 1)；PC = target | – | `CALL 05h` |
| `0Bh` | `RET` | 0 / 0 | PC = POP | – | `RET` |
| `0Ch` | `MOV Rd, Rs` | Rd / Rs | Rd = Rs | – | `MOV R1, R2` |
| `0Dh` | `LDR Rd, [Rs]` | Rd / Rs | Rd = RAM[Rs]（暫存器當指標） | – | `LDR R0, [R3]` |
| `0Eh` | `STR Rs, [Rd]` | **Rs / Rd** | RAM[Rd] = Rs | – | `STR R2, [R1]` |
| `0Fh` | `IN Rd, port` | Rd / port | Rd = port 0：鍵盤（讀走就清掉）；1：亂數；其他：0 | – | `IN R3, 1` |
| `10h` | `AND Rd, Rs` | Rd / Rs | Rd = Rd & Rs | Z, C = 0 | `AND R0, R1` |
| `11h` | `OR Rd, Rs` | Rd / Rs | Rd = Rd \| Rs | Z, C = 0 | `OR R0, R1` |
| `12h` | `XOR Rd, Rs` | Rd / Rs | Rd = Rd ^ Rs | Z, C = 0 | `XOR R0, R1` |
| `13h` | `CMP Rd, Rs` | Rd / Rs | 算 Rd − Rs 只設旗標，**不寫回** | Z C | `CMP R0, R1` |
| `14h` | `SHL Rd` | Rd / 0 | Rd = Rd << 1 | Z, C = 舊 bit 7 | `SHL R2` |
| `15h` | `SHR Rd` | Rd / 0 | Rd = Rd >> 1 | Z, C = 舊 bit 0 | `SHR R3` |
| `16h` | `ADDI Rd, imm` | Rd / imm | Rd = Rd + imm（`ADDI R0, -1` = 減 1） | Z C | `ADDI R0, 255` |
| `17h` | `ANDI Rd, imm` | Rd / imm | Rd = Rd & imm | Z, C = 0 | `ANDI R1, 15` |
| `18h` | `CMPI Rd, imm` | Rd / imm | 算 Rd − imm 只設旗標 | Z C | `CMPI R2, 160` |
| `19h` | `JMP target` | target / 0 | PC = target | – | `JMP 0Dh` |
| `1Ah` | `JZ target` | target / 0 | Z = 1 時跳 | – | `JZ 07h` |
| `1Bh` | `JC target` | target / 0 | C = 1 時跳（無號 <） | – | `JC FFh` |
| `1Ch` | `JNC target` | target / 0 | C = 0 時跳（無號 >=） | – | `JNC 10h` |
| `1Dh` | `EI target` | target / 0 | 中斷向量 = target；IE = 1 | – | `EI 13h` |
| `1Eh` | `DI` | 0 / 0 | IE = 0 | – | `DI` |
| `1Fh` | `IRET` | 0 / 0 | POP FLAGS；POP PC；IE = 1 | 還原 Z C | `IRET` |
| `FFh` | `HALT` | 0 / 0 | 停止，PC 不動（中斷也叫不醒） | – | `HALT` |

- 暫存器編號 `0–3` = R0–R3，其他 → `ERR_REG`。`00h`、`20h–FEh` → `ERR_OPCODE`。
- 一般指令執行完 PC + 1；成立的跳躍、CALL、RET、IRET 直接設 PC；HALT 保留 PC。
- **比大小**：`CMP a, b` 之後，`JZ` = 相等、`JC` = a < b（無號）、`JNC` = a >= b。
- `CALL` 在第 255 條（返回位址 256 放不進 8 bits）→ `ERR_PC`。

## 5. 中斷（v2）

**檢查時機**：`CPU_Step()` 一開始（還沒有出錯、沒有 HALT），如果 `IE = 1` 且 `IO_KeyReady() = 1`，這一步就**不執行指令**，改成進入中斷：

1. 堆疊至少要有 2 bytes 空間（SP ≥ `C2h`），否則 `ERR_STACK`（狀態不變）。
2. PUSH 返回位址 = 目前 PC（還沒執行的那一條）。
3. PUSH FLAGS = `(C << 1) | Z`。
4. `IE = 0`（中斷服務程式 ISR 執行時不會再被打斷）、`PC = cpu_ivec`、`cpu_intr = 1`。週期數**不加**。

`IRET`：堆疊至少要有 2 bytes（SP ≤ `DEh`），否則 `ERR_STACK`（狀態不變）；POP FLAGS（bit 0 → Z、bit 1 → C）、POP PC、`IE = 1`。

- 鍵盤中斷是**準位觸發**：ISR 要用 `IN Rd, 0` 把按鍵讀走，否則 IRET 之後馬上又進中斷。
- `EI` 執行完的下一步就可以進中斷（沒有 x86 STI 那種延遲一條）。
- 為什麼要存 FLAGS：中斷可能發生在 `CMP` 和 `JC` 之間，ISR 會改到旗標；IRET 還原後主程式才不會判斷錯（`interrupt.mpc` 就是示範）。

鍵盤代碼（監控介面執行中按鍵）：方向鍵 ↑↓←→ = `1 2 3 4`，其他按鍵 = 大寫 ASCII（Enter = `0Dh`、空白 = `20h`）。

## 6. 記憶體配置

| 位址 | 用途 |
|---|---|
| ROM | 最多 256 條指令 × 3 bytes（跟 RAM 分開：哈佛架構） |
| RAM `00h–BFh` | 一般資料（192 bytes） |
| RAM `C0h–DFh` | 堆疊 32 bytes，往下長。SP 指向「最上面那一筆」；SP = `E0h` 空、SP = `C0h` 滿 |
| RAM `E0h–F3h` | VRAM 20 bytes = 16 × 10 像素，每列 2 bytes，**bit 7 是最左邊的像素** |
| RAM `F4h–FFh` | 一般資料 |
| I/O port 0 | 鍵盤（讀） |
| I/O port 1 | 亂數 LFSR（讀） |
| 輸出 | `OUT` → 7 段顯示器 + 輸出緩衝區 |

像素位置 `pos = y × 16 + x`（0–159）→ VRAM 位址 `E0h + pos / 8`、遮罩 `80h >> (pos mod 8)`。

## 7. 程式檔格式

- `.mpc`：MiniPC 組合語言原始檔（文字，UTF-8）。
- `.bin`：機器碼，每條指令 3 bytes 連續排列，檔案大小必須是 3 的倍數、3～768 bytes（1～256 條指令）。

### `.mpc` 語法（給 `mpcasm.py`）

```
; 註解用分號
VRAM  EQU 0E0h      ; 常數（只能用前面已經定義的名字）
LAST  EQU VRAM + 19
start:              ; 標籤（label）= 下一條指令的索引
    MOVI R0, 3      ; 大小寫都可以
loop: OUT R0        ; 標籤後面可以直接接指令
    ADDI R0, -1     ; 負數常數 = 二補數（-1 → FFh）
    JNZ  loop       ; 跳躍可接標籤、數字或運算式
    STORE R0, [VRAM+2]
    LDR  R1, [R2]   ; 暫存器間接
    IN   R3, 1      ; port
    HALT
```

- 數字：十進位 `10`、十六進位 `10h` / `0x10`。（`h` 結尾如果開頭是字母要補 0，例如 `0FFh`）
- 運算式：數字、標籤、`EQU` 常數用 `+` / `-` 連起來，例如 `VRAM+19`、`loop+1`、`-16`。
- 範圍：常數（`MOVI ADDI ANDI CMPI IN` 的第二個運算元）−128～255；位址、跳躍目標 0～255。
- 標籤 / 常數名：英文字母或底線開頭，後面可接英數字或底線，不分大小寫，不能重複，不能跟暫存器、指令或 `EQU` 同名。
- 指令數最多 256 條。運算元數量不對、數字超出範圍、未知名字、`LDR`/`STR` 沒有寫 `[Rn]` → 錯誤。

### `mpcasm.py` 命令列

```
python tools/mpcasm.py programs/add.mpc            # 產生 programs/add.bin
python tools/mpcasm.py programs/add.mpc -o out.bin # 指定輸出
python tools/mpcasm.py programs/add.mpc --list     # 同時印出列表
```

`--list` 每行格式：`00: 01 00 05  MOVI R0, 5`（索引兩位十六進位、3 個 byte、兩個空白、原始指令去掉註解和標籤後的文字）。

錯誤時印到 stderr：`<檔名>:<行號>: error: <訊息>`，exit code 1，不產生 .bin。

Python 也可以當函式庫用：`assemble(text: str) -> bytes`，錯誤時丟 `AsmError`（有 `.line` 屬性）。

## 8. 驗證

| 測試 | 內容 |
|---|---|
| `tests/test_core.c` | 企劃書範例逐步對照、錯誤處理、堆疊、v2 指令、中斷進出、`snake.mpc` 冒煙測試 |
| `tests/test_b.c` | 組員模組 T1–T5 與 T2+ / T3+ / T5+ 驗收 |
| `tests/test_fuzz.c` | **差分模糊測試**：獨立的 C 參考 CPU 與組合語言 CPU 跑 100 萬條隨機指令（含隨機按鍵 / 中斷），每一步比對全部狀態 |
| `tools/test_mpcasm.py` | 組譯器 |
| `build.bat` 第 5 步 | 範例程式的輸出（`add` = 8、`countdown` = 3 2 1、`subroutine` = 12 30、`sort` = 42） |
