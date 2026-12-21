; =====================================================================
; ALU.asm  —  組員 B：8-bit 運算單元
; 【暫代版】組員交回自己的版本後，用 integrate.py 自動替換。
; 每個運算都直接用 x86 的 8-bit 指令（AL、DL）做，做完「緊接著」用 SETZ / SETC
; 把 x86 EFLAGS 的 ZF / CF 存成 MiniPC 的 Z / C 旗標 —— x86 的 ALU 就是我們的 ALU。
; =====================================================================
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc

.data
alu_op  BYTE 0      ; 上一次運算的 Opcode（OP_ADD / OP_SUB / OP_AND …；0 = 還沒有）
alu_x   BYTE 0      ; 運算元 x
alu_y   BYTE 0      ; 運算元 y
alu_r   BYTE 0      ; 結果

; ---------------------------------------------------------------------
; ALU_OP 巨集：產生一個 ALU 函式 name(x, y) → EAX = 8-bit 結果
;   insn = 做運算的那一條 x86 指令（結果留在 AL，同時設好 EFLAGS）
;   opc  = 記到 alu_op，監控畫面據此顯示 + - & | ^ << >>
; 七個函式的骨架完全一樣，用巨集寫一次就好（MASM 的 MACRO 會在組譯時展開）。
; ---------------------------------------------------------------------
ALU_OP MACRO name, insn, opc
name PROC x:DWORD, y:DWORD
    mov   eax, x
    mov   edx, y
    mov   alu_x, al
    mov   alu_y, dl
    insn
    setz  cpu_zf            ;; x86 ZF → MiniPC Z
    setc  cpu_cf            ;; x86 CF → MiniPC C（進位 / 借位 / 移出的位元）
    mov   alu_r, al         ;; MOV 不會動到旗標，所以 SETcc 之後再存結果也安全
    mov   alu_op, opc
    movzx eax, al
    ret
name ENDP
ENDM

.code
ALU_OP ALU_Add, <add al, dl>, OP_ADD    ; 200 + 100 = 44，C = 1（超過 255 的進位）
ALU_OP ALU_Sub, <sub al, dl>, OP_SUB    ; 3 - 5 = 254，C = 1（借位 = x < y）；CMP 也用它
ALU_OP ALU_And, <and al, dl>, OP_AND    ; x86 的 AND / OR / XOR 一律把 CF 清成 0
ALU_OP ALU_Or,  <or  al, dl>, OP_OR
ALU_OP ALU_Xor, <xor al, dl>, OP_XOR
ALU_OP ALU_Shl, <shl al, 1>,  OP_SHL    ; 左移 1 位，移出的 bit 7 → C（y 不使用）
ALU_OP ALU_Shr, <shr al, 1>,  OP_SHR    ; 右移 1 位，移出的 bit 0 → C（y 不使用）

END
