# MiniPC-8 — 5-Minute Demo Talk (English Script)

**搭配：** `MiniPC-8_Slides.pptx`（13 頁）＋ YouTube 影片 https://youtu.be/1FDsncSBzpc

## 分工：一人一半

| 講者 | 投影片 | 時間 | 內容 |
|---|---|---|---|
| **Member A** | 1–7 | 0:00–2:30（約 150 秒） | 開場、動機、架構、分工、規格、CPU、中斷（原理） |
| **Member B** | 8–13 | 2:30–4:58（約 147 秒） | 前面板與影片、示範程式與影片、驗證、難題、心得、結尾（實際跑起來） |

- 第 7 頁最後一句是交棒句，第 8 頁第一句是接棒句。交棒時Member B站到電腦前，後半段的換頁和播影片都由Member B操作。
- 兩人在講稿中都會提到對方做的部分（第 1、4、6、7 頁），第 9 頁Member B也會提到自己寫的組譯器，讓老師聽得出分工。
- 結尾的 "Thank you" 由兩人一起說。

## 上台前準備

- 先在瀏覽器開兩個分頁，載入後先暫停，並把影片**靜音**（影片裡有錄好的英文旁白，現場要自己邊播邊講）：
  - 片段 A：5 + 3 單步執行 → https://youtu.be/1FDsncSBzpc?t=206 （3:26 → 3:57，約 31 秒）
  - 片段 B：貪食蛇 → https://youtu.be/1FDsncSBzpc?t=239 （3:59 → 4:23，約 24 秒）
- 沒有網路時，改用 [Releases](https://github.com/ChangDustin/AssemblyLanguage_Project/releases/latest) 裡的 `MiniPC-8_English_Talk.mp4`，時間點相同。
- 講稿以每分鐘約 120 字計時（不含 ✂ 句），含切換影片剛好 5 分鐘。標 ✂ 的句子是可選的：各自練習時，自己那一半在 2:20 以內再加回來。
- `[CLICK]` 表示換下一頁，`[PLAY]` 和 `[STOP]` 表示切到影片分頁開始播、按暫停後切回投影片。

---

### Slide 1 · Title — `0:00–0:20` · Member A

Good morning, everyone. I'm Member A, and this is my teammate Member B.
Our project is **MiniPC-8**: an 8-bit computer built entirely in **x86 assembly**.
I'll explain how it works, and Member B will show it running.

`[CLICK]`

### Slide 2 · Why — `0:20–0:36` · Member A

Our textbook says a computer repeats three steps: **fetch, decode, execute**.
But we never actually *see* that loop.
So we built a computer small enough to understand completely, with every step visible.
✂ Three rules: write it in assembly, show every step, and prove it is correct.

`[CLICK]`

### Slide 3 · Architecture — `0:36–0:56` · Member A

The whole machine — control unit, ALU, registers, memory, keyboard and interrupts — is **x86 assembly**.
C only draws the front panel; Python is the assembler for our instruction set.
Modules talk through **cdecl** calls, so the interfaces are fixed.

`[CLICK]`

### Slide 4 · Team — `0:56–1:13` · Member A

With fixed interfaces, we could work in parallel.
I built the CPU core, interrupts, the front panel and the tests.
Member B built the ALU, memory, I/O and the toolchain.
✂ A script, *integrate.py*, swaps in each module and runs every test.

`[CLICK]`

### Slide 5 · Spec — `1:13–1:35` · Member A

The machine is small: **four 8-bit registers**, **32 instructions**, and two flags, **Zero** and **Carry**.
Programs live in a 256-instruction ROM, data in 256 bytes of RAM — a Harvard architecture.
Part of the RAM is the stack, and part is the screen.

`[CLICK]`

### Slide 6 · CPU — `1:35–2:02` · Member A

Every step, the CPU checks for an interrupt, then fetches, decodes and executes.
Decoding uses a **decode ROM** — one control word per opcode — not a chain of *if* statements.
And we never compute flags by hand: Member B's ALU runs the **real x86 instruction** and copies Zero and Carry from **EFLAGS**.

`[CLICK]`

### Slide 7 · Interrupts — `2:02–2:30` · Member A

Keyboard interrupts work like **INT and IRET** on x86: the CPU pushes the PC and flags onto the stack and jumps to the handler; IRET restores them.
Why save the flags? An interrupt can land between ADDI and JNC. Without Carry restored, the program takes the wrong branch.
Now Member B will show it running.

`[CLICK]` → 交棒，Member B到電腦前

### Slide 8 · Front Panel ＋ Video A — `2:30–3:06` · Member B

Thank you. This is the front panel, designed to look like a real computer. Here it runs five plus three.

`[PLAY]` 片段 A，3:26

Each press of **S** runs one instruction, and the panel explains fetch, decode and execute.
The ALU shows the binary addition: five plus three is **eight**, and the flags update.
STORE writes it to RAM — the new cell turns yellow.
Then OUT shows eight on the seven-segment display.

`[STOP]` 約 2:05 → `[CLICK]`

### Slide 9 · Demos ＋ Video B — `3:06–3:38` · Member B

I wrote our assembler, so all seven demos are in our own instruction set — from five plus three up to a full game.

`[PLAY]` 片段 B，3:59

This is **Snake**: 145 instructions.
Arrow keys trigger interrupts to turn, random numbers place the food, and the body is a ring buffer in RAM.
When the snake hits itself, the game ends and the display shows the score.

`[STOP]` 約 3:48 → `[CLICK]`

### Slide 10 · Verification — `3:38–4:03` · Member B

How do we know it is correct?
One command, *build.bat*, runs **274 automatic tests**.
We also wrote a reference CPU in C, ran **one million random instructions** on both, and compared every step: **zero mismatches**.
Then we planted eight bugs on purpose — the fuzzer caught **all eight**.
✂ And it is fast: about 100 million instructions per second, roughly 300 times an Intel 8086.

`[CLICK]`

### Slide 11 · Challenges — `4:03–4:20` · Member B

Our favorite problem: one interrupt test kept failing.
After checking our spec, we found the CPU was right and **the test was wrong** — our EI takes effect immediately, unlike STI on x86.
✂ We also made IRET all-or-nothing: it checks the stack before it changes anything.

`[CLICK]`

### Slide 12 · Reflections — `4:20–4:45` · Member B

What did we learn?
Building it ourselves is how we truly understood fetch, decode, the stack and interrupts.
Fix the interfaces before splitting the work.
And "zero errors" only means something after you have seen your tests fail.
AI tools helped us, and automated tests check every feature.

`[CLICK]`

### Slide 13 · Thank You — `4:45–4:58` · Member B

The video, the source code and the program are all at these links — scan the QR code.
**（兩人一起）** Thank you! Any questions?

---

## 發音提示

| 詞 | 唸法 |
|---|---|
| MASM | "M-A-S-M" 或 "maz-em" |
| cdecl | "C-deck-el" |
| EFLAGS | "E-flags" |
| SETZ / SETC | "set-Z" / "set-C" |
| IRET | "I-ret" |
| ADDI / JNC | "add-I" / "J-N-C" |
| MIPS | "mips"（一個字） |
