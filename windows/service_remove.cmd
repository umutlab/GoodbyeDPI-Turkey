@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ERRORLEVEL="
set SC="%SystemRoot%\System32\sc.exe"
set "BASE=%ProgramFiles%"
if defined ProgramW6432 set "BASE=%ProgramW6432%"
set "DEST=%BASE%\GoodbyeDPI-Turkey"
echo Yalnizca GoodbyeDPI hizmeti kaldirilacak. Paylasilan suruculer korunacak.
echo Yonetici izni gerekir. Iptal etmek icin pencereyi kapatin.
pause

%SC% stop GoodbyeDPI
set "rc=%errorlevel%"
if "%rc%"=="1060" goto absent
if "%rc%"=="1072" goto pending
if "%rc%"=="1062" goto remove
if not "%rc%"=="0" goto failed

:remove
%SC% delete GoodbyeDPI
set "rc=%errorlevel%"
if "%rc%"=="1060" goto absent
if "%rc%"=="1072" goto pending
if not "%rc%"=="0" goto failed

rem The service stops asynchronously. Wait until Windows has deleted it.
set /a tries=0
:waitgone
%SC% query GoodbyeDPI >nul 2>&1
if "%errorlevel%"=="1060" goto gone
set /a tries+=1
if %tries% geq 20 goto pending
"%SystemRoot%\System32\ping.exe" -n 2 127.0.0.1 >nul
goto waitgone

:gone
echo GoodbyeDPI hizmeti kaldirildi.
goto files

:absent
echo GoodbyeDPI hizmeti zaten yok.

rem Delete only the files the installer copied.
rem Skip this if the ZIP itself was extracted there.
:files
if /i "%~dp0"=="%DEST%\" goto done
if not exist "%DEST%\" goto done
for %%A in (x86 x86_64) do (
    for %%F in (goodbyedpi.exe WinDivert.dll WinDivert32.sys WinDivert64.sys) do (
        if exist "%DEST%\%%A\%%F" del /f /q "%DEST%\%%A\%%F" >nul 2>&1
    )
    if exist "%DEST%\%%A\" rmdir "%DEST%\%%A" 2>nul
)
rmdir "%DEST%" 2>nul
if exist "%DEST%\" (
    echo Bazi dosyalar hala kullanimda. Bilgisayari yeniden baslattiktan sonra
    echo bu dosyayi tekrar calistirin veya su klasoru silin: "%DEST%"
)
goto done

:pending
echo Hizmet silinmek uzere isaretlendi. Acik hizmet pencerelerini kapatin.
echo Gerekirse Windows'u yeniden baslatin, sonra bu dosyayi tekrar calistirin.

:done
pause
exit /b 0

:failed
echo Islem tamamlanamadi. Windows hata kodu: %rc%
if "%rc%"=="5" echo Dosyayi yonetici olarak calistirin.
pause
exit /b %rc%
