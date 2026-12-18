@echo off
rem Removes catberry-spotifyao.exe from %LOCALAPPDATA%\Programs\catberry.
rem Run "catberry-spotifyao remove" first to put the normal Spotify shortcut back.
setlocal
set "EXE=%LOCALAPPDATA%\Programs\catberry\catberry-spotifyao.exe"
if exist "%EXE%" del /f "%EXE%"
echo Removed catberry-spotifyao.exe
pause
