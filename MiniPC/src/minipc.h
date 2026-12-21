/* minipc.h — Constants.inc 的 C 語言版本：讓 C 呼叫 .asm 模組（cdecl）＋ C 模組的原型。 */
#ifndef MINIPC_H
#define MINIPC_H

#define ROM_MAX   256
#define RAM_SIZE  256
#define OUT_MAX   64
#define VRAM_BASE 0xE0
#define VRAM_ROWS 10
#define STACK_BASE  0xE0   /* 堆疊 C0h–DFh，SP = E0h 表示空的 */
#define STACK_LIMIT 0xC0

/* Opcode（v1 = 01h–0Bh、FFh；v2 擴充 = 0Ch–1Fh） */
enum {
    OP_MOVI = 0x01, OP_ADD, OP_SUB, OP_LOAD, OP_STORE, OP_JNZ, OP_OUT, OP_PUSH, OP_POP, OP_CALL, OP_RET,
    OP_MOV = 0x0C, OP_LDR, OP_STR, OP_IN, OP_AND, OP_OR, OP_XOR, OP_CMP, OP_SHL, OP_SHR,
    OP_ADDI, OP_ANDI, OP_CMPI, OP_JMP, OP_JZ, OP_JC, OP_JNC, OP_EI, OP_DI, OP_IRET,
    OP_LAST = OP_IRET, OP_HALT = 0xFF
};
enum { PORT_KBD = 0, PORT_RND = 1 };
enum { KEY_UP = 1, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
#define RNG_SEED 0x5A

enum { ST_ERROR = -1, ST_OK = 0, ST_HALTED = 1 };
enum { ERR_NONE, ERR_OPCODE, ERR_REG, ERR_PC, ERR_STACK };

/* Registers.asm（A）/ ALU.asm（B）的 public 變數 */
extern unsigned char cpu_regs[4], cpu_sp, cpu_zf, cpu_cf, cpu_ie, cpu_ivec, cpu_intr, cpu_halted, cpu_err;
extern unsigned int  cpu_pc, cpu_ir, cpu_cycles;
extern unsigned char alu_op, alu_x, alu_y, alu_r;

/* 組員 A：CPU.asm / Registers.asm */
void CPU_Reset(void);
int  CPU_Step(void);
int  CPU_Run(int maxSteps);

/* 組員 B：ALU.asm（全部設定 cpu_zf / cpu_cf） */
int  ALU_Add(int x, int y);
int  ALU_Sub(int x, int y);
int  ALU_And(int x, int y);
int  ALU_Or(int x, int y);
int  ALU_Xor(int x, int y);
int  ALU_Shl(int x, int y);
int  ALU_Shr(int x, int y);

/* 組員 B：Memory.asm */
void MEM_Reset(void);
int  ROM_Load(const unsigned char *src, int nInstr);
int  ROM_Count(void);
int  Fetch(int pc);
int  ReadRAM(int address);
void WriteRAM(int address, int val);

/* 組員 B：IO.asm */
void IO_Reset(void);
void Output(int val);
int  IO_Count(void);
int  IO_Get(int idx);
void IO_ToBinary(int val, char *buf);
int  VRAM_Row(int row);
void IO_KeyPress(int code);
int  IO_KeyReady(void);
int  IO_ReadKey(void);
int  IO_Random(void);

/* 組員 B：loader.c / disasm.c（C 語言） */
int  load_bin(const char *path, unsigned char *buf);
void disasm(unsigned ir, char *out, int n);

#endif
