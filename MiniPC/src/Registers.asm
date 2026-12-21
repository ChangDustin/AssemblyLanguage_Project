; =====================================================================
; Registers.asm  —  組員 A：CPU 狀態
; 通用暫存器 R0–R3、PC、IR、SP、旗標 Z / C、中斷控制（IE、向量）、Halted、週期數
; =====================================================================
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc

.data
cpu_regs    BYTE  4 DUP(0)      ; R0, R1, R2, R3
cpu_pc      DWORD 0             ; 指令索引（不是 byte 位址）
cpu_ir      DWORD 0             ; Instruction Register = (Byte2<<16)|(Byte1<<8)|Opcode
cpu_sp      BYTE  STACK_BASE    ; Stack Pointer：E0h = 空堆疊
cpu_cycles  DWORD 0             ; 週期計數器：已執行幾條指令
cpu_zf      BYTE  0             ; Zero Flag：結果為 0
cpu_cf      BYTE  0             ; Carry Flag：進位 / 借位 / 移出的位元
cpu_ie      BYTE  0             ; Interrupt Enable：1 = 接受鍵盤中斷
cpu_ivec    BYTE  0             ; 中斷向量：ISR 的指令索引（EI target 設定）
cpu_intr    BYTE  0             ; 1 = 上一次 CPU_Step 是「進入中斷」
cpu_halted  BYTE  0
cpu_err     BYTE  ERR_NONE

.code
; ---------------------------------------------------------------------
; CPU_Reset()：把 CPU 狀態全部歸零（RAM / 輸出由 MEM_Reset、IO_Reset 負責）
; ---------------------------------------------------------------------
CPU_Reset PROC
    mov  DWORD PTR cpu_regs, 0  ; 一次清掉 R0–R3 四個 byte
    mov  cpu_pc, 0
    mov  cpu_ir, 0
    mov  cpu_sp, STACK_BASE     ; 堆疊清空
    mov  cpu_cycles, 0
    mov  cpu_zf, 0
    mov  cpu_cf, 0
    mov  cpu_ie, 0              ; 開機時中斷關閉，程式要用 EI 打開
    mov  cpu_ivec, 0
    mov  cpu_intr, 0
    mov  cpu_halted, 0
    mov  cpu_err, ERR_NONE
    mov  alu_op, 0              ; ALU 顯示也清掉
    mov  alu_x, 0
    mov  alu_y, 0
    mov  alu_r, 0
    ret
CPU_Reset ENDP

END
