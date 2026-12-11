@echo off
setlocal EnableExtensions
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto compile
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" exit /b 2
for /f "usebackq delims=" %%i in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "keeperVS=%%i"
if not defined keeperVS exit /b 2
call "%keeperVS%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 2
:compile
set "out=%~dp0build"
if not exist "%out%" mkdir "%out%"
pushd "%out%"
if errorlevel 1 exit /b 2
if /i "%~1"=="test" goto tests
rc /nologo /i .. /fo keeper.res ..\keeper.rc
if errorlevel 1 exit /b 2
if /i "%~1"=="test-ui" goto panelTests
cl /nologo /O2 /MT /EHsc /std:c++20 /utf-8 /W4 /external:anglebrackets /external:W0 /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 /FeAirHandFrameKeeper.exe ..\main.cpp ..\panel.cpp ..\panel_tools.cpp ..\privacy.cpp ..\privacy_guard.cpp ..\privacy_image.cpp ..\render.cpp ..\session.cpp ..\measure.cpp ..\lifecycle.cpp ..\traffic.cpp ..\update.cpp ..\update_ui.cpp /link keeper.res /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /Brepro user32.lib gdi32.lib shell32.lib comdlg32.lib advapi32.lib bcrypt.lib winhttp.lib windowsapp.lib dxgi.lib d3d11.lib delayimp.lib /DELAYLOAD:dxgi.dll /DELAYLOAD:d3d11.dll /DELAYLOAD:wtsapi32.dll /DELAYLOAD:gdiplus.dll /DELAYLOAD:dwmapi.dll /DELAYLOAD:comctl32.dll /DELAYLOAD:Magnification.dll
set "result=%errorlevel%"
popd
if not "%result%"=="0" exit /b %result%
if /i not "%~1"=="setup" exit /b 0
if not defined MAKENSIS if exist "%ProgramFiles(x86)%\NSIS\makensis.exe" set "MAKENSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
if not defined MAKENSIS set "MAKENSIS=makensis.exe"
"%MAKENSIS%" /V3 /INPUTCHARSET UTF8 "%~dp0installer\setup.nsi"
set "result=%errorlevel%"
exit /b %result%
:tests
cl /nologo /O2 /MT /EHsc /std:c++20 /utf-8 /W4 /external:anglebrackets /external:W0 /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 /FeKeeperRegression.exe ..\tests\regression.cpp ..\traffic.cpp ..\update.cpp /link windowsapp.lib bcrypt.lib winhttp.lib
if errorlevel 1 exit /b 2
KeeperRegression.exe
set "result=%errorlevel%"
popd
exit /b %result%
:panelTests
cl /nologo /O2 /MT /EHsc /std:c++20 /utf-8 /W4 /external:anglebrackets /external:W0 /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 /FeKeeperPanelTests.exe ..\tests\panel_paint.cpp ..\panel.cpp ..\panel_tools.cpp ..\privacy.cpp ..\privacy_guard.cpp ..\privacy_image.cpp ..\render.cpp /link keeper.res /MANIFEST:EMBED user32.lib gdi32.lib advapi32.lib windowsapp.lib
if errorlevel 1 exit /b 2
KeeperPanelTests.exe
set "result=%errorlevel%"
popd
exit /b %result%
