@echo off
rem Installs catberry.exe and catberry-gui.exe (the window) for the current user into %LOCALAPPDATA%\Programs\catberry,
rem the folder shared by all catberry programs, and adds it to the user PATH.
rem No administrator rights needed.
setlocal
set "EXE=catberry.exe"
set "DEST=%LOCALAPPDATA%\Programs\catberry"

if not exist "%~dp0%EXE%" (
    echo %EXE% must be in the same folder as install.bat.
    pause
    exit /b 1
)

if not exist "%DEST%" mkdir "%DEST%"
copy /y "%~dp0%EXE%" "%DEST%\%EXE%" >nul
if errorlevel 1 (
    echo Could not copy %EXE%. Close any open catberry windows and try again.
    pause
    exit /b 1
)
if exist "%~dp0catberry-gui.exe" (
    copy /y "%~dp0catberry-gui.exe" "%DEST%\catberry-gui.exe" >nul
    if errorlevel 1 (
        echo Could not copy catberry-gui.exe. Close the Catberry window and try again.
        pause
        exit /b 1
    )
)

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$dir = Join-Path $env:LOCALAPPDATA 'Programs\catberry';" ^
  "$path = [Environment]::GetEnvironmentVariable('Path', 'User');" ^
  "$parts = @($path -split ';' | Where-Object { $_ -ne '' });" ^
  "if ($parts -notcontains $dir) { [Environment]::SetEnvironmentVariable('Path', (($parts + $dir) -join ';'), 'User'); 'Added catberry to your PATH.' } else { 'catberry is already on your PATH.' }"

rem A Start Menu entry, so "Catberry" is found by the taskbar search.
if exist "%DEST%\catberry-gui.exe" powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$exe = Join-Path $env:LOCALAPPDATA 'Programs\catberry\catberry-gui.exe';" ^
  "$lnk = Join-Path ([Environment]::GetFolderPath('Programs')) 'Catberry.lnk';" ^
  "$s = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk);" ^
  "$s.TargetPath = $exe; $s.WorkingDirectory = Split-Path $exe; $s.Description = 'Install, update and open the catberry tools';" ^
  "$s.Save(); 'Added Catberry to the Start menu.'"

echo.
echo Installed %EXE% to %DEST%
echo Open Catberry from the Start menu, or a NEW terminal and run:  catberry -gui   (or catberry -help)
echo Then install the tools you want: catberry-ac-windows.zip and catberry-mtools-windows.zip.
echo.
pause
