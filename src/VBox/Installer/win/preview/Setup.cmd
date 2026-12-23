@echo off
setlocal
set "dst=%ProgramFiles%\LibreBoxVM"
fltmc >nul 2>&1 || (echo Run Setup.cmd as administrator.& exit /b 1)
if exist "%dst%" (echo Destination already exists.& exit /b 2)
for %%k in (VirtualBox.VirtualBox VirtualBox.VirtualBoxClient) do (
 reg query "HKCR\%%k" >nul 2>&1 && (echo Existing VirtualBox registration found.& exit /b 3)
)
mkdir "%dst%" || exit /b 4
robocopy "%~dp0app" "%dst%" /E /XJ /R:1 /W:1 /NFL /NDL
if errorlevel 8 exit /b 5
cd /d "%dst%" || exit /b 6
VBoxSVC.exe /RegServer || exit /b 7
%SystemRoot%\System32\regsvr32.exe /s "%dst%\VBoxC.dll" || exit /b 8
%SystemRoot%\System32\regsvr32.exe /s "%dst%\VBoxProxyStub.dll" || exit /b 9
rem Makes "libreboxvm" work from the Run dialog and with the start command.
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\libreboxvm.exe" /ve /d "%dst%\LibreBoxVM.exe" /f >nul || exit /b 10
powershell -NoProfile -Command "$s = (New-Object -ComObject WScript.Shell).CreateShortcut($env:ProgramData + '\Microsoft\Windows\Start Menu\Programs\LibreBoxVM.lnk'); $s.TargetPath = $env:dst + '\LibreBoxVM.exe'; $s.WorkingDirectory = $env:dst; $s.Save()" || exit /b 11
echo Installed in "%dst%". Open LibreBoxVM from the Start menu as a regular user.
exit /b 0
