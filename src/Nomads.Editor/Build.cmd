@echo off
setlocal
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0"
if not "%~1"=="" (
    set "PATH=%~1;%~2;%PATH%"
    goto compile
)
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
:compile
cd /d "%~dp0..\Layers\xrRenderPC_R4" || exit /b 1
cl.exe @"%~dp0compile.rsp" || exit /b 1
cd /d "%~dp0..\xrEngine" || exit /b 1
link.exe @"%~dp0link.rsp" || exit /b 1
