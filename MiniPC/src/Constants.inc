; =====================================================================
; Constants.inc  —  MiniPC-8 共同約定（兩人共用，改之前要先講好）
; Opcode、尺寸、錯誤碼、I/O port、所有模組的函式原型（PROTO）與共用變數。
; 呼叫慣例：cdecl，參數都是 DWORD，回傳值在 EAX，保存 EBX/ESI/EDI/EBP。
; =====================================================================

; ---------- 尺寸 ----------
ROM_MAX     EQU 256         ; ROM 最多 256 條指令
INSTR_SIZE  EQU 3           ; 每條指令 3 bytes
RAM_SIZE    EQU 256         ; RAM 256 bytes
OUT_MAX     EQU 64          ; 輸出緩衝區大小
VRAM_BASE   EQU 0E0h        ; 虛擬顯示器 E0h–F3h（16 x 10 像素）
VRAM_ROWS   EQU 10          ; 10 列，每列 2 bytes
STACK_BASE  EQU 0E0h        ; 堆疊 C0h–DFh，往下長；SP = E0h 表示空的
STACK_LIMIT EQU 0C0h        ; SP = C0h 表示滿了（32 bytes）

; ---------- Opcode：v1（企劃書 8 條 + 堆疊 4 條） ----------
OP_MOVI     EQU 01h
OP_ADD      EQU 02h
OP_SUB      EQU 03h
OP_LOAD     EQU 04h
OP_STORE    EQU 05h
OP_JNZ      EQU 06h
OP_OUT      EQU 07h
OP_PUSH     EQU 08h
OP_POP      EQU 09h
OP_CALL     EQU 0Ah
OP_RET      EQU 0Bh
; ---------- Opcode：v2 擴充（20 條） ----------
OP_MOV      EQU 0Ch         ; MOV  Rd, Rs
OP_LDR      EQU 0Dh         ; LDR  Rd, [Rs]   暫存器間接定址
OP_STR      EQU 0Eh         ; STR  Rs, [Rd]
OP_IN       EQU 0Fh         ; IN   Rd, port
OP_AND      EQU 10h
OP_OR       EQU 11h
OP_XOR      EQU 12h
OP_CMP      EQU 13h         ; 只設旗標、不寫回的 SUB
OP_SHL      EQU 14h         ; 左移 1 位，移出的位元進 C
OP_SHR      EQU 15h         ; 右移 1 位，移出的位元進 C
OP_ADDI     EQU 16h         ; ADDI Rd, imm
OP_ANDI     EQU 17h
OP_CMPI     EQU 18h
OP_JMP      EQU 19h
OP_JZ       EQU 1Ah
OP_JC       EQU 1Bh
OP_JNC      EQU 1Ch
OP_EI       EQU 1Dh         ; EI target：中斷向量 = target，IE = 1
OP_DI       EQU 1Eh
OP_IRET     EQU 1Fh
OP_LAST     EQU 1Fh         ; 解碼表涵蓋 00h–1Fh
OP_HALT     EQU 0FFh

; ---------- I/O port 與鍵盤代碼 ----------
PORT_KBD    EQU 0           ; IN Rd, 0：讀鍵盤（讀完清掉，沒按鍵 = 0）
PORT_RND    EQU 1           ; IN Rd, 1：讀亂數（8-bit LFSR）
KEY_UP      EQU 1
KEY_DOWN    EQU 2
KEY_LEFT    EQU 3
KEY_RIGHT   EQU 4
RNG_SEED    EQU 5Ah         ; IO_Reset 後 LFSR 的初值（不能是 0）

; ---------- CPU_Step 回傳值 / 錯誤碼 ----------
ST_OK       EQU 0
ST_HALTED   EQU 1
ST_ERROR    EQU -1
ERR_NONE    EQU 0
ERR_OPCODE  EQU 1           ; 無效 Opcode
ERR_REG     EQU 2           ; 無效暫存器編號
ERR_PC      EQU 3           ; PC 超出已載入的 ROM
ERR_STACK   EQU 4           ; 堆疊溢位 / 下溢

; ---------- 組員 B：Memory.asm ----------
MEM_Reset   PROTO
ROM_Load    PROTO src:DWORD, nInstr:DWORD
ROM_Count   PROTO
Fetch       PROTO pc:DWORD
ReadRAM     PROTO address:DWORD
WriteRAM    PROTO address:DWORD, val:DWORD

; ---------- 組員 B：IO.asm ----------
IO_Reset    PROTO
Output      PROTO val:DWORD
IO_Count    PROTO
IO_Get      PROTO idx:DWORD
IO_ToBinary PROTO val:DWORD, buf:DWORD
VRAM_Row    PROTO row:DWORD
IO_KeyPress PROTO code:DWORD    ; v2：鍵盤控制器（監控介面把按鍵送進來）
IO_KeyReady PROTO               ; v2：有按鍵在等 → 1（中斷請求線）
IO_ReadKey  PROTO               ; v2：讀出按鍵並清掉
IO_Random   PROTO               ; v2：LFSR 走一步，回傳新值

; ---------- 組員 B：ALU.asm（全部都是 (x, y) → 結果，並設定 cpu_zf / cpu_cf） ----------
ALU_Add     PROTO x:DWORD, y:DWORD
ALU_Sub     PROTO x:DWORD, y:DWORD
ALU_And     PROTO x:DWORD, y:DWORD  ; v2
ALU_Or      PROTO x:DWORD, y:DWORD  ; v2
ALU_Xor     PROTO x:DWORD, y:DWORD  ; v2
ALU_Shl     PROTO x:DWORD, y:DWORD  ; v2（y 不使用）
ALU_Shr     PROTO x:DWORD, y:DWORD  ; v2（y 不使用）

; ---------- 組員 A：CPU.asm / Registers.asm ----------
CPU_Reset   PROTO
CPU_Step    PROTO
CPU_Run     PROTO maxSteps:DWORD

; ---------- 共用變數（cpu_* 在 Registers.asm、alu_* 在 ALU.asm 定義，其他檔自動變 EXTERN）----------
EXTERNDEF cpu_regs:BYTE     ; R0–R3（4 bytes）
EXTERNDEF cpu_pc:DWORD      ; 程式計數器（指令索引）
EXTERNDEF cpu_ir:DWORD      ; 指令暫存器（最近一次 Fetch 的結果）
EXTERNDEF cpu_sp:BYTE       ; 堆疊指標
EXTERNDEF cpu_cycles:DWORD  ; 已執行指令數（週期計數器）
EXTERNDEF cpu_zf:BYTE       ; Zero Flag
EXTERNDEF cpu_cf:BYTE       ; v2：Carry Flag（進位 / 借位 / 移出的位元）
EXTERNDEF cpu_ie:BYTE       ; v2：Interrupt Enable
EXTERNDEF cpu_ivec:BYTE     ; v2：中斷向量（ISR 的指令索引）
EXTERNDEF cpu_intr:BYTE     ; v2：1 = 這一步是「進入中斷」，不是執行指令
EXTERNDEF cpu_halted:BYTE   ; 1 = 已停止
EXTERNDEF cpu_err:BYTE      ; 錯誤碼
EXTERNDEF alu_op:BYTE       ; 上一次 ALU 運算（OP_ADD / OP_SUB / OP_AND … / 0）
EXTERNDEF alu_x:BYTE
EXTERNDEF alu_y:BYTE
EXTERNDEF alu_r:BYTE
