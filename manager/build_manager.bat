@echo off
setlocal enabledelayedexpansion
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
set PATH=%XEDK%\bin\win32;%PATH%
set INCLUDE=%XEDK%\include\xbox
set LIB=%XEDK%\lib\xbox

cd /d "%~dp0\.."
if not exist build\obj\manager mkdir build\obj\manager

set MGR_CFLAGS=/nologo /O2 /MT /W4 /WX /Dinline=__inline /D_XBOX /DNDEBUG /Isrc /Imanager

echo [BT360_MANAGER] Compiling Xbox 360 Metro/Guide UI app (Release ^| Xbox 360, /W4 /WX)...
cl.exe %MGR_CFLAGS% /c /Fobuild\obj\manager\ui_d3d9.obj manager\ui_d3d9.c
if errorlevel 1 exit /b 1

cl.exe %MGR_CFLAGS% /c /Fobuild\obj\manager\ui_sfx.obj manager\ui_sfx.c
if errorlevel 1 exit /b 1

cl.exe %MGR_CFLAGS% /c /Fobuild\obj\manager\main.obj manager\main.c
if errorlevel 1 exit /b 1

cl.exe %MGR_CFLAGS% /c /Fobuild\obj\manager\installer.obj manager\installer.c
if errorlevel 1 exit /b 1

if not exist build\obj\bearssl.lib call manager\build_bearssl.bat
if not exist build\obj\bearssl.lib exit /b 1
cl.exe %MGR_CFLAGS% /Ithird_party\bearssl\inc /c /Fobuild\obj\manager\updater.obj manager\updater.c
if errorlevel 1 exit /b 1

echo [BT360_MANAGER] Linking build\bt360_manager.xex...
link.exe /nologo /OUT:build\bt360_manager.xex /XEXCONFIG:manager\xex.xml /SUBSYSTEM:XBOX /NODEFAULTLIB:xapilibd.lib /NODEFAULTLIB:libcmtd.lib /NODEFAULTLIB:d3d9d.lib /NODEFAULTLIB:d3dx9d.lib build\obj\manager\ui_d3d9.obj build\obj\manager\ui_sfx.obj build\obj\manager\main.obj build\obj\manager\installer.obj build\obj\manager\updater.obj build\obj\bearssl.lib xnet.lib d3d9.lib d3dx9.lib xgraphics.lib xaudio2.lib xmcore.lib xapilib.lib libcmt.lib xboxkrnl.lib
if errorlevel 1 exit /b 1

echo [BT360_MANAGER] Verifying XEX header...
imagexex.exe /DUMP build\bt360_manager.xex
