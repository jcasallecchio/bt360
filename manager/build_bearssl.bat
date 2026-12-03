@echo off
rem Builds third_party\bearssl into build\obj\bearssl.lib for the Manager (HTTPS for the updater).
setlocal enabledelayedexpansion
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
set PATH=%XEDK%\bin\win32;%PATH%
set INCLUDE=%XEDK%\include\xbox
set LIB=%XEDK%\lib\xbox

cd /d "%~dp0\.."
if not exist build\obj\bearssl mkdir build\obj\bearssl

rem No OS random/time sources on Xbox 360: the Manager injects entropy itself (XNetRandom)
rem and skips certificate dates (update files are verified with our own ECDSA signature).
set BR_CFLAGS=/nologo /O2 /MT /W1 /Dinline=__inline /D_XBOX /DNDEBUG /Ithird_party\bearssl\inc /Ithird_party\bearssl\src ^
 /DBR_USE_WIN32_RAND=0 /DBR_USE_URANDOM=0 /DBR_USE_WIN32_TIME=0 /DBR_USE_UNIX_TIME=0 /DBR_RDRAND=0 ^
 /DBR_AES_X86NI=0 /DBR_SSE2=0 /DBR_POWER8=0 /DBR_INT128=0 /DBR_UMUL128=0

rem Response file: 277 sources overflow the cmd line limit
if exist build\obj\bearssl\srcs.rsp del build\obj\bearssl\srcs.rsp
rem Relative paths on purpose: cl misreads the accented absolute project path from a response file
for %%f in (third_party\bearssl\src\*.c) do echo %%f>> build\obj\bearssl\srcs.rsp
for /d %%d in (third_party\bearssl\src\*) do for %%f in (%%d\*.c) do echo %%f>> build\obj\bearssl\srcs.rsp

echo [BEARSSL] Compiling...
cl.exe %BR_CFLAGS% /c /Fobuild\obj\bearssl\ @build\obj\bearssl\srcs.rsp > build\obj\bearssl\cl.log
if errorlevel 1 (type build\obj\bearssl\cl.log | findstr /i "error" & exit /b 1)

lib.exe /nologo /OUT:build\obj\bearssl.lib build\obj\bearssl\*.obj
if errorlevel 1 exit /b 1
echo [BEARSSL] build\obj\bearssl.lib OK
