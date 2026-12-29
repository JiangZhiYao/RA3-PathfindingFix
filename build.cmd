@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if /i "%VSCMD_ARG_TGT_ARCH%"=="x86" goto build
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
set "installDir="

for /f "usebackq delims=" %%I in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "installDir=%%I"
if not defined installDir goto missing
call "%installDir%\VC\Auxiliary\Build\vcvars32.bat" || exit /b 1
:build
if not exist dist mkdir dist
if not exist work mkdir work
copy /y config\PathfindingFix.ini dist\PathfindingFix.ini >nul || exit /b 1
cl /nologo /W4 /WX /O2 /MT /EHsc /std:c++17 /LD /utf-8 /Fo:work\Plugin.obj src\Plugin.cpp /link /MACHINE:X86 /DYNAMICBASE /NXCOMPAT /OUT:dist\PathfindingFix.asi /IMPLIB:work\PathfindingFix.lib /MAP:work\plugin.map
if errorlevel 1 exit /b 1
cl /nologo /W4 /WX /O2 /MT /EHsc /std:c++17 /utf-8 /Fo:work\Tests.obj tests\Tests.cpp /link /OUT:work\Tests.exe
if errorlevel 1 exit /b 1
work\Tests.exe
if errorlevel 1 exit /b 1
cl /nologo /W4 /WX /O2 /MT /EHsc /std:c++17 /utf-8 /Fo:work\Adapter.obj tests\Adapter.cpp /link /BASE:0x400000 /OPT:NOREF /FIXED /DYNAMICBASE:NO /OUT:work\Adapter.exe /IMPLIB:work\Adapter.lib
if errorlevel 1 exit /b 1
if "%~1"=="" (
    work\Adapter.exe
) else (
    work\Adapter.exe "%~f1"
)
if errorlevel 1 exit /b 1
echo Build and tests passed. See dist\PathfindingFix.asi
exit /b 0
:missing
echo Install Visual Studio 2022 Desktop development with C++ or run from an x86 Developer Command Prompt. 1>&2
exit /b 1
