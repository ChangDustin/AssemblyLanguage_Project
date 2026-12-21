/* disasm.c — 反組譯器（組員 B，C 語言）
 * 【暫代版】組員交回自己的版本後，用 integrate.py 自動替換。
 * 機器碼 → 組合語言文字，給監控畫面的程式列表和 --run 追蹤表用。格式見 SPEC.md 第 3 節。
 */
#include <stdio.h>
#include "minipc.h"

/* 每個 Opcode 一個格式字串（跟 CPU.asm 的解碼 ROM 一樣用查表）；a = Byte1、b = Byte2，用不到的參數 printf 會忽略 */
static const char *const FMT[OP_LAST + 1] = {
    NULL,               "MOVI R%u, %u",     "ADD R%u, R%u",     "SUB R%u, R%u",
    "LOAD R%u, [%02Xh]", "STORE R%u, [%02Xh]", "JNZ %02Xh",      "OUT R%u",
    "PUSH R%u",         "POP R%u",          "CALL %02Xh",       "RET",
    "MOV R%u, R%u",     "LDR R%u, [R%u]",   "STR R%u, [R%u]",   "IN R%u, %u",
    "AND R%u, R%u",     "OR R%u, R%u",      "XOR R%u, R%u",     "CMP R%u, R%u",
    "SHL R%u",          "SHR R%u",          "ADDI R%u, %u",     "ANDI R%u, %u",
    "CMPI R%u, %u",     "JMP %02Xh",        "JZ %02Xh",         "JC %02Xh",
    "JNC %02Xh",        "EI %02Xh",         "DI",               "IRET",
};

void disasm(unsigned ir, char *out, int n) {
    unsigned op = ir & 0xFF, a = (ir >> 8) & 0xFF, b = (ir >> 16) & 0xFF;
    if (op == OP_HALT)                 snprintf(out, n, "HALT");
    else if (op >= 1 && op <= OP_LAST) snprintf(out, n, FMT[op], a, b);
    else                               snprintf(out, n, "??? (%02Xh)", op);
}
