; =====================================================================
; IO.asm  —  組員 B：周邊裝置（輸出緩衝區、二進位字串、VRAM 顯示器、鍵盤控制器、亂數產生器）
; 【暫代版】組員交回自己的版本後，用 integrate.py 自動替換。
; =====================================================================
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc

.data
outBuf    BYTE  OUT_MAX DUP(0)
outCount  DWORD 0
kbdCode   BYTE  0                   ; 鍵盤資料暫存器：最近一次按鍵，0 = 沒有
rngState  BYTE  RNG_SEED            ; LFSR 目前的值（永遠不會是 0）

.code
; IO_Reset()：清空輸出、鍵盤，亂數回到初值（同一個程式每次重設後亂數序列都一樣，方便測試）
IO_Reset PROC
    mov   outCount, 0
    mov   kbdCode, 0
    mov   rngState, RNG_SEED
    ret
IO_Reset ENDP

; Output(val)：放進緩衝區；滿了（64 個）就丟掉
Output PROC val:DWORD
    mov   ecx, outCount
    cmp   ecx, OUT_MAX
    jae   out_full
    mov   eax, val
    mov   outBuf[ecx], al
    inc   outCount
out_full:
    ret
Output ENDP

; IO_Count()：目前輸出了幾個值
IO_Count PROC
    mov   eax, outCount
    ret
IO_Count ENDP

; IO_Get(idx)：第 idx 個輸出值；超出範圍回 -1
IO_Get PROC idx:DWORD
    mov   ecx, idx
    cmp   ecx, outCount
    jae   get_bad
    movzx eax, outBuf[ecx]
    ret
get_bad:
    mov   eax, -1
    ret
IO_Get ENDP

; IO_ToBinary(val, buf)：val 低 8 bits → "00001000" + 結尾 0
IO_ToBinary PROC USES edi, val:DWORD, buf:DWORD
    mov   edi, buf
    mov   edx, val
    mov   ecx, 8
bit_loop:
    shl   dl, 1                 ; 最高位元移進 CF
    mov   al, '0'
    adc   al, 0                 ; CF=1 → '1'，CF=0 → '0'
    stosb
    loop  bit_loop
    mov   BYTE PTR [edi], 0
    ret
IO_ToBinary ENDP

; VRAM_Row(row)：EAX = 第 row 列的 16 個像素（bit 15 = 最左邊）；row >= 10 回 0
; VRAM 在 RAM 裡，所以透過 ReadRAM 介面讀，不直接碰 Memory.asm 的陣列
VRAM_Row PROC USES ebx esi, row:DWORD
    xor   eax, eax
    mov   esi, row
    cmp   esi, VRAM_ROWS
    jae   row_done
    lea   esi, [esi*2 + VRAM_BASE]  ; 左半邊位址 = E0h + row*2
    INVOKE ReadRAM, esi
    mov   ebx, eax                  ; ReadRAM 會用掉 EAX/ECX/EDX，先存在 EBX
    shl   ebx, 8
    inc   esi                       ; 右半邊
    INVOKE ReadRAM, esi
    or    eax, ebx
row_done:
    ret
VRAM_Row ENDP

; ---------------------------------------------------------------------
; 鍵盤控制器：只有一個資料暫存器。按鍵進來就覆蓋，CPU 用 IN 讀走才清掉。
; 「有資料」這條線同時就是中斷請求線（IRQ）：ISR 一定要讀走按鍵，否則 IRET 後又會再進中斷。
; ---------------------------------------------------------------------
; IO_KeyPress(code)：監控介面把按鍵送進來（code 取低 8 bits；0 不算按鍵）
IO_KeyPress PROC code:DWORD
    mov   eax, code
    test  al, al
    jz    key_none
    mov   kbdCode, al
key_none:
    ret
IO_KeyPress ENDP

; IO_KeyReady()：有按鍵在等 → 1，沒有 → 0
IO_KeyReady PROC
    xor   eax, eax
    cmp   kbdCode, 0
    setne al                        ; 用 SETcc 把比較結果直接變成 0 / 1
    ret
IO_KeyReady ENDP

; IO_ReadKey()：回傳按鍵並清掉（沒按鍵 = 0）
IO_ReadKey PROC
    movzx eax, kbdCode
    mov   kbdCode, 0
    ret
IO_ReadKey ENDP

; ---------------------------------------------------------------------
; IO_Random()：8-bit Galois LFSR 走一步並回傳新值
;   右移 1 位；移出的 bit 是 1 就 XOR 0B8h（多項式 x^8 + x^6 + x^5 + x^4 + 1）
;   最長週期：1–255 每個值剛好出現一次才重複
; ---------------------------------------------------------------------
IO_Random PROC
    mov   al, rngState
    shr   al, 1                     ; 最低位元移進 CF
    jnc   rng_keep
    xor   al, 0B8h
rng_keep:
    mov   rngState, al
    movzx eax, al
    ret
IO_Random ENDP

END
