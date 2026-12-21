/* test_fuzz.c — 黃金模型差分模糊測試（組員 A）
 *
 * 做法（業界驗證 CPU 的標準方法之一）：
 *   1. 依照 SPEC.md 用 C 獨立寫一顆「參考 CPU」（golden model），完全不看組合語言的寫法。
 *   2. 隨機產生大量程式（合法指令為主，也混入無效 Opcode / 暫存器、堆疊溢位、亂跳…），
 *      執行中隨機按鍵觸發中斷。
 *   3. 組合語言 CPU 和參考 CPU 跑同一個程式，每一步比對全部狀態：
 *      R0–R3、PC、IR、SP、Z、C、IE、中斷向量、週期數、錯誤碼、ALU 紀錄、輸出、鍵盤、RAM。
 *   兩邊是分開寫的，任何一邊語意寫錯（旗標、邊界、錯誤處理…）都會在這裡露出來。
 */
#include <string.h>
#include "minipc.h"
#include "check.h"

#define TARGET_STEPS 1000000            /* 總共比對 100 萬條指令 */

/* ======================= 參考 CPU（golden model） ======================= */
typedef struct {
    unsigned char r[4], sp, zf, cf, ie, ivec, intr, halted, err;
    unsigned pc, ir, cycles;
    unsigned char ram[RAM_SIZE], out[OUT_MAX], kbd, rng;
    int nout;
    unsigned char alu_op, alu_x, alu_y, alu_r;
    const unsigned char *rom;
    int nrom;
} Ref;

static void ref_reset(Ref *m, const unsigned char *rom, int n) {
    memset(m, 0, sizeof *m);
    m->sp = STACK_BASE;
    m->rng = RNG_SEED;
    m->rom = rom;
    m->nrom = n;
}

static unsigned char ref_alu(Ref *m, int op, unsigned x, unsigned y) {
    unsigned r = 0, c = 0;
    switch (op) {
    case OP_ADD: r = x + y; c = r > 0xFF; break;
    case OP_SUB: r = x - y; c = x < y;    break;   /* 借位 */
    case OP_AND: r = x & y; break;
    case OP_OR:  r = x | y; break;
    case OP_XOR: r = x ^ y; break;
    case OP_SHL: r = x << 1; c = x >> 7;  break;   /* 移出的 bit 7 */
    case OP_SHR: r = x >> 1; c = x & 1;   break;   /* 移出的 bit 0 */
    }
    r &= 0xFF;
    m->zf = r == 0;
    m->cf = (unsigned char)c;
    m->alu_op = (unsigned char)op; m->alu_x = (unsigned char)x; m->alu_y = (unsigned char)y; m->alu_r = (unsigned char)r;
    return (unsigned char)r;
}

static int ref_push(Ref *m, unsigned v) {
    if (m->sp <= STACK_LIMIT) return 0;
    m->ram[--m->sp] = (unsigned char)v;
    return 1;
}
static int ref_pop(Ref *m) { return m->sp >= STACK_BASE ? -1 : m->ram[m->sp++]; }

static int ref_random(Ref *m) {
    int lsb = m->rng & 1;
    m->rng >>= 1;
    if (lsb) m->rng ^= 0xB8;
    return m->rng;
}
static int ref_readkey(Ref *m) { int k = m->kbd; m->kbd = 0; return k; }
static int ref_fail(Ref *m, int e) { m->err = (unsigned char)e; return ST_ERROR; }

static int ref_step(Ref *m) {
    unsigned op, a, b;
    int v, rd, rs;
    m->intr = 0;
    if (m->err) return ST_ERROR;
    if (m->halted) return ST_HALTED;
    if (m->ie && m->kbd) {                                   /* 中斷：推入 PC、FLAGS，跳到向量 */
        if (m->pc >= ROM_MAX) return ref_fail(m, ERR_PC);
        if (m->sp < STACK_LIMIT + 2) return ref_fail(m, ERR_STACK);
        ref_push(m, m->pc);
        ref_push(m, m->cf << 1 | m->zf);
        m->ie = 0; m->pc = m->ivec; m->intr = 1;
        return ST_OK;
    }
    if (m->pc >= (unsigned)m->nrom) return ref_fail(m, ERR_PC);
    op = m->rom[m->pc * 3]; a = m->rom[m->pc * 3 + 1]; b = m->rom[m->pc * 3 + 2];
    m->ir = op | a << 8 | b << 16;
    m->cycles++;
    if (op == OP_HALT) { m->halted = 1; return ST_HALTED; }
    if (op == 0 || op > OP_LAST) return ref_fail(m, ERR_OPCODE);

    rd = !(op == OP_JNZ || op == OP_CALL || op == OP_RET || (op >= OP_JMP && op <= OP_IRET));
    rs = op == OP_ADD || op == OP_SUB || (op >= OP_MOV && op <= OP_STR) || (op >= OP_AND && op <= OP_CMP);
    if ((rd && a > 3) || (rs && b > 3)) return ref_fail(m, ERR_REG);

    switch (op) {
    case OP_MOVI:  m->r[a] = (unsigned char)b; break;
    case OP_MOV:   m->r[a] = m->r[b]; break;
    case OP_ADD: case OP_SUB: case OP_AND: case OP_OR: case OP_XOR:
                   m->r[a] = ref_alu(m, op, m->r[a], m->r[b]); break;
    case OP_CMP:   ref_alu(m, OP_SUB, m->r[a], m->r[b]); break;
    case OP_SHL: case OP_SHR:
                   m->r[a] = ref_alu(m, op, m->r[a], b); break;
    case OP_ADDI:  m->r[a] = ref_alu(m, OP_ADD, m->r[a], b); break;
    case OP_ANDI:  m->r[a] = ref_alu(m, OP_AND, m->r[a], b); break;
    case OP_CMPI:  ref_alu(m, OP_SUB, m->r[a], b); break;
    case OP_LOAD:  m->r[a] = m->ram[b]; break;
    case OP_STORE: m->ram[b] = m->r[a]; break;
    case OP_LDR:   m->r[a] = m->ram[m->r[b]]; break;
    case OP_STR:   m->ram[m->r[b]] = m->r[a]; break;
    case OP_IN:    m->r[a] = (unsigned char)(b == PORT_KBD ? ref_readkey(m) : b == PORT_RND ? ref_random(m) : 0); break;
    case OP_OUT:   if (m->nout < OUT_MAX) m->out[m->nout++] = m->r[a]; break;
    case OP_PUSH:  if (!ref_push(m, m->r[a])) return ref_fail(m, ERR_STACK); break;
    case OP_POP:   if ((v = ref_pop(m)) < 0) return ref_fail(m, ERR_STACK); m->r[a] = (unsigned char)v; break;
    case OP_JMP:   m->pc = a; return ST_OK;
    case OP_JZ:    if (m->zf)  { m->pc = a; return ST_OK; } break;
    case OP_JNZ:   if (!m->zf) { m->pc = a; return ST_OK; } break;
    case OP_JC:    if (m->cf)  { m->pc = a; return ST_OK; } break;
    case OP_JNC:   if (!m->cf) { m->pc = a; return ST_OK; } break;
    case OP_CALL:
        if (m->pc + 1 >= ROM_MAX) return ref_fail(m, ERR_PC);
        if (!ref_push(m, m->pc + 1)) return ref_fail(m, ERR_STACK);
        m->pc = a; return ST_OK;
    case OP_RET:   if ((v = ref_pop(m)) < 0) return ref_fail(m, ERR_STACK); m->pc = (unsigned)v; return ST_OK;
    case OP_EI:    m->ivec = (unsigned char)a; m->ie = 1; break;
    case OP_DI:    m->ie = 0; break;
    case OP_IRET:
        if (m->sp > STACK_BASE - 2) return ref_fail(m, ERR_STACK);
        v = ref_pop(m); m->zf = v & 1; m->cf = v >> 1 & 1;
        m->pc = (unsigned)ref_pop(m); m->ie = 1;
        return ST_OK;
    }
    m->pc++;
    return ST_OK;
}

/* ======================= 隨機程式產生器 ======================= */
static unsigned seed = 20261215;
static unsigned rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static unsigned chance(unsigned n) { return rnd() % n == 0; }

static void make_program(unsigned char *p, int n) {
    int i;
    for (i = 0; i < n; i++) {
        unsigned op = chance(40) ? rnd() & 0xFF : chance(60) ? OP_HALT : 1 + rnd() % OP_LAST;
        unsigned a = chance(30) ? rnd() & 0xFF : rnd() % 4;     /* 大多是合法暫存器 */
        unsigned b = chance(30) ? rnd() & 0xFF : rnd() % 4;
        if (op == OP_JNZ || op == OP_CALL || (op >= OP_JMP && op <= OP_EI))
            a = chance(20) ? rnd() & 0xFF : rnd() % n;          /* 跳躍目標：大多在程式裡 */
        if (op == OP_MOVI || op == OP_ADDI || op == OP_ANDI || op == OP_CMPI || op == OP_LOAD || op == OP_STORE)
            b = chance(4) ? 0xC0 + rnd() % 0x40 : rnd() & 0xFF; /* 常數 / 位址：常常打到堆疊和 VRAM */
        if (op == OP_IN) b = rnd() % 3;                         /* port 0 鍵盤、1 亂數、2 沒接 */
        p[i * 3] = (unsigned char)op; p[i * 3 + 1] = (unsigned char)a; p[i * 3 + 2] = (unsigned char)b;
    }
    if (chance(3)) { p[0] = OP_EI; p[1] = (unsigned char)(rnd() % n); p[2] = 0; }   /* 常常一開始就開中斷 */
}

/* ======================= 比對 ======================= */
static unsigned long steps, programs, interrupts, errors_seen;

static int compare(const Ref *m, int st_asm, int st_ref, int full_ram) {
    const char *what = NULL;
    int i;
    if (st_asm != st_ref) what = "CPU_Step return value";
    else if (memcmp(cpu_regs, m->r, 4)) what = "R0-R3";
    else if (cpu_pc != m->pc) what = "PC";
    else if (cpu_ir != m->ir) what = "IR";
    else if (cpu_cycles != m->cycles) what = "cycles";
    else if (cpu_sp != m->sp) what = "SP";
    else if (cpu_zf != m->zf || cpu_cf != m->cf) what = "flags Z/C";
    else if (cpu_ie != m->ie || cpu_ivec != m->ivec || cpu_intr != m->intr) what = "interrupt state";
    else if (cpu_halted != m->halted || cpu_err != m->err) what = "halted / error code";
    else if (alu_op != m->alu_op || alu_x != m->alu_x || alu_y != m->alu_y || alu_r != m->alu_r) what = "ALU record";
    else if (IO_Count() != m->nout || (m->nout && IO_Get(m->nout - 1) != m->out[m->nout - 1])) what = "output";
    else if (IO_KeyReady() != (m->kbd != 0)) what = "keyboard";
    else if (full_ram)
        for (i = 0; i < RAM_SIZE; i++)
            if (ReadRAM(i) != m->ram[i]) { what = "RAM"; break; }
    if (!what) return 1;
    printf("  MISMATCH in %s after %lu steps (program %lu)\n", what, steps, programs);
    printf("    asm: st=%d PC=%02X IR=%06X R=%u,%u,%u,%u SP=%02X Z=%u C=%u IE=%u err=%u\n", st_asm, cpu_pc, cpu_ir,
           cpu_regs[0], cpu_regs[1], cpu_regs[2], cpu_regs[3], cpu_sp, cpu_zf, cpu_cf, cpu_ie, cpu_err);
    printf("    ref: st=%d PC=%02X IR=%06X R=%u,%u,%u,%u SP=%02X Z=%u C=%u IE=%u err=%u\n", st_ref, m->pc, m->ir,
           m->r[0], m->r[1], m->r[2], m->r[3], m->sp, m->zf, m->cf, m->ie, m->err);
    return 0;
}

int main(void) {
    static unsigned char prog[ROM_MAX * 3];
    static Ref m;
    int ok = 1;
    while (ok && steps < TARGET_STEPS) {
        int n = chance(8) ? 1 + rnd() % ROM_MAX : 1 + rnd() % 48, k, st_asm = ST_OK, st_ref = ST_OK;
        make_program(prog, n);
        CPU_Reset(); MEM_Reset(); IO_Reset();
        ROM_Load(prog, n);
        ref_reset(&m, prog, n);
        programs++;
        for (k = 0; k < 2000 && ok && st_asm == ST_OK; k++) {
            if (chance(6)) {                                  /* 隨機按鍵 → 可能觸發中斷 */
                int key = (int)(rnd() & 0x1FF);              /* 也測「只取低 8 bits」與 0 不算按鍵 */
                IO_KeyPress(key);
                if (key & 0xFF) m.kbd = (unsigned char)key;
            }
            st_asm = CPU_Step();
            st_ref = ref_step(&m);
            steps++;
            interrupts += cpu_intr;
            ok = compare(&m, st_asm, st_ref, (k & 15) == 15);
        }
        if (ok) ok = compare(&m, st_asm, st_ref, 1);
        errors_seen += cpu_err != 0;
    }
    CHECK(ok);
    printf("fuzz: %lu random instructions in %lu programs (%lu interrupts, %lu error stops) vs golden model: %s\n",
           steps, programs, interrupts, errors_seen, ok ? "0 mismatches" : "MISMATCH");
    return report("test_fuzz");
}
