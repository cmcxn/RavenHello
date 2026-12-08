@echo off
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
if not defined vs exit /b 1
call "%vs%\VC\Auxiliary\Build\vcvarsall.bat" %~1 || exit /b 1
cd /d "%~2\src" || exit /b 1
rem _CL_ appends /MT after LuaJIT's /MD flag, also for its utility programs.
set "_CL_=/MT"
call msvcbuild.bat
exit /b %errorlevel%
