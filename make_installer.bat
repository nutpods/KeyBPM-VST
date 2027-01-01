@echo off
cd /d "%~dp0"
cmake -B build -A x64 || goto fail
cmake --build build --config Release || goto fail
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LocalAppData%\Programs\Inno Setup 6\ISCC.exe"
"%ISCC%" installer.iss || goto fail
echo Done. Your installer is installer\KeyBpm-Setup.exe
pause
exit /b 0
:fail
echo Something failed. Copy the messages above.
pause
exit /b 1
