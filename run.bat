@echo off
rem ROGU - build rogu.cpp and run it on Windows (double-click or run from cmd).
rem Uses Visual Studio's cl if installed, otherwise MinGW g++.
rem Arguments go to the game: "run.bat 42" starts seed 42 without the menu.
setlocal
cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto build_cl

rem cl is not on PATH outside the Developer Command Prompt: find Visual Studio and load its environment.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto try_gcc
set "VSDIR="
for /f "usebackq delims=" %%i in (`""%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do set "VSDIR=%%i"
if not defined VSDIR goto try_gcc
call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo
where cl >nul 2>nul
if not errorlevel 1 goto build_cl

:try_gcc
where g++ >nul 2>nul
if not errorlevel 1 goto build_gcc
echo No C++ compiler found.
echo Install Visual Studio with "Desktop development with C++", or MinGW-w64 g++.
goto fail

:build_cl
echo Building with Visual Studio cl...
rem /utf-8: the source is UTF-8 without BOM; Korean text is then sent to the console as UTF-8.
cl /nologo /EHsc /O2 /utf-8 rogu.cpp /Fe:rogu.exe
if errorlevel 1 goto fail
del rogu.obj >nul 2>nul
goto run

:build_gcc
echo Building with g++...
g++ -std=c++14 -O2 -o rogu.exe rogu.cpp
if errorlevel 1 goto fail
goto run

:run
rogu.exe %*
exit /b %errorlevel%

:fail
echo Build failed.
pause
exit /b 1
