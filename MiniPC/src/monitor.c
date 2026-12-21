/* monitor.c — MiniPC-8 監控介面（C 語言，組員 A）
 * 負責：載入程式、開機自我測試、畫出實體電腦風格的面板（LED 暫存器、匯流排燈、ROM / RAM、CRT 螢幕、7 段顯示器），
 * 以及 Step、Run、中斷點、速度控制。
 * 真正的 CPU、記憶體、I/O 都在 .asm 模組裡，這裡只透過 minipc.h 的介面呼叫。
 *
 * 用法：minipc.exe [program.bin]        互動模式（不給檔案就載入 programs\ 裡的第一個程式）
 *       minipc.exe --run program.bin    不互動，印出逐步追蹤表（報告 / 測試用）
 *       minipc.exe --bench              效能測試：組合語言寫的 CPU 每秒能跑幾條指令
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <conio.h>
#include <windows.h>
#include "minipc.h"

/* 找不到 programs\*.bin 時的備用程式：企劃書第 4 頁的 ADD 範例 */
static const unsigned char DEMO_ADD[] = {
    0x01,0x00,0x05,  0x01,0x01,0x03,  0x02,0x00,0x01,  0x05,0x00,0x10,
    0x04,0x02,0x10,  0x07,0x02,0x00,  0xFF,0x00,0x00 };

static const char *ERR_TEXT[] = { "", "invalid opcode", "invalid register", "PC out of ROM", "stack overflow/underflow" };
/* Run 的速度，[+] 往右變快：正數 = 每步間隔 ms；負數 = 加速模式，每秒幾條指令（每個畫面跑一批，約 30 fps） */
static const int SPEED_MS[] = { 1000, 500, 250, 150, 60, 20, 0, -5000, -20000, -100000 };
#define FPS 30
#define NSPEED ((int)(sizeof SPEED_MS / sizeof SPEED_MS[0]))

static unsigned char filebuf[ROM_MAX * 3];
static unsigned char prev_ram[RAM_SIZE];      /* 上一步之前的 RAM：標出被寫入的格子 */
static unsigned char bp[ROM_MAX];             /* 中斷點 */
static struct { int valid; unsigned pc, cycles; unsigned char regs[4], zf, cf, ie, sp; } pre;   /* 上一步之前的 CPU 狀態 */
static char progs[32][MAX_PATH], prog_dir[MAX_PATH], prog_name[MAX_PATH], msg[200];
static int nprogs, cur_prog = -1, cursor = -1, speed = 3, running;

#ifdef MINIPC_EMBED
#include "programs_embedded.h"            /* make_exe.bat：programs\*.bin 編進 exe，單一檔案就能跑 */
#endif
static int embedded;                      /* progs[] 是 exe 內建的程式，不是檔案 */

static const char *err_text(void) { return ERR_TEXT[cpu_err <= ERR_STACK ? cpu_err : 0]; }

/* ---------- 載入程式（載入 load_bin、反組譯 disasm 在組員 B 的 loader.c / disasm.c） ---------- */
static void system_reset(void) {              /* 企劃書：重設時暫存器、PC、ZF、RAM 清零（ROM 保留） */
    CPU_Reset(); MEM_Reset(); IO_Reset();
    memset(prev_ram, 0, sizeof prev_ram);
    pre.valid = 0;
    cursor = -1;
}

static void load_program(const unsigned char *code, int n, const char *name) {
    ROM_Load(code, n);
    snprintf(prog_name, sizeof prog_name, "%s", name);
    memset(bp, 0, sizeof bp);
    system_reset();
}

static int load_file(const char *path) {
    const char *base = path, *p;
    int n = load_bin(path, filebuf);
    if (n < 0) {
        snprintf(msg, sizeof msg, "Cannot load %.60s (needs 3*N bytes, N = 1..256)", path);   /* 訊息要塞進一行 */
        return -1;
    }
    for (p = path; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
    load_program(filebuf, n, base);
    cur_prog = -1;
    return n;
}

static int by_name(const void *a, const void *b) { return _stricmp((const char *)a, (const char *)b); }

static void find_programs(void) {             /* programs\*.bin 依檔名排序，數字鍵 1-9、0 切換（最多 10 個） */
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("programs\\*.bin", &fd);
    char pat[MAX_PATH + 8], *p;
    snprintf(prog_dir, sizeof prog_dir, "programs\\");
    if (h == INVALID_HANDLE_VALUE) {          /* 不在專案資料夾執行（例如直接點兩下 exe）：改找 exe 旁的 ..\programs */
        DWORD r = GetModuleFileNameA(NULL, prog_dir, MAX_PATH - 16);
        if (r == 0 || r >= MAX_PATH - 16 || !(p = strrchr(prog_dir, '\\'))) h = INVALID_HANDLE_VALUE;   /* 路徑太長被截斷就放棄 */
        else {
            snprintf(p + 1, 16, "..\\programs\\");
            snprintf(pat, sizeof pat, "%s*.bin", prog_dir);
            h = FindFirstFileA(pat, &fd);
        }
        if (h == INVALID_HANDLE_VALUE) {
#ifdef MINIPC_EMBED
            for (nprogs = 0; nprogs < NEMBEDDED && nprogs < 10; nprogs++)
                snprintf(progs[nprogs], MAX_PATH, "%s", EMBEDDED[nprogs].name);
            embedded = 1;
#endif
            return;
        }
    }
    do {
        if (nprogs < 32) snprintf(progs[nprogs++], MAX_PATH, "%s", fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    qsort(progs, nprogs, sizeof progs[0], by_name);
    if (nprogs > 10) nprogs = 10;
}

static void load_index(int i) {
    char path[MAX_PATH * 2];
    int n;
    if (i >= nprogs) return;
#ifdef MINIPC_EMBED
    if (embedded) load_program(EMBEDDED[i].code, n = EMBEDDED[i].n, progs[i]);
    else
#endif
    {
        snprintf(path, sizeof path, "%s%s", prog_dir, progs[i]);
        if ((n = load_file(path)) < 0) return;
    }
    cur_prog = i;
    snprintf(msg, sizeof msg, "Loaded %.60s: %d instructions", progs[i], n);
}

/* ---------- 畫面：整頁先組進緩衝區再一次輸出，避免閃爍 ----------
 * 外觀模仿實體電腦：深灰機殼、紅色 LED 前面板、匯流排指示燈、綠色 CRT 螢幕、紅色 7 段顯示器。
 * 顏色都用 256 色碼，不受終端機配色主題（深色 / 淺色）影響。 */
#define W     118                     /* 畫面寬度，Windows Terminal 預設 120 x 30 放得下 */
#define EOL   "\x1b[K\n"              /* 用目前底色清到行尾，再換行 */
#define RESET "\x1b[0m"               /* 離開時把終端機還原 */
#define RST   "\x1b[0;38;5;252;48;5;235m"   /* 回到機殼面板的顏色 */
#define LINE  "\x1b[38;5;240m"        /* 分隔線 */
#define FRAME "\x1b[38;5;246m"        /* 機殼外框 */
#define DIM   "\x1b[38;5;244m"
#define ZERO  "\x1b[38;5;240m"        /* RAM 裡的 00：調暗，用到的格子才看得出來 */
#define RED   "\x1b[38;5;203m"
#define GRN   "\x1b[38;5;83m"
#define YEL   "\x1b[38;5;221m"
#define MAG   "\x1b[38;5;213m"
#define TTL   "\x1b[1;38;5;117m"      /* 面板上的標籤 */
#define BEZEL "\x1b[38;5;250m"        /* CRT 外殼 */
#define GLASS "\x1b[48;5;16m"         /* CRT、7 段顯示器的黑色玻璃 */
#define HL    "\x1b[38;5;16;48;5;44m"     /* 青底：目前 PC */
#define CHG   "\x1b[38;5;16;48;5;220m"    /* 黃底：上一步剛改變的值 */
#define SEL   "\x1b[38;5;231;48;5;25m"    /* 藍底：方向鍵選取的列 */
#define ERRB  "\x1b[38;5;231;48;5;160m"   /* 紅底：出錯的指令 */
#define KEY   "\x1b[1;38;5;16;48;5;252m"  /* 鍵帽 */
#define LARR  "\xE2\x86\x90"          /* ← */
#define RARR  "\xE2\x86\x92"          /* → */
#define DOT   "\xE2\x97\x8F"          /* ● */
#define HBAR  "\xE2\x94\x80"          /* ─ */
#define DBAR  "\xE2\x95\x90"          /* ═ */
#define VBAR  FRAME "\xE2\x95\x91" RST    /* ║ 機殼左右邊 */

static char scr[1 << 16];
static int len, lamp_test;            /* lamp_test：開機時所有燈全亮一次 */

static void put(const char *fmt, ...) {
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(scr + len, sizeof scr - len, fmt, ap);
    va_end(ap);
    if (n > 0) len += n;
    if (len > (int)sizeof scr - 1) len = (int)sizeof scr - 1;
}

static int vis_len(const char *s) {          /* 可見寬度：跳過 ESC[...] 控制碼，UTF-8 只數每個字的第一個 byte */
    int n = 0;
    for (; *s; s++) {
        if (*s == '\x1b') {
            if (s[1] == '[') for (s += 2; *s && (*s < 0x40 || *s > 0x7E); s++) ;
            if (!*s) break;
            continue;
        }
        n += ((unsigned char)*s & 0xC0) != 0x80;
    }
    return n;
}

static void cell(const char *style, int width, const char *fmt, ...) {   /* 固定寬度欄位，只有文字上色 */
    char t[160];
    va_list ap;
    int n;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    n = vis_len(t);
    put("%s%s" RST "%*s", style, t, n < width ? width - n : 0, "");
}

static int col_now(void) {                    /* 這一行目前畫到第幾欄 */
    int start = len;
    while (start > 0 && scr[start - 1] != '\n') start--;
    return vis_len(scr + start);
}

static void fill(const char *style, const char *ch, int to) {   /* 用 ch 畫到第 to 欄 */
    int col = col_now();
    for (put("%s", style); col < to; col++) put("%s", ch);
    put(RST);
}

static void row_end(void) {                   /* 補空白到右邊框，畫 ║ 再換行 */
    int col = col_now();
    put("%*s" VBAR EOL, col < W - 1 ? W - 1 - col : 0, "");
}

static void rule(const char *style, int n, ...) {   /* ╟── 標題 ──── 標題 ──╢：n 組（起始欄, 標題） */
    va_list ap;
    int col = 1, at;
    const char *t;
    put(FRAME "\xE2\x95\x9F");                 /* ╟ */
    va_start(ap, n);
    while (n--) {
        at = va_arg(ap, int);
        t = va_arg(ap, const char *);
        for (put(LINE); col < at; col++) put(HBAR);
        put(RST "%s %s " RST, style, t);
        col += vis_len(t) + 2;
    }
    va_end(ap);
    fill(LINE, HBAR, W - 1);
    put(FRAME "\xE2\x95\xA2" RST EOL);       /* ╢ */
}

static void led(int on, int lit, int dark) { put("\x1b[38;5;%dm" DOT, on || lamp_test ? lit : dark); }

static void leds(unsigned v, int nbits, int gap, int lit, int dark) {   /* 一排 LED，高位在左；gap：每顆之間空一格 */
    int i;
    for (i = nbits - 1; i >= 0; i--) {
        led((v >> i) & 1, lit, dark);
        if (i && gap) put(i % 4 ? " " : "  ");
    }
    put(RST);
}

static void lamp(int on, int lit, int dark, const char *label) {   /* 指示燈 + 標籤（只改前景色，底色不動） */
    led(on, lit, dark);
    put("%s %s  ", on || lamp_test ? "\x1b[38;5;231m" : DIM, label);
}

static void seg7(int v, int row) {            /* 3 位數 7 段顯示器的第 row 列（共 3 列）；v < 0 = 全暗，前面的 0 不亮 */
    static const unsigned char SEG[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };  /* bit 0-6 = 段 a-g */
    static const char CH[3][5] = { " __ ", "|__|", "|__|" };
    static const signed char BIT[3][4] = { { -1, 0, 0, -1 }, { 5, 6, 6, 1 }, { 4, 3, 3, 2 } };   /* 每個字元位置是哪一段 */
    static const int P[3] = { 100, 10, 1 };
    int d, c;
    put(GLASS " ");
    for (d = 0; d < 3; d++) {
        int s = v >= P[d] || (d == 2 && v >= 0) ? SEG[v / P[d] % 10] : 0;
        for (c = 0; c < 4; c++)
            if (BIT[row][c] < 0) put(" ");
            else put((s >> BIT[row][c]) & 1 || lamp_test ? "\x1b[1;38;5;196m%c" : "\x1b[22;38;5;52m%c", CH[row][c]);
        put(" ");
    }
    put(RST);
}

static const char *nib(unsigned v) {          /* 0000 0101：二進位中間空一格比較好讀 */
    static char s[10];
    char b[9];
    IO_ToBinary((int)v, b);
    snprintf(s, sizeof s, "%.4s %.4s", b, b + 4);
    return s;
}

static const char *status_text(void) {
    static char s[160];                       /* 顏色碼也佔空間 */
    if (cpu_err) snprintf(s, sizeof s, RED "ERROR: %s" RST, err_text());
    else if (cpu_halted) snprintf(s, sizeof s, GRN "HALTED" RST);
    else if (running) snprintf(s, sizeof s, YEL "RUNNING" RST DIM "  Esc/R pause  +/- speed  keys " RARR " KBD" RST);
    else snprintf(s, sizeof s, "READY");
    return s;
}

static const char *alu_sym(void) {           /* alu_op 記的是 ALU 函式：ADDI 也是 +，CMP / CMPI 也是 - */
    switch (alu_op) {
    case OP_ADD: return "+";  case OP_SUB: return "-";  case OP_AND: return "&";  case OP_OR: return "|";
    case OP_XOR: return "^";  case OP_SHL: return "<<"; case OP_SHR: return ">>";
    }
    return "";
}

static void jump_text(const char *flag, int value, int taken, unsigned target) {
    put("%s = %d " RARR " %s", flag, value, taken ? "jump taken: PC " LARR " " : "no jump");
    if (taken) put("%02Xh", target);
}

/* 用暫存器傳送語言（RTL）說明上一條指令做了什麼；a、b 是兩個運算元 byte */
static void explain(unsigned op, unsigned a, unsigned b) {
    unsigned addr = pre.regs[b & 3];          /* LDR / STR：位址在暫存器裡 */
    char y[8];
    switch (op) {
    case OP_MOVI: put("R%u " LARR " %u", a, b); break;
    case OP_MOV:  put("R%u " LARR " R%u = %u", a, b, cpu_regs[a]); break;
    case OP_ADD: case OP_SUB: case OP_AND: case OP_OR: case OP_XOR: case OP_CMP:
    case OP_SHL: case OP_SHR: case OP_ADDI: case OP_ANDI: case OP_CMPI:
        snprintf(y, sizeof y, op >= OP_ADDI ? "%u" : "R%u", b);
        if (op == OP_SHL || op == OP_SHR) put("R%u " LARR " R%u %s 1 = %u %s 1 = %u", a, a, alu_sym(), alu_x, alu_sym(), alu_r);
        else if (op == OP_CMP || op == OP_CMPI) put("compare R%u with %s:  %u - %u = %u (not stored)", a, y, alu_x, alu_y, alu_r);
        else put("R%u " LARR " R%u %s %s = %u %s %u = %u", a, a, alu_sym(), y, alu_x, alu_sym(), alu_y, alu_r);
        put(",   Z " LARR " %u   C " LARR " %u", cpu_zf, cpu_cf);
        if (cpu_cf) put(YEL " (%s)" RST, alu_op == OP_ADD ? "carry" : alu_op == OP_SUB ? "borrow" : "bit shifted out");
        break;
    case OP_LOAD: put("R%u " LARR " RAM[%02Xh] = %u", a, b, cpu_regs[a]); break;
    case OP_LDR:  put("R%u " LARR " RAM[R%u] = RAM[%02Xh] = %u", a, b, addr, cpu_regs[a]); break;
    case OP_STORE: case OP_STR:
        if (op == OP_STORE) { addr = b; put("RAM[%02Xh] " LARR " R%u = %u", b, a, pre.regs[a]); }
        else put("RAM[R%u] = RAM[%02Xh] " LARR " R%u = %u", b, addr, a, pre.regs[a]);
        if (addr >= VRAM_BASE && addr < VRAM_BASE + 2 * VRAM_ROWS) put(GRN "   (VRAM row %u: the screen changes)" RST, (addr - VRAM_BASE) / 2);
        break;
    case OP_IN:
        if (b == PORT_KBD) put("R%u " LARR " KEYBOARD port = %u   %s", a, cpu_regs[a],
                               cpu_regs[a] ? "(key read: the interrupt request clears)" : "(no key waiting)");
        else if (b == PORT_RND) put("R%u " LARR " RANDOM port = %u   (8-bit LFSR, x^8+x^6+x^5+x^4+1)", a, cpu_regs[a]);
        else put("R%u " LARR " port %u = 0   (nothing connected)", a, b);
        break;
    case OP_OUT:  put("OUTPUT " LARR " R%u = %u   (7-segment display)", a, pre.regs[a]); break;
    case OP_PUSH: put("SP " LARR " SP - 1 = %02Xh,   RAM[%02Xh] " LARR " R%u = %u", cpu_sp, cpu_sp, a, pre.regs[a]); break;
    case OP_POP:  put("R%u " LARR " RAM[%02Xh] = %u,   SP " LARR " SP + 1 = %02Xh", a, pre.sp, cpu_regs[a], cpu_sp); break;
    case OP_JMP:  put("jump: PC " LARR " %02Xh", a); break;
    case OP_JZ:   jump_text("Z", pre.zf, pre.zf, a); break;
    case OP_JNZ:  jump_text("Z", pre.zf, !pre.zf, a); break;
    case OP_JC:   jump_text("C", pre.cf, pre.cf, a); break;
    case OP_JNC:  jump_text("C", pre.cf, !pre.cf, a); break;
    case OP_CALL: put("push return address:  SP " LARR " %02Xh,  RAM[%02Xh] " LARR " %02Xh,   jump: PC " LARR " %02Xh",
                      cpu_sp, cpu_sp, pre.pc + 1, a); break;
    case OP_RET:  put("pop return address:  PC " LARR " RAM[%02Xh] = %02Xh,   SP " LARR " %02Xh", pre.sp, cpu_pc, cpu_sp); break;
    case OP_EI:   put("interrupts on: IE " LARR " 1, vector " LARR " %02Xh   (a key press now interrupts the program)", a); break;
    case OP_DI:   put("interrupts off: IE " LARR " 0   (key presses wait in the keyboard port)"); break;
    case OP_IRET: put("pop FLAGS (Z=%u C=%u), pop PC = %02Xh, IE " LARR " 1:  back to the interrupted program", cpu_zf, cpu_cf, cpu_pc); break;
    case OP_HALT: put("CPU halted (PC stays at %02Xh)", cpu_pc); break;
    }
}

#define TAG_F "\x1b[38;5;16;48;5;80m"
#define TAG_D "\x1b[38;5;16;48;5;177m"
#define TAG_E "\x1b[38;5;16;48;5;221m"
#define TAG_I "\x1b[38;5;231;48;5;160m"

static void datapath(int n) {                 /* 固定 2 行：FETCH / DECODE，然後 EXECUTE */
    unsigned ir = cpu_ir, op = ir & 0xFF, a = (ir >> 8) & 0xFF, b = ir >> 16;
    char t[24], mn[8];
    if (!pre.valid) {
        int next = Fetch(cpu_pc);
        disasm((unsigned)next, t, sizeof t);
        put(VBAR " " DIM "Press S: the CPU fetches ROM[PC] into IR, decodes the opcode, then executes it - one instruction per step." RST);
        row_end();
        put(VBAR " " DIM "Next instruction: PC %02Xh   %s" RST, cpu_pc, next < 0 ? "-" : t);
        row_end();
        return;
    }
    if (cpu_intr) {                           /* 這一步是中斷：沒有執行指令，硬體自動保存現場再跳到 ISR */
        put(VBAR " " TAG_I " INTERRUPT " RST "  keyboard IRQ with IE = 1: no instruction runs this step - the hardware saves the CPU state");
        row_end();
        put(VBAR " " TAG_E " EXECUTE " RST "  push PC %02Xh, push FLAGS %02Xh (Z=%u C=%u),   SP " LARR " %02Xh,   IE " LARR " 0,   PC " LARR " vector %02Xh",
            pre.pc, ReadRAM(cpu_sp), pre.zf, pre.cf, cpu_sp, cpu_pc);
        row_end();
        return;
    }
    if (cpu_cycles == pre.cycles) {           /* Fetch 失敗：PC 超出已載入的 ROM，週期數沒有增加 */
        put(VBAR " " TAG_F " FETCH " RST "  IR " LARR " ROM[%02Xh]   " RED "nothing there: the program has only %d instructions" RST, pre.pc, n);
        row_end();
        put(VBAR " " TAG_E " EXECUTE " RST "  " RED "ERROR: %s - CPU stopped" RST, err_text());
        row_end();
        return;
    }
    disasm(ir, t, sizeof t);
    snprintf(mn, sizeof mn, "%.*s", (int)strcspn(t, " "), t);
    put(VBAR " " TAG_F " FETCH " RST "  IR " LARR " ROM[%02Xh] = %02X %02X %02X     ", pre.pc, op, a, b);
    put(TAG_D " DECODE " RST "  opcode %02Xh " RARR " %-5s  operand1 = %02Xh   operand2 = %02Xh", op, mn, a, b);
    row_end();
    put(VBAR " " TAG_E " EXECUTE " RST "  ");
    if (cpu_err) put(RED "ERROR: %s - CPU stopped, PC stays at %02Xh" RST, err_text(), cpu_pc);
    else {
        explain(op, a, b);
        if (op != OP_HALT) put(DIM "     PC %02Xh " RARR " %02Xh" RST, pre.pc, cpu_pc);
    }
    row_end();
}

enum { B_FETCH = 1, B_ALU = 2, B_MEMR = 4, B_MEMW = 8, B_STACK = 16, B_IO = 32, B_JUMP = 64, B_IRQ = 128 };

static int bus(int *addr, int *data) {        /* 上一步用到哪些單元 / 匯流排（前面板指示燈）；沒存取記憶體時 addr = -1 */
    unsigned op = cpu_ir & 0xFF, a = (cpu_ir >> 8) & 0xFF, b = cpu_ir >> 16;
    *addr = *data = -1;
    if (!pre.valid) return 0;                                /* 還沒執行 */
    if (cpu_intr) { *addr = cpu_sp; *data = ReadRAM(cpu_sp); return B_IRQ | B_MEMW | B_STACK | B_JUMP; }
    if (cpu_cycles == pre.cycles) return 0;                  /* Fetch 失敗 */
    if (cpu_err) return B_FETCH;                             /* 解碼 / 執行時出錯：只完成了 Fetch */
    switch (op) {
    case OP_ADD: case OP_SUB: case OP_AND: case OP_OR: case OP_XOR: case OP_CMP:
    case OP_SHL: case OP_SHR: case OP_ADDI: case OP_ANDI: case OP_CMPI: return B_FETCH | B_ALU;
    case OP_LOAD:  *addr = b; *data = cpu_regs[a]; return B_FETCH | B_MEMR;
    case OP_STORE: *addr = b; *data = pre.regs[a]; return B_FETCH | B_MEMW;
    case OP_LDR:   *addr = pre.regs[b & 3]; *data = cpu_regs[a]; return B_FETCH | B_MEMR;
    case OP_STR:   *addr = pre.regs[b & 3]; *data = pre.regs[a]; return B_FETCH | B_MEMW;
    case OP_IN:    *addr = b; *data = cpu_regs[a]; return B_FETCH | B_IO;    /* I/O port 號碼也走位址匯流排 */
    case OP_OUT:   *data = pre.regs[a]; return B_FETCH | B_IO;
    case OP_JMP:   return B_FETCH | B_JUMP;
    case OP_JZ:    return B_FETCH | (pre.zf ? B_JUMP : 0);
    case OP_JNZ:   return B_FETCH | (pre.zf ? 0 : B_JUMP);
    case OP_JC:    return B_FETCH | (pre.cf ? B_JUMP : 0);
    case OP_JNC:   return B_FETCH | (pre.cf ? 0 : B_JUMP);
    case OP_PUSH:  *addr = cpu_sp; *data = pre.regs[a]; return B_FETCH | B_MEMW | B_STACK;
    case OP_POP:   *addr = pre.sp; *data = cpu_regs[a]; return B_FETCH | B_MEMR | B_STACK;
    case OP_CALL:  *addr = cpu_sp; *data = (int)pre.pc + 1; return B_FETCH | B_MEMW | B_STACK | B_JUMP;
    case OP_RET:   *addr = pre.sp; *data = (int)cpu_pc; return B_FETCH | B_MEMR | B_STACK | B_JUMP;
    case OP_IRET:  *addr = pre.sp + 1; *data = (int)cpu_pc; return B_FETCH | B_MEMR | B_STACK | B_JUMP;
    }
    return B_FETCH;
}

static void crt_row(int i, int last) {        /* 右欄第 i 列：CRT 外框、VRAM 像素、底座，最下面 7 段顯示器 */
    int c;
    if (i == 0 || i == VRAM_ROWS + 1) {       /* ╭────╮ / ╰─── ● ───╯（中間是綠色電源燈） */
        put(BEZEL "%s", i ? "\xE2\x95\xB0" : "\xE2\x95\xAD");
        for (c = 0; c < 32; c++) put(i && c == 15 ? GRN DOT BEZEL : HBAR);
        put("%s" RST, i ? "\xE2\x95\xAF" : "\xE2\x95\xAE");
    } else if (i <= VRAM_ROWS) {              /* VRAM 每列 2 bytes = 16 像素，bit 7 在最左邊 */
        int bits = VRAM_Row(i - 1);
        put(BEZEL "\xE2\x94\x82" GLASS);
        for (c = 15; c >= 0; c--)
            put((bits >> c) & 1 || lamp_test ? "\x1b[48;5;46m  " GLASS : "\x1b[38;5;238m\xC2\xB7 ");
        put(RST BEZEL "\xE2\x94\x82" RST);
    } else if (i == VRAM_ROWS + 2) {          /* 底座 */
        put("%11s" BEZEL "\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80"
            "\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80\xE2\x96\x80" RST, "");
    } else {                                  /* 7 段顯示器：最後一個 OUT 的值 */
        int r = i - VRAM_ROWS - 3;
        put(" ");
        seg7(last, r);
        if (r == 0) put("  " TTL "OUT PORT" RST);
        if (r == 1) put("  " DIM "last OUT value" RST);
        if (r == 2) put("  " DIM "%d output%s" RST, IO_Count(), IO_Count() == 1 ? "" : "s");
    }
}

static int console_size(void) {               /* 視窗 欄數 * 1000 + 列數；拿不到就是 0 */
    CONSOLE_SCREEN_BUFFER_INFO i;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &i)) return 0;
    return (i.srWindow.Right - i.srWindow.Left + 1) * 1000 + (i.srWindow.Bottom - i.srWindow.Top + 1);
}

static void render(void) {
    char t[24], spd[16], o[OUT_MAX * 5];
    int n = ROM_Count(), sel = cursor >= 0 ? cursor : (int)cpu_pc, first, i, c, k, addr, data;
    int f = bus(&addr, &data), last = IO_Count() ? IO_Get(IO_Count() - 1) : -1, win = console_size();
    unsigned op = cpu_ir & 0xFF;

    len = 0;
    put(RST "\x1b[H");

    /* 第 1 列（機殼上緣）：銘牌、程式、週期計數器、電源 / 執行 / 停機 / 錯誤燈 */
    put(FRAME "\xE2\x95\x94" DBAR "\x1b[1;38;5;16;48;5;214m MiniPC-8 " RST " 8-bit microcomputer " FRAME DBAR DBAR " " RST "%.24s ", prog_name);
    fill(FRAME, DBAR, W - 53);
    put(" CYCLES \x1b[38;5;214;48;5;16m %08u " RST FRAME " " DBAR DBAR " " RST, cpu_cycles);
    lamp(1, 46, 22, "PWR");
    lamp(running, 46, 22, "RUN");
    lamp(cpu_halted, 214, 94, "HALT");
    lamp(cpu_err != 0, 196, 52, "ERR");
    fill(FRAME, DBAR, W - 1);
    put(FRAME "\xE2\x95\x97" RST EOL);

    /* --- CPU 前面板：暫存器 LED / ALU（直式二進位）/ 控制單元 --- */
    rule(TTL, 4, 2, "REGISTERS", 33, "ALU", 58, "CONTROL UNIT", 86, DIM "CPU core: x86 MASM");
    for (i = 0; i < 4; i++) {
        put(VBAR " R%d  ", i);                /* 暫存器：8 顆 LED（亮 = 1）+ 16 / 10 進位 */
        leds(cpu_regs[i], 8, 1, 196, 52);
        put("  ");
        cell(pre.valid && cpu_regs[i] != pre.regs[i] ? CHG : "", 9, "%02Xh %3u", cpu_regs[i], cpu_regs[i]);
        put("  ");
        if (i == 3) {                         /* ALU 最後一列：旗標燈 Z、C，以及中斷允許 IE、中斷向量 */
            cell(pre.valid && cpu_zf != pre.zf ? CHG : "", 2, "Z");
            led(cpu_zf, 196, 52);
            put(RST "  ");
            cell(pre.valid && cpu_cf != pre.cf ? CHG : "", 2, "C");
            led(cpu_cf, 196, 52);
            put(RST "  ");
            cell(pre.valid && cpu_ie != pre.ie ? CHG : "", 3, "IE");
            led(cpu_ie, 46, 22);
            put(RST DIM "  vec %02Xh " RST, cpu_ivec);
        } else if (!alu_op) {
            cell(DIM, 24, "%s", i ? "" : "(no ALU operation yet)");
        } else {
            int shift = alu_op == OP_SHL || alu_op == OP_SHR;
            unsigned v = i == 0 ? alu_x : i == 1 ? (shift ? 1u : alu_y) : alu_r;
            cell(i == 2 && (f & B_ALU) ? CHG : "", 24, "%-2s %s %4u", i == 0 ? "" : i == 2 ? "=" : alu_sym(), nib(v), v);
        }
        if (i == 0) {                         /* 控制單元：PC / IR / SP 的 LED，最後一列是狀態 */
            put("PC  ");
            leds(cpu_pc, 8, 1, 196, 52);
            put("  %02Xh", cpu_pc);
        } else if (i == 1) {                  /* IR 三個 byte：opcode 用黃燈、運算元用紅燈 */
            put("IR  ");
            leds(op, 8, 0, 214, 94);
            put(" ");
            leds((cpu_ir >> 8) & 0xFF, 8, 0, 196, 52);
            put(" ");
            leds(cpu_ir >> 16, 8, 0, 196, 52);
            disasm(cpu_ir, t, sizeof t);
            if (cpu_cycles) put("  %02X %02X %02X  %s", op, (cpu_ir >> 8) & 0xFF, cpu_ir >> 16, t);
        } else if (i == 2) {
            put("SP  ");
            leds(cpu_sp, 8, 1, 196, 52);
            put("  %02Xh  " DIM "stack" RST, cpu_sp);
            for (c = cpu_sp, k = 0; c < STACK_BASE && k < 7; c++, k++) put(MAG " %02X" RST, ReadRAM(c));
            put(c < STACK_BASE ? " ..." : cpu_sp == STACK_BASE ? DIM " empty" RST : "");
        } else {
            put("STATUS  %s", status_text());
        }
        row_end();
    }

    /* --- 匯流排指示燈：上一步用到哪些單元，位址 / 資料匯流排上的值 --- */
    put(FRAME "\xE2\x95\x9F" LINE HBAR " " TTL "BUS" RST " ");
    lamp(f & B_FETCH, 46, 22, "FETCH");
    lamp(f & B_ALU, 46, 22, "ALU");
    lamp(f & B_MEMR, 46, 22, "MEM RD");
    lamp(f & B_MEMW, 46, 22, "MEM WR");
    lamp(f & B_STACK, 46, 22, "STACK");
    lamp(f & B_IO, 46, 22, "I/O");
    lamp(f & B_JUMP, 46, 22, "JUMP");
    lamp(f & B_IRQ, 196, 52, "IRQ");
    put(RST "ADDRESS ");
    leds(addr < 0 ? 0 : addr, 8, 0, 196, 52);
    put(addr < 0 ? DIM " -- " RST : " %02Xh", addr);
    put("   DATA ");
    leds(data < 0 ? 0 : data, 8, 0, 196, 52);
    put(data < 0 ? DIM " -- " RST " " : " %02Xh ", data);
    fill(LINE, HBAR, W - 1);
    put(FRAME "\xE2\x95\xA2" RST EOL);
    datapath(n);

    /* --- 下半部三欄：ROM 程式 | RAM 256 bytes | CRT 螢幕 + 7 段顯示器 --- */
    snprintf(o, sizeof o, "ROM  %d instr  " RST RED DOT RST " break", n);
    rule(TTL, 3, 2, o, 31, "RAM 256 bytes  " RST CHG "07" RST " written  " MAG "03" RST " stack  " GRN "FF" RST " VRAM",
         82, "CRT  16 x 10");
    first = sel - 7;
    if (first > n - 16) first = n - 16;
    if (first < 0) first = 0;
    for (i = 0; i < 16; i++) {
        int idx = first + i;
        put(VBAR);
        if (idx < n) {                        /* 欄 1：● 中斷點、> 目前 PC */
            unsigned ir = (unsigned)Fetch(idx);
            char row[48];
            disasm(ir, t, sizeof t);
            snprintf(row, sizeof row, "%c%02X %02X %02X %02X  %s", idx == (int)cpu_pc ? '>' : ' ',
                     idx, ir & 0xFF, (ir >> 8) & 0xFF, ir >> 16, t);
            put("%s%s%-29.29s" RST " ", bp[idx] ? RED DOT RST : " ",
                idx == (int)cpu_pc ? (cpu_err ? ERRB : HL) : idx == cursor ? SEL : "", row);
        } else {
            put("%31s", "");
        }
        put(DIM "%02X" RST, i * 16);          /* 欄 2：RAM 一列 16 bytes */
        for (c = 0; c < 16; c++) {
            int a = i * 16 + c, v = ReadRAM(a);
            put(" %s%02X" RST, v != prev_ram[a] ? CHG : a >= cpu_sp && a < STACK_BASE ? MAG
                : a >= VRAM_BASE && a < VRAM_BASE + 2 * VRAM_ROWS && v ? GRN : v ? "" : ZERO, v);
        }
        put(" ");
        crt_row(i, last);                     /* 欄 3 */
        row_end();
    }

    /* --- 底部：訊息、輸出、程式選單；機殼下緣是按鍵 --- */
    if (win && (win / 1000 < 120 || win % 1000 < 30)) {      /* 視窗太小先提醒；msg 不會被蓋掉，拉大後照樣顯示 */
        snprintf(o, sizeof o, "Tip: enlarge this window to at least 120 x 30 (now %d x %d)", win / 1000, win % 1000);
        rule(YEL, 1, 2, o);
    } else if (msg[0]) rule(YEL, 1, 2, msg);
    else rule(TTL, 1, 2, "I/O");
    o[0] = 0;
    for (i = 0, k = 0; i < IO_Count(); i++) k += snprintf(o + k, sizeof o - k, " %d", IO_Get(i));
    for (c = k > 100 ? k - 100 : 0; c && o[c] != ' '; c++) ;  /* 太長只顯示最後面 */
    put(VBAR " " TTL "OUTPUT" RST " >\x1b[1m%s%s" RST, c ? " ..." : "", o + c);
    fill("", " ", W - 22);
    lamp(IO_KeyReady(), 214, 94, "KEY WAITING");      /* 鍵盤有資料 = 中斷請求線 IRQ 拉高 */
    row_end();
    put(VBAR " " TTL "PROGRAMS" RST);
    for (i = 0, c = 10; i < nprogs; i++) {
        k = (int)strlen(progs[i]) - 4;        /* 去掉 .bin，太長的名字截成 10 字 */
        if (k > 10) k = 10;
        if (c + 4 + k > W - 1) break;
        put("  " KEY "%d" RST " %s%.*s" RST, (i + 1) % 10, i == cur_prog ? HL : "", k, progs[i]);
        c += 4 + k;
    }
    if (!nprogs) put(DIM "  (no programs\\*.bin found - run build.bat)" RST);
    row_end();
    if (SPEED_MS[speed] < 0) snprintf(spd, sizeof spd, "%dk/s", -SPEED_MS[speed] / 1000);
    else snprintf(spd, sizeof spd, "%d ms", SPEED_MS[speed]);
    put(FRAME "\xE2\x95\x9A" DBAR " " KEY " S " RST " Step  " KEY " R " RST " Run/Pause  " KEY " Up/Dn " RST " Select  "
        KEY " B " RST " Breakpoint  " KEY " +/- " RST " Speed %s  " KEY " T " RST " Reset  " KEY " 0-9 " RST " Program  "
        KEY " Q " RST " Quit ", spd);
    fill(FRAME, DBAR, W - 1);
    put(FRAME "\xE2\x95\x9D" RST "\x1b[K\x1b[J");
    fwrite(scr, 1, len, stdout);
    fflush(stdout);
}

/* ---------- 操作 ---------- */
static void snapshot(void) {                  /* 記下執行前的 CPU 狀態，畫面才能說明這一步改了什麼 */
    pre.valid = 1;
    pre.pc = cpu_pc; pre.cycles = cpu_cycles; pre.sp = cpu_sp;
    pre.zf = cpu_zf; pre.cf = cpu_cf; pre.ie = cpu_ie;
    memcpy(pre.regs, cpu_regs, sizeof pre.regs);
}

static void save_ram(void) {
    int a;
    for (a = 0; a < RAM_SIZE; a++) prev_ram[a] = (unsigned char)ReadRAM(a);
}

static void step_once(void) {
    if (cpu_halted || cpu_err) {
        snprintf(msg, sizeof msg, "The CPU has stopped - press T to reset and run again");
        return;
    }
    save_ram();
    snapshot();
    cursor = -1;
    CPU_Step();
}

static int arrow_key(int scan) {              /* 方向鍵掃描碼 → 鍵盤 port 的代碼 1–4 */
    return scan == 72 ? KEY_UP : scan == 80 ? KEY_DOWN : scan == 75 ? KEY_LEFT : scan == 77 ? KEY_RIGHT : 0;
}

/* 連續執行：HALT / 錯誤 / 中斷點 / Esc 或 R 才停。其他按鍵送進 MiniPC 的鍵盤 port（會觸發鍵盤中斷）。 */
static void run_animated(void) {
    int k, i, pause = 0;
    if (cpu_halted || cpu_err) { step_once(); return; }
    running = 1;
    while (!pause) {
        DWORD t0 = GetTickCount();
        if (SPEED_MS[speed] >= 0) step_once();
        else {                                /* 加速模式：一個畫面跑一批指令，只畫最後的狀態 */
            save_ram();                       /* 黃色 = 這一批裡被寫過的 RAM */
            for (i = -SPEED_MS[speed] / FPS; i > 0; i--) {
                snapshot();
                if (CPU_Step() != ST_OK || (cpu_pc < ROM_MAX && bp[cpu_pc])) break;
            }
            cursor = -1;
        }
        if (cpu_halted || cpu_err) break;
        if (cpu_pc < ROM_MAX && bp[cpu_pc]) { snprintf(msg, sizeof msg, "Stopped at breakpoint %02Xh", cpu_pc); break; }
        render();
        while (_kbhit() && !pause) {
            k = _getch();
            if (k == 0 || k == 0xE0) IO_KeyPress(arrow_key(_getch()));
            else if (k == '+' || k == '=') { if (speed < NSPEED - 1) speed++; }
            else if (k == '-' || k == '_') { if (speed > 0) speed--; }
            else if (k == 27 || toupper(k) == 'R') { snprintf(msg, sizeof msg, "Paused - S to step, R to continue"); pause = 1; }
            else IO_KeyPress(toupper(k));     /* 字母一律大寫 ASCII，Enter = 0Dh、空白鍵 = 20h */
        }
        k = SPEED_MS[speed] >= 0 ? SPEED_MS[speed] : 1000 / FPS - (int)(GetTickCount() - t0);
        if (k > 0 && !pause) Sleep(k);
    }
    running = 0;
}

static void toggle_bp(void) {
    int sel = cursor >= 0 ? cursor : (int)cpu_pc;
    if (sel >= ROM_Count()) return;
    bp[sel] ^= 1;
    snprintf(msg, sizeof msg, "Breakpoint %s at %02Xh", bp[sel] ? "set" : "removed", sel);
}

static BOOL WINAPI on_ctrl(DWORD type) {     /* Ctrl+C 結束時也把終端機還原 */
    (void)type;
    printf(RESET "\x1b[?25h\x1b[?1049l");
    fflush(stdout);
    return FALSE;
}

static int wait_key(void) {                   /* 等按鍵；視窗大小變了（例如 Demo 時放到最大）就清掉重畫 */
    int s = console_size();
    while (!_kbhit()) {
        Sleep(50);
        if (console_size() != s) {
            s = console_size();
            printf("\x1b[2J");
            render();
        }
    }
    return _getch();
}

static void setup_console(void) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;
    SetConsoleOutputCP(CP_UTF8);
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    SetConsoleCtrlHandler(on_ctrl, TRUE);
    printf("\x1b[?1049h\x1b[?25l" RST "\x1b[2J");   /* 切到備用畫面、隱藏游標、塗上機殼底色；離開時還原 */
}

static void power_on(void) {                  /* 開機自我測試（像真的電腦）：燈號全亮，再把 RAM 逐格寫入 / 讀回檢查 */
    char keep[sizeof msg];
    int a, bad = 0;
    snprintf(keep, sizeof keep, "%s", msg);   /* 載入失敗等訊息測完再顯示 */
    lamp_test = 1;
    snprintf(msg, sizeof msg, "POWER ON - lamp test");
    render();
    if (!_kbhit()) Sleep(500);
    lamp_test = 0;
    for (a = 0; a < RAM_SIZE; a++) {          /* 呼叫組合語言的 WriteRAM / ReadRAM */
        WriteRAM(a, a ^ 0xA5);
        bad += ReadRAM(a) != (a ^ 0xA5);
        if (a % 16 == 15) {
            snprintf(msg, sizeof msg, "POWER-ON SELF TEST   RAM %3d / %d bytes", a + 1, RAM_SIZE);
            render();
            if (!_kbhit()) Sleep(30);
        }
    }
    system_reset();
    if (bad) snprintf(msg, sizeof msg, "SELF TEST FAILED: %d RAM bytes did not read back", bad);
    else if (keep[0]) snprintf(msg, sizeof msg, "%s", keep);
    else snprintf(msg, sizeof msg, "SELF TEST OK - 256-byte RAM, %d-instruction program in ROM.  Press S to step or R to run", ROM_Count());
}

/* ---------- 不互動模式：印出每一步之後的狀態（同企劃書第 4 頁表格） ---------- */
#define TRACE_ROWS 300                        /* 追蹤表最多印這麼多列，之後安靜地跑完 */
#define RUN_LIMIT  1000000                    /* 最多執行 100 萬條（防止無窮迴圈） */
static int run_headless(const char *path) {
    int n = load_bin(path, filebuf), st = ST_OK, i, rows = 0;
    if (n < 0) { fprintf(stderr, "Cannot load %s (needs 3*N bytes, N = 1..256)\n", path); return 3; }
    load_program(filebuf, n, path);
    printf("PC  MACHINE    INSTRUCTION         R0  R1  R2  R3  Z C  SP  OUT\n");
    while (st == ST_OK && cpu_cycles < RUN_LIMIT) {
        unsigned pc = cpu_pc;
        int outs = IO_Count();
        char t[24];
        st = CPU_Step();
        if (st == ST_ERROR || ++rows > TRACE_ROWS + 1) continue;
        if (rows > TRACE_ROWS) { printf("... (trace stops after %d rows; the program keeps running)\n", TRACE_ROWS); continue; }
        disasm(cpu_ir, t, sizeof t);
        printf("%02X  %02X %02X %02X   %-18s %3u %3u %3u %3u   %u %u  %02X  ", pc, cpu_ir & 0xFF, (cpu_ir >> 8) & 0xFF,
               (cpu_ir >> 16) & 0xFF, t, cpu_regs[0], cpu_regs[1], cpu_regs[2], cpu_regs[3], cpu_zf, cpu_cf, cpu_sp);
        if (IO_Count() > outs) printf("%d", IO_Get(outs));
        printf("\n");
    }
    printf("OUTPUT:");
    for (i = 0; i < IO_Count(); i++) printf(" %d", IO_Get(i));
    if (st == ST_ERROR) printf("\nSTATUS: ERROR (%s) at PC %02Xh\n", err_text(), cpu_pc);
    else printf("\nSTATUS: %s  PC=%02Xh  CYCLES=%u\n", st == ST_HALTED ? "HALTED" : "STEP LIMIT", cpu_pc, cpu_cycles);
    for (i = 0; i < 2 * VRAM_ROWS && !ReadRAM(VRAM_BASE + i); i++) ;
    if (i < 2 * VRAM_ROWS) {                  /* VRAM 有東西才畫 */
        printf("VRAM:\n");
        for (i = 0; i < VRAM_ROWS; i++) {
            int bits = VRAM_Row(i), c;
            for (c = 15; c >= 0; c--) printf((bits >> c) & 1 ? "##" : ". ");
            printf("\n");
        }
    }
    return st == ST_HALTED ? 0 : st == ST_ERROR ? 1 : 2;
}

/* ---------- 效能測試：R0 從 0 一直加 1 到繞回 0（ZF = 1）才停，每輪 514 條指令 ---------- */
static int run_bench(void) {
    static const unsigned char LOOP[] = { 0x01,1,1,  0x02,0,1,  0x06,1,0,  0xFF,0,0 };
    LARGE_INTEGER f, t0, t1;
    double total = 0, sec;
    int r;
    MEM_Reset(); IO_Reset();
    ROM_Load(LOOP, 4);
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (r = 0; r < 20000; r++) {
        CPU_Reset();
        if (CPU_Run(100000) != ST_HALTED || cpu_cycles != 514) { printf("benchmark program failed\n"); return 1; }
        total += cpu_cycles;
    }
    QueryPerformanceCounter(&t1);
    sec = (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart;
    printf("MiniPC-8 benchmark - CPU core written in x86 assembly (MASM)\n");
    printf("  %.0f instructions in %.3f s  =  %.1f million instructions per second (MIPS)\n", total, sec, total / sec / 1e6);
    printf("  For comparison: Intel 8086 (1978, 5 MHz) ran about 0.33 MIPS.\n");
    return 0;
}

int main(int argc, char **argv) {
    int key, n;
    if (argc == 3 && strcmp(argv[1], "--run") == 0) return run_headless(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--bench") == 0) return run_bench();

    find_programs();
    if (nprogs) load_index(0);
    if (!ROM_Count()) load_program(DEMO_ADD, 7, "built-in ADD demo");
    msg[0] = 0;
    if (argc >= 2) load_file(argv[1]);        /* 失敗時保留原本的程式，msg 說明原因 */
    setup_console();
    power_on();

    for (;;) {
        render();
        key = wait_key();
        msg[0] = 0;
        if (key == 0 || key == 0xE0) {        /* 方向鍵：選取程式列（設中斷點用） */
            int sel = cursor >= 0 ? cursor : (int)cpu_pc;
            n = ROM_Count();
            key = _getch();
            if (key == 72 && sel > 0) cursor = (sel > n ? n : sel) - 1;
            if (key == 80 && sel < n - 1) cursor = sel + 1;
            continue;
        }
        key = toupper(key);
        if (key == 'S') step_once();
        else if (key == 'R') run_animated();
        else if (key == 'B') toggle_bp();
        else if (key == '+' || key == '=') { if (speed < NSPEED - 1) speed++; }
        else if (key == '-' || key == '_') { if (speed > 0) speed--; }
        else if (key == 'T') { system_reset(); snprintf(msg, sizeof msg, "Reset: registers, PC, SP, RAM and output cleared (ROM and breakpoints kept)"); }
        else if (key >= '0' && key <= '9') load_index((key - '0' + 9) % 10);   /* 1–9 → 第 1–9 個，0 → 第 10 個 */
        else if (key == 'Q' || key == 3) break;   /* Esc 不離開：執行中 Esc = 暫停，連按兩下不該關掉程式 */
    }
    printf(RESET "\x1b[?25h\x1b[?1049l");
    return 0;
}
