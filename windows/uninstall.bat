@echo off
rem Removes catberry-spotifyao.exe from %LOCALAPPDATA%\Programs\catberry.
rem First puts Spotify's own shortcuts back. Imported songs in Music\spotifyao are kept.
setlocal
set "EXE=%LOCALAPPDATA%\Programs\catberry\catberry-spotifyao.exe"
if exist "%EXE%" "%EXE%" remove
if exist "%EXE%" del /f "%EXE%"
echo Removed catberry-spotifyao.exe
echo Your imported songs are still in %USERPROFILE%\Music\spotifyao.
pause
