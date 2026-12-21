; =====================================================================
; Memory.asm  —  組員 B：ROM 程式記憶體 / RAM 資料記憶體
; 【暫代版】組員交回自己的版本後，用 integrate.py 自動替換。
; =====================================================================
.386
.model flat, C
option casemap:none
INCLUDE Constants.inc

.data
rom       BYTE  ROM_MAX * INSTR_SIZE DUP(0)  ; 256 條 x 3 bytes
romCount  DWORD 0                            ; 已載入幾條指令
ram       BYTE  RAM_SIZE DUP(0)              ; 256 bytes

.code
; MEM_Reset()：RAM 全部清 0
MEM_Reset PROC USES edi
    mov   edi, OFFSET ram
    mov   ecx, RAM_SIZE
    xor   eax, eax
    rep   stosb                 ; 一次填滿 256 個 0
    ret
MEM_Reset ENDP

; ROM_Load(src, nInstr)：複製 nInstr*3 bytes 到 ROM；成功 0，太多回 -1
ROM_Load PROC USES esi edi, src:DWORD, nInstr:DWORD
    mov   ecx, nInstr
    cmp   ecx, ROM_MAX
    ja    load_bad              ; 無號比較：負數也會被擋下
    mov   romCount, ecx
    lea   ecx, [ecx + ecx*2]    ; bytes = nInstr * 3
    mov   esi, src
    mov   edi, OFFSET rom
    rep   movsb
    xor   eax, eax
    ret
load_bad:
    mov   eax, -1
    ret
ROM_Load ENDP

; ROM_Count()：已載入的指令數
ROM_Count PROC
    mov   eax, romCount
    ret
ROM_Count ENDP

; Fetch(pc)：EAX = (Byte2<<16)|(Byte1<<8)|Opcode；超出範圍回 -1
Fetch PROC pc:DWORD
    mov   ecx, pc
    cmp   ecx, romCount
    jae   fetch_bad
    lea   ecx, [ecx + ecx*2]    ; byte 位址 = pc * 3
    movzx eax, rom[ecx + 2]     ; Byte2
    shl   eax, 8
    mov   al, rom[ecx + 1]      ; Byte1
    shl   eax, 8
    mov   al, rom[ecx]          ; Byte0 = Opcode
    ret
fetch_bad:
    mov   eax, -1
    ret
Fetch ENDP

; ReadRAM(address)：EAX = RAM[address & 0FFh]
ReadRAM PROC address:DWORD
    mov   ecx, address
    and   ecx, 0FFh
    movzx eax, ram[ecx]
    ret
ReadRAM ENDP

; WriteRAM(address, val)：RAM[address & 0FFh] = val 的低 8 bits
WriteRAM PROC address:DWORD, val:DWORD
    mov   ecx, address
    and   ecx, 0FFh
    mov   eax, val
    mov   ram[ecx], al
    ret
WriteRAM ENDP

END
