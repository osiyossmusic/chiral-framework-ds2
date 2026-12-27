@echo off
rem Chiral Framework. Builds Chiral-1.0.0.asi.
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
if "%SAL%"=="" set SAL=Chiral-1.0.0.asi
call "%~dp0libs.bat" || exit /b 1
cd /d "%~dp0"
cl /nologo /Brepro %DEF% /utf-8 /W4 /O2 /MT /EHa /std:c++17 /LD chiral.cpp /Fe:"%SAL%" /link /DLL /Brepro /LIBPATH:libs || exit /b 1
del *.obj *.exp *.lib 2>nul
