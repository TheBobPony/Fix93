@echo off
rem Builds Fix93.exe with 64-bit MinGW-w64 GCC. gcc and windres must be on the PATH.
cd /d "%~dp0"
windres fix93.rc -O coff -o fix93.res || exit /b 1
gcc -std=gnu11 -O2 -Wall -Wextra -Wno-misleading-indentation -municode -mconsole -static -s fix93.c fix93.res -o Fix93.exe -ladvapi32 -lshell32 -luser32 -lpsapi || exit /b 1
del fix93.res
echo Built Fix93.exe
