/* test_b.c — 組員 B 模組的驗收測試（組員自我測試、組長整合時都會跑）
 * T1 Memory.asm、T2 IO.asm、T3 ALU.asm、T4 loader.c、T5 disasm.c，以及 cdecl 暫存器保存。
 * v2 加的部分標 T2+（鍵盤、亂數）、T3+（AND/OR/XOR/SHL/SHR 與 C 旗標）、T5+（新指令反組譯）。 */
#include <string.h>
#include "minipc.h"
#include "check.h"

static void test_t1_memory(void) {
    static const unsigned char prog[] = { 0x01,0x00,0x05,  0x02,0x00,0x01,  0xFF,0x00,0x00 };
    unsigned char dummy[3] = { 0 };
    int a;

    printf("[T1] Memory.asm\n");
    WriteRAM(0x10, 8);
    CHECK(ReadRAM(0x10) == 8);                     /* 寫進去讀得回來 */
    WriteRAM(0xFF, 0xAB);
    CHECK(ReadRAM(0xFF) == 0xAB);                  /* 最後一格 */
    WriteRAM(0x1FF, 0x1CD);
    CHECK(ReadRAM(0xFF) == 0xCD);                  /* 位址、值都只取低 8 bits */
    CHECK(ReadRAM(0x110) == 8);
    MEM_Reset();
    for (a = 0; a < RAM_SIZE && ReadRAM(a) == 0; a++) ;
    CHECK(a == RAM_SIZE);                          /* MEM_Reset 全部清 0 */

    CHECK(ROM_Load(prog, 3) == 0);
    CHECK(ROM_Count() == 3);
    CHECK(Fetch(0) == 0x050001);                   /* (Byte2<<16)|(Byte1<<8)|Opcode */
    CHECK(Fetch(1) == 0x010002);
    CHECK(Fetch(2) == 0x0000FF);
    CHECK(Fetch(3) == -1);                         /* 超出已載入範圍 */
    CHECK(Fetch(-1) == -1);
    CHECK(ROM_Load(dummy, 257) == -1);             /* 太多條 */
    CHECK(ROM_Load(dummy, -1) == -1);              /* 負數（無號比較） */
    CHECK(ROM_Count() == 3);                       /* 失敗時不改 */
    MEM_Reset();
    CHECK(ROM_Count() == 3 && Fetch(0) == 0x050001);   /* MEM_Reset 不能清 ROM */
    CHECK(ROM_Load(prog, 0) == 0 && ROM_Count() == 0 && Fetch(0) == -1);
}

static void test_t2_io(void) {
    char b[16];
    int i;

    printf("[T2] IO.asm\n");
    IO_Reset();
    CHECK(IO_Count() == 0 && IO_Get(0) == -1);
    Output(3); Output(2); Output(1);
    CHECK(IO_Count() == 3);
    CHECK(IO_Get(0) == 3 && IO_Get(1) == 2 && IO_Get(2) == 1 && IO_Get(3) == -1);
    IO_Reset();
    CHECK(IO_Count() == 0);
    for (i = 0; i < 100; i++) Output(i + 256);     /* 超過 64 個不能寫爆 */
    CHECK(IO_Count() == OUT_MAX);
    CHECK(IO_Get(0) == 0 && IO_Get(63) == 63 && IO_Get(64) == -1);

    memset(b, 'x', sizeof b);
    IO_ToBinary(8, b);     CHECK(memcmp(b, "00001000", 9) == 0);
    memset(b, 'x', sizeof b);
    IO_ToBinary(0xA5, b);  CHECK(memcmp(b, "10100101", 9) == 0);
    memset(b, 'x', sizeof b);
    IO_ToBinary(0x1FF, b); CHECK(memcmp(b, "11111111", 9) == 0);
    CHECK(b[9] == 'x');                            /* 只能寫 9 個 byte */

    MEM_Reset();                                   /* VRAM_Row 透過 ReadRAM 讀 E0h–F3h */
    WriteRAM(0xE0, 0xF0); WriteRAM(0xE1, 0x0F);
    WriteRAM(0xF2, 0x80); WriteRAM(0xF3, 0x01);
    WriteRAM(0xF4, 0xFF);                          /* VRAM 外面，不能讀到 */
    CHECK(VRAM_Row(0) == 0xF00F);                  /* 左半邊在高 8 bits */
    CHECK(VRAM_Row(1) == 0);
    CHECK(VRAM_Row(9) == 0x8001);
    CHECK(VRAM_Row(10) == 0 && VRAM_Row(-1) == 0); /* 超出 0–9 回 0 */
}

static void test_t2_keyboard_random(void) {
    int i, first, period = 0, zero = 0;

    printf("[T2+] IO.asm keyboard + random\n");
    IO_Reset();
    CHECK(IO_KeyReady() == 0 && IO_ReadKey() == 0);
    IO_KeyPress(0);                                /* 0 不算按鍵 */
    CHECK(IO_KeyReady() == 0);
    IO_KeyPress(KEY_UP);
    CHECK(IO_KeyReady() == 1);
    CHECK(IO_ReadKey() == KEY_UP);
    CHECK(IO_KeyReady() == 0 && IO_ReadKey() == 0);   /* 讀走就清掉 */
    IO_KeyPress(KEY_LEFT); IO_KeyPress(0x141);     /* 後按的蓋掉先按的；只取低 8 bits */
    CHECK(IO_ReadKey() == 'A');
    IO_KeyPress(KEY_DOWN); IO_Reset();
    CHECK(IO_KeyReady() == 0);                     /* IO_Reset 清掉鍵盤 */

    CHECK(IO_Random() == 0x2D && IO_Random() == 0xAE && IO_Random() == 0x57 && IO_Random() == 0x93);
    IO_Reset();
    CHECK(IO_Random() == 0x2D);                    /* IO_Reset 重設種子 5Ah */
    first = IO_Random();
    for (i = 0; i < 300 && !period; i++) {
        int r = IO_Random();
        zero += r == 0;
        if (r == first) period = i + 1;
    }
    CHECK(period == 255 && zero == 0);             /* 最長週期：1–255 都出現，永遠不會是 0 */
}

static void test_t3_alu(void) {
    printf("[T3] ALU.asm\n");
    CHECK(ALU_Add(5, 3) == 8 && cpu_zf == 0);
    CHECK(alu_op == 0x02 && alu_x == 5 && alu_y == 3 && alu_r == 8);   /* 記錄上一次運算 */
    CHECK(ALU_Add(200, 100) == 44 && cpu_zf == 0); /* 只留低 8 bits */
    CHECK(ALU_Add(255, 1) == 0 && cpu_zf == 1);    /* 結果 0 → ZF = 1 */
    CHECK(ALU_Add(0x105, 0x203) == 8);             /* 輸入也只看低 8 bits */
    CHECK(ALU_Sub(3, 5) == 254 && cpu_zf == 0);    /* 借位繞回 */
    CHECK(alu_op == 0x03 && alu_x == 3 && alu_y == 5 && alu_r == 254);
    CHECK(ALU_Sub(7, 7) == 0 && cpu_zf == 1);
    CHECK(ALU_Sub(9, 1) == 8 && cpu_zf == 0);      /* ZF 要被清回 0 */
}

static void test_t3_logic_carry(void) {
    printf("[T3+] ALU.asm logic, shifts, carry flag\n");
    CHECK(ALU_Add(200, 100) == 44 && cpu_cf == 1); /* 進位 */
    CHECK(ALU_Add(5, 3) == 8 && cpu_cf == 0);
    CHECK(ALU_Sub(3, 5) == 254 && cpu_cf == 1);    /* 借位 = x < y */
    CHECK(ALU_Sub(5, 5) == 0 && cpu_cf == 0 && cpu_zf == 1);
    ALU_Add(255, 1);                               /* 先讓 C = 1 … */
    CHECK(ALU_And(0xF0, 0x3C) == 0x30 && cpu_cf == 0 && cpu_zf == 0);   /* … AND 要清掉 C */
    CHECK(alu_op == OP_AND && alu_x == 0xF0 && alu_y == 0x3C && alu_r == 0x30);
    CHECK(ALU_And(0x0F, 0xF0) == 0 && cpu_zf == 1);
    CHECK(ALU_Or(0x0F, 0xF0) == 0xFF && cpu_zf == 0 && alu_op == OP_OR);
    CHECK(ALU_Or(0, 0) == 0 && cpu_zf == 1);
    CHECK(ALU_Xor(0x5A, 0x5A) == 0 && cpu_zf == 1 && alu_op == OP_XOR);
    CHECK(ALU_Xor(0xFF, 0x0F) == 0xF0 && cpu_zf == 0 && cpu_cf == 0);
    CHECK(ALU_Shl(0x81, 0) == 0x02 && cpu_cf == 1 && alu_op == OP_SHL);  /* 移出的 bit 7 → C */
    CHECK(ALU_Shl(0x40, 0) == 0x80 && cpu_cf == 0);
    CHECK(ALU_Shl(0x80, 0) == 0 && cpu_cf == 1 && cpu_zf == 1);
    CHECK(ALU_Shr(0x81, 0) == 0x40 && cpu_cf == 1 && alu_op == OP_SHR);  /* 移出的 bit 0 → C */
    CHECK(ALU_Shr(0x02, 0) == 0x01 && cpu_cf == 0 && cpu_zf == 0);
    CHECK(ALU_Shr(0x101, 0) == 0 && cpu_cf == 1 && cpu_zf == 1);         /* 只看低 8 bits */
}

static int write_file(const char *path, int size) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return 0;
    for (i = 0; i < size; i++) fputc(i % 3 == 0 ? 0x01 : i & 0xFF, f);
    fclose(f);
    return 1;
}

static void test_t4_loader(void) {
    static unsigned char buf[ROM_MAX * 3];
    static const char *P = "build/t4_test.bin";

    printf("[T4] loader.c\n");
    CHECK(write_file(P, 6) && load_bin(P, buf) == 2);
    CHECK(buf[0] == 0x01 && buf[1] == 1 && buf[2] == 2 && buf[5] == 5);
    CHECK(write_file(P, 768) && load_bin(P, buf) == 256);   /* 剛好 256 條 */
    CHECK(write_file(P, 769) && load_bin(P, buf) == -1);    /* 太大 */
    CHECK(write_file(P, 4) && load_bin(P, buf) == -1);      /* 不是 3 的倍數 */
    CHECK(write_file(P, 0) && load_bin(P, buf) == -1);      /* 空檔 */
    remove(P);
    CHECK(load_bin(P, buf) == -1);                          /* 檔案不存在 */
}

static void test_t5_disasm(void) {
    static const struct { unsigned ir; const char *text; } cases[] = {
        { 0x050001, "MOVI R0, 5" },     { 0xFF0301, "MOVI R3, 255" },
        { 0x010002, "ADD R0, R1" },     { 0x010003, "SUB R0, R1" },
        { 0x100204, "LOAD R2, [10h]" }, { 0xE00005, "STORE R0, [E0h]" },
        { 0x000206, "JNZ 02h" },        { 0x000207, "OUT R2" },
        { 0x000108, "PUSH R1" },        { 0x000209, "POP R2" },
        { 0x00050A, "CALL 05h" },       { 0x00000B, "RET" },
        { 0x0000FF, "HALT" },           { 0x000020, "??? (20h)" },
        { 0x000000, "??? (00h)" },      { 0x0000FE, "??? (FEh)" },
        /* T5+：v2 新指令 */
        { 0x02010C, "MOV R1, R2" },     { 0x03000D, "LDR R0, [R3]" },
        { 0x01020E, "STR R2, [R1]" },   { 0x01030F, "IN R3, 1" },
        { 0x010010, "AND R0, R1" },     { 0x010011, "OR R0, R1" },
        { 0x010012, "XOR R0, R1" },     { 0x010013, "CMP R0, R1" },
        { 0x000214, "SHL R2" },         { 0x000315, "SHR R3" },
        { 0xFF0016, "ADDI R0, 255" },   { 0x0F0117, "ANDI R1, 15" },
        { 0xA00218, "CMPI R2, 160" },   { 0x000D19, "JMP 0Dh" },
        { 0x00071A, "JZ 07h" },         { 0x00FF1B, "JC FFh" },
        { 0x00101C, "JNC 10h" },        { 0x00131D, "EI 13h" },
        { 0x00001E, "DI" },             { 0x00001F, "IRET" },
    };
    char b[32];
    int i;

    printf("[T5] disasm.c\n");
    for (i = 0; i < (int)(sizeof cases / sizeof cases[0]); i++) {
        disasm(cases[i].ir, b, sizeof b);
        CHECK(strcmp(b, cases[i].text) == 0);
        if (strcmp(b, cases[i].text) != 0) printf("        got \"%s\", expected \"%s\"\n", b, cases[i].text);
    }
    memset(b, 'x', sizeof b);
    disasm(0x100204, b, 5);                        /* 緩衝區太小：最多寫 5 個 byte */
    CHECK(strlen(b) == 4 && b[5] == 'x');
}

static void test_calling_convention(void) {
    static const unsigned char prog[] = { 0xFF,0,0 };
    char b[16];
    printf("[T1-T3] cdecl: EBX/ESI/EDI must be preserved\n");
    CHECK(preserves(MEM_Reset, 0, 0));
    CHECK(preserves(ROM_Load, (int)prog, 1));
    CHECK(preserves(ROM_Count, 0, 0) && preserves(Fetch, 0, 0));
    CHECK(preserves(ReadRAM, 1, 0) && preserves(WriteRAM, 1, 2));
    CHECK(preserves(IO_Reset, 0, 0) && preserves(Output, 1, 0));
    CHECK(preserves(IO_Count, 0, 0) && preserves(IO_Get, 0, 0));
    CHECK(preserves(IO_ToBinary, 5, (int)b) && preserves(VRAM_Row, 3, 0));
    CHECK(preserves(ALU_Add, 1, 2) && preserves(ALU_Sub, 1, 2));
    CHECK(preserves(IO_KeyPress, 1, 0) && preserves(IO_KeyReady, 0, 0));
    CHECK(preserves(IO_ReadKey, 0, 0) && preserves(IO_Random, 0, 0));
    CHECK(preserves(ALU_And, 1, 2) && preserves(ALU_Or, 1, 2) && preserves(ALU_Xor, 1, 2));
    CHECK(preserves(ALU_Shl, 1, 0) && preserves(ALU_Shr, 1, 0));
}

int main(void) {
    test_t1_memory();
    test_t2_io();
    test_t2_keyboard_random();
    test_t3_alu();
    test_t3_logic_carry();
    test_t4_loader();
    test_t5_disasm();
    test_calling_convention();
    return report("test_b");
}
