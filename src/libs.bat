@echo off
rem Crea libs\chiral_libs.lib: Lua 5.4.8, MinHook y las entradas en ensamblador (mando de Xbox y ataques). Una vez; se llama con el compilador ya preparado. "libs.bat nuevo" la rehace.
cd /d "%~dp0"
if not exist libs mkdir libs
if "%1"=="nuevo" del /q libs\* 2>nul
if exist libs\chiral_libs.lib exit /b 0
cd libs
rem Lua va como C++ (/TP /EHsc): sus errores son excepciones
cl /nologo /c /TP /EHsc /O2 /MT /W3 /wd4244 /wd4310 /wd4334 /wd4324 ..\lua\l*.c >nul || exit /b 1
cl /nologo /c /O2 /MT /W3 ..\..\third_party\minhook\src\*.c ..\..\third_party\minhook\src\hde\hde64.c >nul || exit /b 1
ml64 /nologo /c ..\chiral_wgi.asm >nul || exit /b 1
ml64 /nologo /c ..\chiral_ataques.asm >nul || exit /b 1
lib /nologo /out:chiral_libs.lib *.obj >nul || exit /b 1
del *.obj
