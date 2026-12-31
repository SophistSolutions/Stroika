@echo off
rem DEPRECATED since Stroika v3.0d27: nothing of Stroika's runs it (its Visual Studio project files did, before Stroika v3.0d26)
setlocal
for /f "tokens=4-5 delims=. " %%i in ('ver') do set VERSION=%%i.%%j
echo %version%
endlocal