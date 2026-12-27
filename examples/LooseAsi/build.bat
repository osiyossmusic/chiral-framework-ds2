@echo off
rem Needs Visual Studio 2022 or its Build Tools (or newer), with "Desktop development with C++".
setlocal
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSW%" goto none
set "VS="
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS goto none
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cl /nologo /utf-8 /W4 /O2 /MT /EHsc /std:c++17 /LD main.cpp /Fe:LooseAsi.asi || exit /b 1
del main.obj LooseAsi.exp LooseAsi.lib 2>nul
exit /b 0
:none
echo Visual Studio with C++ was not found.
exit /b 1
