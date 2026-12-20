@echo off
setlocal
cd /d "%~dp0"
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto ready
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto missing
for /f "tokens=*" %%i in ('"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "vs=%%i"
if not defined vs goto missing
call "%vs%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
:ready
if not exist build mkdir build
pushd build
set "opts=/nologo /std:c++17 /permissive- /EHsc /W4 /O1 /MT /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /guard:cf"
cl %opts% /c ..\src\scan.cpp || exit /b 1
rc /nologo /i ..\src /fo app.res ..\src\app.rc || exit /b 1
cl %opts% ..\src\app.cpp ..\src\tray.cpp ..\src\deletion.cpp ..\src\queue.cpp scan.obj app.res /Fe:LockLens.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /DYNAMICBASE /NXCOMPAT /OPT:REF /OPT:ICF user32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib gdi32.lib comctl32.lib || exit /b 1
if /i not "%~1"=="test" goto done
cl %opts% ..\tests\smoke.cpp scan.obj deletion.obj /Fe:smoke.exe /link user32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib || exit /b 1
smoke.exe || exit /b 1
:done
popd
echo Built build\LockLens.exe
exit /b 0
:missing
echo Install Visual Studio 2022 Build Tools with Desktop development with C++ and a Windows SDK.
exit /b 1
