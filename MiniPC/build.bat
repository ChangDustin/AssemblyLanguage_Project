@echo off
rem ==== MiniPC-8 build: assemble .asm (MASM) + compile C + run all tests ====
setlocal
cd /d "%~dp0"

where ml >nul 2>nul || call :vsenv
where ml >nul 2>nul || (echo [ERROR] ml.exe not found. Install Visual Studio 2022 with "Desktop development with C++". & exit /b 1)
if not exist build\asm mkdir build\asm

echo === 1. Assemble src\*.asm (MASM, 32-bit) ===
for %%f in (src\*.asm) do (
    ml /nologo /c /coff /safeseh /Zi /Isrc /Fobuild\asm\%%~nf.obj %%f || goto :fail
)

echo === 2. Compile + link C with the asm objects ===
set "CSRC=src\disasm.c src\loader.c build\asm\*.obj"
cl /nologo /utf-8 /MT /W3 /Isrc /Itests /Fobuild\ /Fdbuild\ src\monitor.c %CSRC% /Fe:build\minipc.exe || goto :fail
cl /nologo /utf-8 /MT /W3 /Isrc /Itests /Fobuild\ /Fdbuild\ tests\test_core.c %CSRC% /Fe:build\test_core.exe || goto :fail
cl /nologo /utf-8 /MT /W3 /Isrc /Itests /Fobuild\ /Fdbuild\ tests\test_b.c %CSRC% /Fe:build\test_b.exe || goto :fail
cl /nologo /utf-8 /MT /W3 /O2 /Isrc /Itests /Fobuild\ /Fdbuild\ tests\test_fuzz.c %CSRC% /Fe:build\test_fuzz.exe || goto :fail

echo === 3. Assembler tests + assemble programs\*.mpc (Python) ===
where python >nul 2>nul || (echo [WARN] python not found: using the prebuilt programs\*.bin & goto :tests)
python tools\test_mpcasm.py || goto :fail
for %%p in (programs\*.mpc) do (
    python tools\mpcasm.py %%p || goto :fail
)

:tests
echo === 4. Tests: core, teammate modules, 1,000,000-instruction fuzz vs golden model ===
build\test_core.exe || goto :fail
build\test_b.exe || goto :fail
build\test_fuzz.exe || goto :fail
echo === 5. Demo programs give the expected output ===
call :expect add "OUTPUT: 8" || goto :fail
call :expect countdown "OUTPUT: 3 2 1" || goto :fail
call :expect subroutine "OUTPUT: 12 30" || goto :fail
call :expect sort "OUTPUT: 42" || goto :fail

echo.
echo BUILD OK  -^>  run: build\minipc.exe     benchmark: build\minipc.exe --bench
exit /b 0

:fail
echo.
echo BUILD FAILED
exit /b 1

:expect
build\minipc.exe --run programs\%1.bin | findstr /x /c:%2 >nul || (echo   %1: expected %~2 & exit /b 1)
echo   %1: %~2  OK
exit /b 0

:vsenv
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" exit /b 0
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if defined VSDIR call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>nul
exit /b 0
