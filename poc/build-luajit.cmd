@echo off
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
if not defined vs exit /b 1
call "%vs%\VC\Auxiliary\Build\vcvarsall.bat" %~1 || exit /b 1
cd /d "%~2\src" || exit /b 1
set "CL=/MT"
call msvcbuild.bat static
exit /b %errorlevel%
