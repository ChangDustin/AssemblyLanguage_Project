@echo off
rem ==== MiniPC-8 single-file exe: build + test everything, then compile the monitor with programs\*.bin built in ====
setlocal
cd /d "%~dp0"
call "%~dp0build.bat" || exit /b 1
where ml >nul 2>nul || call :vsenv
set "OUT=%~1"
if not defined OUT set "OUT=build\MiniPC-8.exe"

echo === 6. Single-file exe (programs built in) ===
python tools\embed_programs.py build\programs_embedded.h || goto :fail
cl /nologo /utf-8 /MT /O2 /W3 /DMINIPC_EMBED /Isrc /Ibuild /Fobuild\ /Fdbuild\ src\monitor.c src\disasm.c src\loader.c build\asm\*.obj /Fe:"%OUT%" || goto :fail
echo.
echo EXE OK  -^>  %OUT%
exit /b 0

:fail
echo EXE FAILED
exit /b 1

:vsenv
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" exit /b 0
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if defined VSDIR call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>nul
exit /b 0
