# MiniPC-8：用 x86 組合語言打造的 8 位元電腦

組合語言期末專案。電腦本身（控制單元、ALU、暫存器、ROM / RAM、鍵盤、亂數、中斷）全部用 **x86 組合語言（MASM 32-bit）** 寫成；
C 只負責把內部狀態畫成像實體電腦的前面板，Python 是這台電腦自己指令集的組譯器。

[![MiniPC-8 Demo 影片](https://img.youtube.com/vi/1FDsncSBzpc/hqdefault.jpg)](https://youtu.be/1FDsncSBzpc)

## 成果

| 成果 | 連結 |
|---|---|
| Demo 影片（YouTube，英文報告＋實機示範，約 6 分鐘） | https://youtu.be/1FDsncSBzpc |
| 執行檔（Windows，點兩下執行） | [MiniPC-8.exe](https://github.com/ChangDustin/AssemblyLanguage_Project/releases/latest/download/MiniPC-8.exe) |
| **使用說明書**（按鍵、面板說明、示範程式玩法、寫自己的程式） | [使用說明書.md](docs/使用說明書.md) |
| 影片檔 | [MiniPC-8_English_Talk.mp4](https://github.com/ChangDustin/AssemblyLanguage_Project/releases/latest/download/MiniPC-8_English_Talk.mp4) |
| 簡報（13 頁） | [MiniPC-8_Slides.pdf](docs/slides/MiniPC-8_Slides.pdf)、[MiniPC-8_Slides.pptx](docs/slides/MiniPC-8_Slides.pptx) |
| 英文講稿（5 分鐘，兩人各講一半） | [MiniPC-8_Speech_EN.md](docs/slides/MiniPC-8_Speech_EN.md) |
| 英文報告 | [MiniPC-8_Report.pdf](docs/report/MiniPC-8_Report.pdf) |
| 中文講解（系統怎麼運作、怎麼一步步做完） | [MiniPC-8_中文講解.pdf](docs/report/MiniPC-8_中文講解.pdf) |
| 專案詳細介紹 | [專案詳細介紹.md](docs/專案詳細介紹.md) |
| 所有版本 | [Releases](https://github.com/ChangDustin/AssemblyLanguage_Project/releases) |

影片內容：英文簡報 — 動機 → 系統架構 → CPU 怎麼執行一條指令 → 鍵盤中斷 → 前面板 → 實機示範（5 + 3 單步執行、貪食蛇）→ 怎麼證明它是對的 → 遇到的難題 → 心得。
示範片段都是程式實際執行的前面板畫面。

![前面板](docs/report/img/panel_add.png)

## 快速試用

下載上面的 `MiniPC-8.exe`，在 Windows 上點兩下就能執行（7 個示範程式已內建，不用安裝任何東西；終端機至少 120 × 30）。

| 按鍵 | 功能 |
|---|---|
| `S` | 單步：執行一條指令 |
| `R` | 連續執行 / 暫停 |
| `+` `-` | 調速度：每步 1 秒 … 每秒 10 萬條指令 |
| `↑` `↓`、`B` | 選一條指令、設中斷點 |
| `T` | 重設 |
| `1`–`7` | 切換示範程式（add、countdown、heart、interrupt、snake、sort、subroutine） |
| `Q` | 離開；程式執行中，方向鍵等按鍵會送給 MiniPC 的鍵盤（玩貪食蛇用） |

完整的操作方式、面板每一塊的意思、怎麼寫自己的程式，請看 **[使用說明書](docs/使用說明書.md)**。

## 功能

- **指令集**：32 條指令、5 種定址模式（立即值、暫存器、直接、暫存器間接、堆疊），Z / C 旗標直接取自 x86 EFLAGS（`SETZ` / `SETC`）。
- **控制單元**：解碼 ROM（MASM `STRUCT` 控制字）＋ 函式指標呼叫 ALU，微程式控制的概念。
- **記憶體**：哈佛架構，ROM 256 條指令、RAM 256 bytes（含 32 bytes 堆疊和 16 × 10 的 VRAM）。
- **周邊**：鍵盤控制器、8 位元 LFSR 亂數產生器、7 段顯示器、CRT 螢幕。
- **中斷**：`EI` / `DI` / `IRET`，按鍵時硬體推入 PC 與旗標、跳到中斷程式。
- **前面板**：每個位元一顆 LED、匯流排指示燈、每一步的抓取 / 解碼 / 執行說明、中斷點、加速模式（最多每秒 10 萬條指令）。
- **示範程式**：5 + 3、倒數、畫愛心、副程式、亂數長條圖泡沫排序、鍵盤中斷、**貪食蛇**（145 條指令）。

## 驗證

`build.bat` 一鍵組譯、編譯並跑完所有測試：

- `test_core.c` 138 項、`test_b.c` 123 項、`test_mpcasm.py` 13 項，共 274 項；
- 黃金模型差分模糊測試：C 寫的參考 CPU 和組合語言 CPU 一起跑 1,001,003 條隨機指令、每步比對，**0 個不一致**；
- 變異測試：故意植入 8 種 bug，8 個全部被模糊測試抓到；
- 效能：`minipc.exe --bench` 約 100 MIPS（每秒約 1 億條指令）。

## 建置

需要 Visual Studio 2022（「使用 C++ 的桌面開發」，提供 `ml.exe` / `cl.exe`）和 Python 3。

```bat
cd MiniPC
build.bat        :: 組譯 + 編譯 + 全部測試，產生 build\minipc.exe
make_exe.bat     :: 再產生內建示範程式的單一執行檔 build\MiniPC-8.exe
```

## 目錄

| 路徑 | 內容 |
|---|---|
| `MiniPC/src/` | `CPU.asm`、`ALU.asm`、`Memory.asm`、`IO.asm`、`Registers.asm`、`Constants.inc`（組合語言）；`monitor.c`、`loader.c`、`disasm.c`（C） |
| `MiniPC/tests/` | 核心測試、模組驗收測試、黃金模型模糊測試 |
| `MiniPC/tools/` | 組譯器 `mpcasm.py` 與其測試 |
| `MiniPC/programs/` | 示範程式原始碼（`.mpc`）與機器碼（`.bin`） |
| `MiniPC/SPEC.md` | 指令集與介面規格 |
| `docs/report/` | 英文報告、中文講解（HTML / PDF） |
| `docs/` | 專案詳細介紹、優化計畫、執行計畫（製作流程） |
| `teammate-package/` | 發給組員的任務包（骨架、提示、驗收測試、打包工具） |

## 製作流程（摘要）

1. 企劃書：8 條指令、1 個旗標。
2. 先寫死規格和介面（`SPEC.md`、`Constants.inc`、`minipc.h`，cdecl 呼叫慣例），兩人分工。
3. v1：可執行的電腦，加上堆疊、VRAM、組譯器（12 條指令）。
4. 組員任務包與自動整合工具 `integrate.py`（失敗自動還原）。
5. 前面板改成實體電腦風格。
6. v2：32 條指令、C 旗標、解碼 ROM、鍵盤中斷、亂數、加速模式、排序與貪食蛇。
7. 驗證：黃金模型模糊測試、變異測試。
8. 報告、文件、單一執行檔。

詳細過程見 [中文講解](docs/report/MiniPC-8_中文講解.pdf) 與 [專案詳細介紹](docs/專案詳細介紹.md)。

## 分工與說明

- 兩人小組：成員 A（組長）負責 CPU 核心、中斷、前面板、驗證與整合；成員 B 負責 ALU、記憶體與周邊、工具鏈。
- 本 repo 中成員 B 負責的模組目前是可運作的暫代版，成員 B 交件後以 `integrate.py` 換上，並跑完全部測試。
- 開發過程使用了 AI 工具（Anthropic Claude、OpenAI Codex）輔助規劃、撰寫與審查；所有功能都由自動測試驗證，詳見報告第 15 節。
