; =====================================================================
; CPU.asm  —  組員 A：控制單元 CU（Fetch → Decode → Execute）＋ 中斷控制
; CPU 不直接碰 ROM / RAM / 周邊的陣列，一律透過 Fetch / ReadRAM / WriteRAM / Output / IO_* 介面。
;
; 三個設計重點
;   1. 解碼 ROM（Decode ROM）：每個 Opcode 一筆 12-byte 控制字 OPINFO
;      （執行程式位址、ALU 函式指標、控制位元）。DECODE 階段查表就知道要檢查哪些暫存器、
;      要不要呼叫 ALU、結果要不要寫回 —— 真實 CPU 的控制單元也是用 ROM 產生控制訊號。
;   2. 11 條 ALU 指令（ADD SUB AND OR XOR SHL SHR CMP ADDI ANDI CMPI）共用同一段程式，
;      用「函式指標」呼叫組員的 ALU（cdecl：手動 push 參數 → call → add esp, 8）。
;   3. 中斷：IE = 1 且鍵盤有資料 → 推入 PC 與 FLAGS、IE = 0、PC = 中斷向量；
;      IRET 反過來還原。觀念同 x86 的 INT / IRET。
; =====================================================================
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc

; ---------- 解碼 ROM 的控制位元 ----------
C_RD    EQU 1           ; Operand1 是暫存器編號 → 檢查 0–3
C_RS    EQU 2           ; Operand2 是暫存器編號 → 檢查 0–3
C_IMM   EQU 4           ; ALU 第二個運算元用 Operand2 本身（常數），不是暫存器
C_WB    EQU 8           ; ALU 結果寫回 Rd（CMP / CMPI 不寫回，只留下旗標）

OPINFO STRUCT           ; 解碼 ROM 的一筆控制字
    exec    DWORD ?     ; EXECUTE 階段要跳去的程式
    alu     DWORD ?     ; ALU 指令要呼叫的 ALU 函式（其他指令 = 0）
    ctl     DWORD ?     ; 控制位元 C_RD / C_RS / C_IMM / C_WB
OPINFO ENDS

; 暫存器編號只能是 0–3，否則跳到 bad_reg
CHECK_REG MACRO r
    cmp  r, 3
    ja   bad_reg
ENDM

.code
; ---------------------------------------------------------------------
; 堆疊（RAM C0h–DFh，往下長）：一樣透過 ReadRAM / WriteRAM 匯流排介面存取
; StackPush(val)：滿了回 0；否則 SP = SP - 1、RAM[SP] = val，回 1
; ---------------------------------------------------------------------
StackPush PROC PRIVATE val:DWORD
    movzx ecx, cpu_sp
    cmp   ecx, STACK_LIMIT
    jbe   push_full                 ; SP 已到 C0h：堆疊滿了
    dec   ecx
    mov   cpu_sp, cl
    INVOKE WriteRAM, ecx, val
    mov   eax, 1
    ret
push_full:
    xor   eax, eax
    ret
StackPush ENDP

; StackPop()：空的回 -1；否則 EAX = RAM[SP]、SP = SP + 1
StackPop PROC PRIVATE
    movzx ecx, cpu_sp
    cmp   ecx, STACK_BASE
    jae   pop_empty                 ; SP = E0h：堆疊是空的
    inc   cpu_sp
    INVOKE ReadRAM, ecx
    ret
pop_empty:
    mov   eax, -1
    ret
StackPop ENDP

; ---------------------------------------------------------------------
; CPU_Step()：執行一條指令（或進入一次中斷）
; 回傳 EAX：ST_OK(0) 正常 / ST_HALTED(1) 已停止 / ST_ERROR(-1) 錯誤（看 cpu_err）
; 內部用法：EBX = 控制字位址、ESI = Operand1、EDI = Operand2（三個都是 callee-saved，
;           呼叫 ALU / 記憶體函式後還在）
; ---------------------------------------------------------------------
CPU_Step PROC USES ebx esi edi
    mov   cpu_intr, 0
    cmp   cpu_err, ERR_NONE         ; 出錯後就一直回報錯誤
    jne   is_error
    cmp   cpu_halted, 0             ; HALT 後不再執行（也不再接受中斷）
    jne   is_halted

    ; ================= INTERRUPT：每條指令開始前檢查中斷請求 =================
    cmp   cpu_ie, 0
    je    fetch
    INVOKE IO_KeyReady              ; 鍵盤有資料 = 中斷請求線（IRQ）拉高
    test  eax, eax
    jnz   do_irq

fetch:
    ; ================= FETCH：讀取 ROM[PC] =================
    INVOKE Fetch, cpu_pc
    cmp   eax, -1
    je    bad_pc                    ; PC 超出已載入的 ROM
    mov   cpu_ir, eax               ; 存進指令暫存器 IR
    inc   cpu_cycles                ; 週期計數器 + 1

    ; ================= DECODE：拆欄位 → 查解碼 ROM =================
    movzx ebx, al                   ; Byte0 = Opcode
    movzx esi, ah                   ; Byte1 = Operand1
    shr   eax, 16
    movzx edi, al                   ; Byte2 = Operand2
    cmp   ebx, OP_HALT
    je    do_halt
    cmp   ebx, OP_LAST
    ja    bad_op                    ; 20h–FEh：沒有這個指令
    imul  ebx, ebx, SIZEOF OPINFO   ; EBX = decodeRom + Opcode * 12
    add   ebx, OFFSET decodeRom
    mov   eax, (OPINFO PTR [ebx]).ctl
    test  eax, C_RD
    jz    @F
    CHECK_REG esi                   ; 控制字說 Operand1 是暫存器 → 檢查
@@: test  eax, C_RS
    jz    @F
    CHECK_REG edi                   ; 控制字說 Operand2 是暫存器 → 檢查
@@:
    ; ================= EXECUTE：跳到控制字指定的程式 =================
    jmp   (OPINFO PTR [ebx]).exec

do_movi:                            ; MOVI Rd, imm
    mov   eax, edi
    mov   cpu_regs[esi], al
    jmp   next_pc

do_mov:                             ; MOV Rd, Rs
    mov   al, cpu_regs[edi]
    mov   cpu_regs[esi], al
    jmp   next_pc

do_alu:                             ; 11 條 ALU 指令共用
    mov   eax, edi                  ; 第二個運算元 = Operand2 常數 …
    test  (OPINFO PTR [ebx]).ctl, C_IMM
    jnz   @F
    movzx eax, cpu_regs[edi]        ; … 或暫存器 Rs
@@: movzx ecx, cpu_regs[esi]        ; 第一個運算元 = Rd
    push  eax                       ; cdecl：參數由右到左 push（y 先、x 後）
    push  ecx
    call  (OPINFO PTR [ebx]).alu    ; 透過函式指標呼叫 ALU_Add / ALU_Sub / ALU_And …
    add   esp, 8                    ; 呼叫者清掉兩個參數
    test  (OPINFO PTR [ebx]).ctl, C_WB
    jz    next_pc                   ; CMP / CMPI：只留下旗標
    mov   cpu_regs[esi], al
    jmp   next_pc

do_load:                            ; LOAD Rd, [addr]
    INVOKE ReadRAM, edi
    mov   cpu_regs[esi], al
    jmp   next_pc

do_store:                           ; STORE Rs, [addr]
    movzx eax, cpu_regs[esi]
    INVOKE WriteRAM, edi, eax
    jmp   next_pc

do_ldr:                             ; LDR Rd, [Rs]：位址在暫存器裡（陣列、指標）
    movzx eax, cpu_regs[edi]
    INVOKE ReadRAM, eax
    mov   cpu_regs[esi], al
    jmp   next_pc

do_str:                             ; STR Rs, [Rd]
    movzx eax, cpu_regs[esi]        ; 要寫的值
    movzx ecx, cpu_regs[edi]        ; 位址
    INVOKE WriteRAM, ecx, eax
    jmp   next_pc

do_in:                              ; IN Rd, port
    xor   eax, eax                  ; 沒接裝置的 port 讀到 0
    cmp   edi, PORT_KBD
    jne   @F
    INVOKE IO_ReadKey               ; port 0：鍵盤（讀走就清掉，中斷請求也跟著消失）
    jmp   in_done
@@: cmp   edi, PORT_RND
    jne   in_done
    INVOKE IO_Random                ; port 1：LFSR 亂數
in_done:
    mov   cpu_regs[esi], al
    jmp   next_pc

do_out:                             ; OUT Rs
    movzx eax, cpu_regs[esi]
    INVOKE Output, eax
    jmp   next_pc

do_push:                            ; PUSH Rs
    movzx eax, cpu_regs[esi]
    INVOKE StackPush, eax
    test  eax, eax
    jz    bad_stack
    jmp   next_pc

do_pop:                             ; POP Rd
    INVOKE StackPop
    cmp   eax, -1
    je    bad_stack
    mov   cpu_regs[esi], al
    jmp   next_pc

; ---- 條件跳躍：條件不成立 → PC + 1；成立 → PC = target ----
do_jnz:
    cmp   cpu_zf, 0
    jne   next_pc
    jmp   do_jmp
do_jz:
    cmp   cpu_zf, 0
    je    next_pc
    jmp   do_jmp
do_jc:
    cmp   cpu_cf, 0
    je    next_pc
    jmp   do_jmp
do_jnc:
    cmp   cpu_cf, 0
    jne   next_pc
do_jmp:                             ; JMP target（也是所有成立的條件跳躍的終點）
    mov   cpu_pc, esi
    jmp   step_ok

do_call:                            ; CALL target
    mov   eax, cpu_pc
    inc   eax                       ; 返回位址 = PC + 1
    cmp   eax, ROM_MAX
    jae   bad_pc                    ; 第 255 條的返回位址 256 放不進 8 bits
    INVOKE StackPush, eax
    test  eax, eax
    jz    bad_stack
    mov   cpu_pc, esi               ; 跳到副程式
    jmp   step_ok

do_ret:                             ; RET
    INVOKE StackPop
    cmp   eax, -1
    je    bad_stack
    mov   cpu_pc, eax               ; 回到 CALL 的下一條
    jmp   step_ok

do_ei:                              ; EI target：設定中斷向量、打開中斷
    mov   eax, esi
    mov   cpu_ivec, al
    mov   cpu_ie, 1
    jmp   next_pc

do_di:                              ; DI：關閉中斷
    mov   cpu_ie, 0
    jmp   next_pc

do_iret:                            ; IRET：彈出 FLAGS、返回位址，重新打開中斷
    cmp   cpu_sp, STACK_BASE - 2
    ja    bad_stack                 ; 堆疊裡不到 2 bytes：什麼都不改，直接報錯
    INVOKE StackPop                 ; FLAGS = C<<1 | Z
    mov   ecx, eax
    and   eax, 1
    mov   cpu_zf, al
    shr   ecx, 1
    and   ecx, 1
    mov   cpu_cf, cl
    INVOKE StackPop                 ; 返回位址
    mov   cpu_pc, eax
    mov   cpu_ie, 1
    jmp   step_ok

do_irq:                             ; 進入中斷：像 x86 的 INT，硬體自動保存現場
    cmp   cpu_pc, ROM_MAX
    jae   bad_pc                    ; PC 已經跑出 ROM：返回位址放不進 8 bits
    cmp   cpu_sp, STACK_LIMIT + 2
    jb    bad_stack                 ; 堆疊放不下 PC + FLAGS 兩個 byte
    INVOKE StackPush, cpu_pc        ; 返回位址 = 還沒執行的這一條
    movzx eax, cpu_cf
    add   eax, eax                  ; C 放在 bit 1
    or    al, cpu_zf                ; Z 放在 bit 0
    INVOKE StackPush, eax
    mov   cpu_ie, 0                 ; ISR 執行期間關中斷（不巢狀）
    movzx eax, cpu_ivec
    mov   cpu_pc, eax               ; 跳到中斷服務程式（ISR）
    mov   cpu_intr, 1
    jmp   step_ok

do_halt:                            ; HALT：PC 不動，停止
    mov   cpu_halted, 1
is_halted:
    mov   eax, ST_HALTED
    ret

next_pc:
    inc   cpu_pc
step_ok:
    mov   eax, ST_OK
    ret

bad_op:
    mov   cpu_err, ERR_OPCODE
    jmp   is_error
bad_reg:
    mov   cpu_err, ERR_REG
    jmp   is_error
bad_stack:
    mov   cpu_err, ERR_STACK
    jmp   is_error
bad_pc:
    mov   cpu_err, ERR_PC
is_error:
    mov   eax, ST_ERROR
    ret

; ---------------------------------------------------------------------
; 解碼 ROM：Opcode 00h–1Fh 各一筆（FFh HALT 在上面先處理）
; ---------------------------------------------------------------------
    ALIGN 4
decodeRom OPINFO <bad_op,   0,       0>                     ; 00h（無效）
    OPINFO <do_movi,  0,       C_RD>                        ; 01h MOVI Rd, imm
    OPINFO <do_alu,   ALU_Add, C_RD or C_RS or C_WB>        ; 02h ADD  Rd, Rs
    OPINFO <do_alu,   ALU_Sub, C_RD or C_RS or C_WB>        ; 03h SUB  Rd, Rs
    OPINFO <do_load,  0,       C_RD>                        ; 04h LOAD Rd, [addr]
    OPINFO <do_store, 0,       C_RD>                        ; 05h STORE Rs, [addr]
    OPINFO <do_jnz,   0,       0>                           ; 06h JNZ  target
    OPINFO <do_out,   0,       C_RD>                        ; 07h OUT  Rs
    OPINFO <do_push,  0,       C_RD>                        ; 08h PUSH Rs
    OPINFO <do_pop,   0,       C_RD>                        ; 09h POP  Rd
    OPINFO <do_call,  0,       0>                           ; 0Ah CALL target
    OPINFO <do_ret,   0,       0>                           ; 0Bh RET
    OPINFO <do_mov,   0,       C_RD or C_RS>                ; 0Ch MOV  Rd, Rs
    OPINFO <do_ldr,   0,       C_RD or C_RS>                ; 0Dh LDR  Rd, [Rs]
    OPINFO <do_str,   0,       C_RD or C_RS>                ; 0Eh STR  Rs, [Rd]
    OPINFO <do_in,    0,       C_RD>                        ; 0Fh IN   Rd, port
    OPINFO <do_alu,   ALU_And, C_RD or C_RS or C_WB>        ; 10h AND  Rd, Rs
    OPINFO <do_alu,   ALU_Or,  C_RD or C_RS or C_WB>        ; 11h OR   Rd, Rs
    OPINFO <do_alu,   ALU_Xor, C_RD or C_RS or C_WB>        ; 12h XOR  Rd, Rs
    OPINFO <do_alu,   ALU_Sub, C_RD or C_RS>                ; 13h CMP  Rd, Rs  = 不寫回的 SUB
    OPINFO <do_alu,   ALU_Shl, C_RD or C_IMM or C_WB>       ; 14h SHL  Rd
    OPINFO <do_alu,   ALU_Shr, C_RD or C_IMM or C_WB>       ; 15h SHR  Rd
    OPINFO <do_alu,   ALU_Add, C_RD or C_IMM or C_WB>       ; 16h ADDI Rd, imm
    OPINFO <do_alu,   ALU_And, C_RD or C_IMM or C_WB>       ; 17h ANDI Rd, imm
    OPINFO <do_alu,   ALU_Sub, C_RD or C_IMM>               ; 18h CMPI Rd, imm
    OPINFO <do_jmp,   0,       0>                           ; 19h JMP  target
    OPINFO <do_jz,    0,       0>                           ; 1Ah JZ   target
    OPINFO <do_jc,    0,       0>                           ; 1Bh JC   target
    OPINFO <do_jnc,   0,       0>                           ; 1Ch JNC  target
    OPINFO <do_ei,    0,       0>                           ; 1Dh EI   target
    OPINFO <do_di,    0,       0>                           ; 1Eh DI
    OPINFO <do_iret,  0,       0>                           ; 1Fh IRET
CPU_Step ENDP

; ---------------------------------------------------------------------
; CPU_Run(maxSteps)：連續執行，直到 HALT / 錯誤 / 跑滿 maxSteps
; 回傳最後一次 CPU_Step 的結果；跑滿還沒停回傳 ST_OK（防止無窮迴圈）
; ---------------------------------------------------------------------
CPU_Run PROC USES ebx, maxSteps:DWORD
    mov   ebx, maxSteps
run_loop:
    test  ebx, ebx
    jz    run_limit
    INVOKE CPU_Step
    test  eax, eax
    jnz   run_done                  ; 1 = HALT、-1 = 錯誤
    dec   ebx
    jmp   run_loop
run_limit:
    mov   eax, ST_OK
run_done:
    ret
CPU_Run ENDP

END
