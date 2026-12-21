/* test_core.c — 整合測試：用企劃書的示範程式驗證所有 asm 模組（組員 A） */
#include <string.h>
#include "minipc.h"
#include "check.h"

static const unsigned char ADD_PROG[] = {      /* 企劃書第 4 頁：5 + 3 */
    0x01,0,5, 0x01,1,3, 0x02,0,1, 0x05,0,0x10, 0x04,2,0x10, 0x07,2,0, 0xFF,0,0 };
static const unsigned char LOOP_PROG[] = {     /* 倒數迴圈：輸出 3, 2, 1 */
    0x01,0,3, 0x01,1,1, 0x07,0,0, 0x03,0,1, 0x06,2,0, 0xFF,0,0 };

static const unsigned char SUB_PROG[] = {     /* CALL / RET / PUSH / POP：R2 = R0 * R1 的副程式呼叫兩次 */
    0x01,0,3, 0x01,1,4, 0x0A,9,0, 0x07,2,0,          /* 00 MOVI R0,3  MOVI R1,4  CALL mul  OUT R2 */
    0x01,0,5, 0x01,1,6, 0x0A,9,0, 0x07,2,0, 0xFF,0,0,/* 04 MOVI R0,5  MOVI R1,6  CALL mul  OUT R2  HALT */
    0x08,1,0, 0x08,3,0, 0x01,2,0, 0x01,3,1,          /* 09 mul: PUSH R1  PUSH R3  MOVI R2,0  MOVI R3,1 */
    0x02,2,0, 0x03,1,3, 0x06,13,0,                   /* 0D loop: ADD R2,R0  SUB R1,R3  JNZ loop */
    0x09,3,0, 0x09,1,0, 0x0B,0,0 };                  /* 10 POP R3  POP R1  RET */

static void boot(const unsigned char *code, int n) {
    CPU_Reset(); MEM_Reset(); IO_Reset();
    CHECK(ROM_Load(code, n) == 0);
}

static void test_add_demo_table(void) {
    /* 每一步之後的 R0 R1 R2 RAM[10h]，逐列對照企劃書表格 */
    static const int expect[7][4] = { {5,0,0,0}, {5,3,0,0}, {8,3,0,0}, {8,3,0,8}, {8,3,8,8}, {8,3,8,8}, {8,3,8,8} };
    int i;
    boot(ADD_PROG, 7);
    for (i = 0; i < 7; i++) {
        CHECK(CPU_Step() == (i == 6 ? ST_HALTED : ST_OK));
        CHECK(cpu_regs[0] == expect[i][0] && cpu_regs[1] == expect[i][1] && cpu_regs[2] == expect[i][2]);
        CHECK(ReadRAM(0x10) == expect[i][3] && cpu_regs[3] == 0);
    }
    CHECK(cpu_pc == 6 && cpu_halted == 1 && cpu_zf == 0);
    CHECK(IO_Count() == 1 && IO_Get(0) == 8);
    CHECK(alu_op == 0x02 && alu_x == 5 && alu_y == 3 && alu_r == 8);
    CHECK(cpu_ir == 0xFF);
    CHECK(CPU_Step() == ST_HALTED && cpu_pc == 6);       /* HALT 後保留 PC、不再執行 */
}

static void test_countdown_loop(void) {
    boot(LOOP_PROG, 6);
    CHECK(CPU_Run(1000) == ST_HALTED);
    CHECK(IO_Count() == 3 && IO_Get(0) == 3 && IO_Get(1) == 2 && IO_Get(2) == 1);
    CHECK(cpu_regs[0] == 0 && cpu_zf == 1 && cpu_pc == 5);  /* 最後一次 JNZ 不成立 */
}

static void test_alu(void) {
    static const unsigned char keep_zf[] = { 0x01,0,7, 0x01,1,7, 0x03,0,1, 0x01,2,9, 0xFF,0,0 };
    CHECK(ALU_Add(200, 100) == 44 && cpu_zf == 0);      /* 只留低 8 bits */
    CHECK(ALU_Add(255, 1) == 0 && cpu_zf == 1);
    CHECK(ALU_Sub(3, 5) == 254 && cpu_zf == 0);         /* 借位繞回 */
    CHECK(ALU_Sub(7, 7) == 0 && cpu_zf == 1);
    boot(keep_zf, 5);
    CHECK(CPU_Run(100) == ST_HALTED);
    CHECK(cpu_zf == 1 && cpu_regs[2] == 9);              /* MOVI 不改 ZF */
}

static void test_errors(void) {
    static const unsigned char bad_op[] = { 0x20,0,0 }, op_zero[] = { 0x00,0,0 }, op_08[] = { 0xFE,0,0 };
    static const unsigned char bad_rd[] = { 0x01,4,1 }, bad_rs[] = { 0x02,0,7 }, no_halt[] = { 0x01,0,1 };
    static const unsigned char bad_jump[] = { 0x01,0,1, 0x06,9,0 };
    boot(bad_op, 1);
    CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_OPCODE && cpu_pc == 0);
    CHECK(CPU_Step() == ST_ERROR);                       /* 出錯後持續回報 */
    boot(op_zero, 1); CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_OPCODE);
    boot(op_08, 1);   CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_OPCODE);
    boot(bad_rd, 1);  CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_REG);
    boot(bad_rs, 1);  CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_REG);
    boot(no_halt, 1); CHECK(CPU_Step() == ST_OK && CPU_Step() == ST_ERROR && cpu_err == ERR_PC);
    boot(bad_jump, 2); CHECK(CPU_Run(10) == ST_ERROR && cpu_err == ERR_PC && cpu_pc == 9);
}

static void test_memory_io(void) {
    static const unsigned char two[] = { 0x01,0x02,0x03, 0xFF,0,0 };
    unsigned char dummy[3] = { 0 };
    char b[9];
    int i;
    MEM_Reset();
    WriteRAM(0x1FF, 0x1AB);
    CHECK(ReadRAM(0xFF) == 0xAB);                        /* 位址、值都只取低 8 bits */
    MEM_Reset();
    CHECK(ReadRAM(0xFF) == 0);
    CHECK(ROM_Load(dummy, 257) == -1 && ROM_Load(dummy, -1) == -1);
    CHECK(ROM_Load(two, 2) == 0 && ROM_Count() == 2);
    CHECK(Fetch(0) == 0x030201 && Fetch(1) == 0xFF && Fetch(2) == -1);
    IO_Reset();
    CHECK(IO_Count() == 0 && IO_Get(0) == -1);
    for (i = 0; i < 70; i++) Output(i + 256);
    CHECK(IO_Count() == OUT_MAX && IO_Get(0) == 0 && IO_Get(63) == 63);
    IO_ToBinary(8, b);     CHECK(strcmp(b, "00001000") == 0);
    IO_ToBinary(0x1A5, b); CHECK(strcmp(b, "10100101") == 0);
}

static void test_reset_and_rerun(void) {
    boot(ADD_PROG, 7);
    CPU_Run(100);
    CPU_Reset(); MEM_Reset(); IO_Reset();
    CHECK(!cpu_regs[0] && !cpu_regs[1] && !cpu_regs[2] && !cpu_regs[3]);
    CHECK(cpu_pc == 0 && cpu_zf == 0 && !cpu_halted && !cpu_err && alu_op == 0);
    CHECK(ReadRAM(0x10) == 0 && IO_Count() == 0);
    CHECK(ROM_Count() == 7);                             /* ROM 保留，可直接重跑 */
    CHECK(CPU_Run(100) == ST_HALTED && IO_Get(0) == 8);
}

static void test_stack(void) {
    static const unsigned char lifo[] = { 0x01,0,1, 0x01,1,2, 0x08,0,0, 0x08,1,0, 0x09,2,0, 0x09,3,0, 0xFF,0,0 };
    static const unsigned char pop_empty[] = { 0x09,0,0 }, ret_empty[] = { 0x0B,0,0 }, bad_push[] = { 0x08,4,0 };
    static const unsigned char zf_keep[] = { 0x01,0,1, 0x03,0,0, 0x08,0,0, 0x09,1,0, 0x0A,6,0, 0xFF,0,0, 0x0B,0,0 };
    static const unsigned char overflow[] = { 0x01,0,33, 0x01,1,1, 0x08,0,0, 0x03,0,1, 0x06,2,0, 0xFF,0,0 };
    static unsigned char last[ROM_MAX * 3];
    int i;

    boot(SUB_PROG, 19);                                  /* 副程式呼叫兩次：3*4、5*6 */
    CHECK(CPU_Run(1000) == ST_HALTED);
    CHECK(IO_Count() == 2 && IO_Get(0) == 12 && IO_Get(1) == 30);
    CHECK(cpu_regs[0] == 5 && cpu_regs[1] == 6 && cpu_regs[3] == 0);   /* R1、R3 被 PUSH/POP 保存 */
    CHECK(cpu_sp == STACK_BASE && cpu_pc == 8);         /* 堆疊回到空的 */

    boot(lifo, 7);                                       /* 後進先出 */
    CHECK(CPU_Run(100) == ST_HALTED);
    CHECK(cpu_regs[2] == 2 && cpu_regs[3] == 1 && cpu_sp == STACK_BASE);
    CHECK(ReadRAM(0xDF) == 1 && ReadRAM(0xDE) == 2);    /* 往下長 */

    boot(SUB_PROG, 19);                                  /* CALL 推入返回位址、不改 ZF */
    for (i = 0; i < 3; i++) CPU_Step();
    CHECK(cpu_pc == 9 && cpu_sp == 0xDF && ReadRAM(0xDF) == 3 && cpu_zf == 0);
    CPU_Reset();                                         /* 堆疊不是空的時候 Reset 也要清空 */
    CHECK(cpu_sp == STACK_BASE && cpu_cycles == 0);

    boot(zf_keep, 7);                                    /* ZF = 1 時 PUSH/POP/CALL/RET 都不能改 ZF */
    CHECK(CPU_Run(100) == ST_HALTED && cpu_zf == 1 && cpu_pc == 5 && cpu_sp == STACK_BASE);

    boot(pop_empty, 1); CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_STACK && cpu_pc == 0 && cpu_sp == STACK_BASE);
    boot(ret_empty, 1); CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_STACK && cpu_pc == 0 && cpu_sp == STACK_BASE);
    boot(bad_push, 1);  CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_REG);
    boot(overflow, 6);                                   /* 第 33 次 PUSH 溢位 */
    CHECK(CPU_Run(1000) == ST_ERROR && cpu_err == ERR_STACK && cpu_sp == STACK_LIMIT && cpu_pc == 2);
    CHECK(ReadRAM(0xBF) == 0 && ReadRAM(0xC0) == 2 && cpu_regs[0] == 1);   /* 第 32 次推入 2 在 C0h；沒有寫到堆疊外面 */

    for (i = 0; i < ROM_MAX; i++) { last[i * 3] = 0x0A; last[i * 3 + 1] = 0; last[i * 3 + 2] = 0; }
    boot(last, ROM_MAX);                                 /* 第 255 條 CALL：返回位址放不進 8 bits */
    cpu_pc = 255;
    CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_PC && cpu_pc == 255 && cpu_sp == STACK_BASE && ReadRAM(0xDF) == 0);
}

static void test_cycles(void) {
    static const unsigned char bad_op[] = { 0x20,0,0 }, no_halt[] = { 0x01,0,1 };
    boot(ADD_PROG, 7);
    CHECK(CPU_Run(100) == ST_HALTED && cpu_cycles == 7);
    CHECK(CPU_Step() == ST_HALTED && cpu_cycles == 7);  /* HALT 後不再計數 */
    boot(LOOP_PROG, 6);
    CHECK(CPU_Run(100) == ST_HALTED && cpu_cycles == 12);
    boot(bad_op, 1);                                     /* 無效 Opcode：Fetch 成功，算 1 個週期 */
    CHECK(CPU_Step() == ST_ERROR && cpu_cycles == 1);
    boot(no_halt, 1);                                    /* PC 超出 ROM：Fetch 失敗，不算週期 */
    CHECK(CPU_Step() == ST_OK && CPU_Step() == ST_ERROR && cpu_err == ERR_PC && cpu_cycles == 1);
}

/* ---------- v2：新指令、中斷、展示程式 ---------- */
static void test_v2_data_and_flags(void) {
    static const unsigned char prog[] = {
        0x01,1,0x30, 0x01,2,0x5A, 0x0E,2,1, 0x0D,3,1,    /* 00 MOVI R1,30h  MOVI R2,5Ah  STR R2,[R1]  LDR R3,[R1] */
        0x0C,0,3, 0x17,0,0x0F, 0x13,0,2, 0x14,2,0,       /* 04 MOV R0,R3  ANDI R0,0Fh  CMP R0,R2  SHL R2 */
        0xFF,0,0 };
    static const unsigned char divide[] = {               /* 20 / 7 無條件進位：ADDI -7 有進位 (C = 1) 就再減 */
        0x01,0,20, 0x16,1,1, 0x16,0,0xF9, 0x1B,1,0, 0xFF,0,0 };   /* MOVI R0,20  loop: ADDI R1,1  ADDI R0,-7  JC loop */
    boot(prog, 9);
    CHECK(CPU_Run(100) == ST_HALTED);
    CHECK(ReadRAM(0x30) == 0x5A && cpu_regs[3] == 0x5A); /* 暫存器當指標 */
    CHECK(cpu_regs[0] == 0x0A);                           /* MOV、ANDI；CMP 不寫回 */
    CHECK(cpu_regs[2] == 0xB4 && cpu_cf == 0);            /* SHL：5Ah → B4h，移出的 bit 7 = 0 */
    boot(divide, 5);
    CHECK(CPU_Run(100) == ST_HALTED && cpu_regs[1] == 3 && cpu_regs[0] == 0xFF && cpu_cf == 0);
}

static void test_v2_interrupts(void) {
    static const unsigned char prog[] = {
        0x1D,4,0, 0x01,1,1, 0x16,1,0xFF, 0x19,3,0,       /* 00 EI isr  MOVI R1,1  ADDI R1,255 (Z = C = 1)  JMP 03h */
        0x0F,0,0, 0x18,0,0, 0x1F,0,0 };                  /* 04 isr: IN R0,0  CMPI R0,0 (Z = C = 0)  IRET */
    static const unsigned char iret_empty[] = { 0x1F,0,0 }, iret_one[] = { 0x08,0,0, 0x1F,0,0 };
    static const unsigned char full[] = {                 /* 推 31 個 byte 之後只剩 1 格，放不下 PC + FLAGS */
        0x01,1,31, 0x01,2,1, 0x08,0,0, 0x03,1,2, 0x06,2,0, 0x1D,0,0, 0x19,6,0 };
    static const unsigned char masked[] = { 0x1D,3,0, 0x1E,0,0, 0x19,2,0, 0xFF,0,0 };   /* EI 03h  DI  JMP 02h */
    int i;

    boot(prog, 7);
    for (i = 0; i < 4; i++) CPU_Step();                  /* EI、MOVI、ADDI、JMP：還沒按鍵，不會中斷 */
    CHECK(cpu_ie == 1 && cpu_ivec == 4 && cpu_pc == 3 && cpu_zf == 1 && cpu_cf == 1);
    IO_KeyPress(KEY_RIGHT);
    CHECK(CPU_Step() == ST_OK && cpu_intr == 1);         /* 進入中斷：不執行指令、不算週期 */
    CHECK(cpu_pc == 4 && cpu_ie == 0 && cpu_cycles == 4);
    CHECK(cpu_sp == 0xDE && ReadRAM(0xDF) == 3 && ReadRAM(0xDE) == 3);   /* 推入返回位址 03h、FLAGS = C<<1 | Z */
    CHECK(CPU_Step() == ST_OK && cpu_intr == 0 && cpu_regs[0] == KEY_RIGHT && !IO_KeyReady());
    IO_KeyPress(KEY_UP);                                 /* ISR 裡 IE = 0：不會巢狀中斷 */
    CHECK(CPU_Step() == ST_OK && cpu_intr == 0 && cpu_pc == 6 && cpu_zf == 0 && cpu_cf == 0);
    CHECK(CPU_Step() == ST_OK && cpu_pc == 3 && cpu_ie == 1 && cpu_sp == STACK_BASE);
    CHECK(cpu_zf == 1 && cpu_cf == 1);                   /* IRET 還原旗標 */
    CHECK(CPU_Step() == ST_OK && cpu_intr == 1 && cpu_pc == 4);   /* 還有按鍵在等：馬上再中斷 */

    boot(iret_empty, 1); CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_STACK && cpu_pc == 0);
    boot(iret_one, 2);   CPU_Step();
    CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_STACK && cpu_sp == 0xDF && cpu_pc == 1);   /* 不夠 2 byte：什麼都不改 */
    boot(full, 7);
    CHECK(CPU_Run(200) == ST_OK && cpu_sp == 0xC1 && cpu_ie == 1);
    IO_KeyPress('A');
    CHECK(CPU_Step() == ST_ERROR && cpu_err == ERR_STACK && cpu_sp == 0xC1 && cpu_pc == 6);
    boot(masked, 4);
    CPU_Step(); CPU_Step();                              /* EI、DI（EI 之後馬上就能中斷，所以 DI 之後才按） */
    IO_KeyPress(KEY_DOWN);
    CHECK(CPU_Run(50) == ST_OK && cpu_ie == 0 && cpu_pc == 2 && IO_KeyReady());   /* DI 之後按鍵只會等著 */
}

static int lit_pixels(void) {
    int a, v, n = 0;
    for (a = VRAM_BASE; a < VRAM_BASE + 2 * VRAM_ROWS; a++)
        for (v = ReadRAM(a); v; v &= v - 1) n++;
    return n;
}

/* snake.mpc 冒煙測試：一邊按方向鍵一邊跑約 100 萬條指令，不能出錯；
 * 每次停在延遲迴圈 (ADDI R1,-1) 時，畫面亮點數 = 蛇長 (3 + 分數) + 食物 1 格 */
static void test_snake_smoke(void) {
    static unsigned char bin[ROM_MAX * 3];
    static const int keys[] = { KEY_DOWN, KEY_LEFT, KEY_UP, KEY_RIGHT, KEY_UP, KEY_LEFT, KEY_DOWN, KEY_RIGHT };
    int n = load_bin("programs/snake.bin", bin), k, i, ok = 1, st = ST_OK;
    CHECK(n > 0);
    if (n <= 0) return;
    boot(bin, n);
    for (k = 0; k < 64 && st == ST_OK; k++) {
        IO_KeyPress(keys[k % 8]);
        for (i = 0; i < 15000 && st == ST_OK; i++) st = CPU_Step();
        while (st == ST_OK && cpu_ir != 0xFF0116) st = CPU_Step();
        if (st == ST_OK) ok &= lit_pixels() == 3 + ReadRAM(0x85) + 1;
    }
    CHECK(st != ST_ERROR && ok);
    printf("  snake smoke test: %u instructions, score %d, %s\n", cpu_cycles, ReadRAM(0x85),
           st == ST_HALTED ? "game over" : "still running");
}

static void test_calling_convention(void) {
    char b[9];
    boot(LOOP_PROG, 6);
    CHECK(preserves(CPU_Step, 0, 0) && preserves(CPU_Run, 100, 0) && preserves(CPU_Reset, 0, 0));
    CHECK(preserves(ALU_Add, 1, 2) && preserves(ALU_Sub, 1, 2));
    CHECK(preserves(MEM_Reset, 0, 0) && preserves(ROM_Load, (int)LOOP_PROG, 6) && preserves(Fetch, 0, 0));
    CHECK(preserves(ReadRAM, 1, 0) && preserves(WriteRAM, 1, 2) && preserves(ROM_Count, 0, 0));
    CHECK(preserves(IO_Reset, 0, 0) && preserves(Output, 1, 0) && preserves(IO_Count, 0, 0));
    CHECK(preserves(IO_Get, 0, 0) && preserves(IO_ToBinary, 5, (int)b));
}

int main(void) {
    test_add_demo_table();
    test_countdown_loop();
    test_alu();
    test_errors();
    test_memory_io();
    test_reset_and_rerun();
    test_stack();
    test_cycles();
    test_v2_data_and_flags();
    test_v2_interrupts();
    test_snake_smoke();
    test_calling_convention();
    return report("test_core");
}
