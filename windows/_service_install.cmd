@echo off
rem Shared installer. Do not run directly: the service_install_*.cmd files set
rem GDPI_ARGS and GDPI_DESC and call this file.
rem
rem The service runs as LocalSystem. The files are copied to Program Files so
rem that a standard user cannot replace the exe or dll it loads, and so that
rem moving or deleting the extracted folder does not break the service.
setlocal EnableExtensions DisableDelayedExpansion
set "ERRORLEVEL="
set SC="%SystemRoot%\System32\sc.exe"
set "SYS=%SystemRoot%\System32"

if not defined GDPI_DESC (
    echo Bu dosyayi dogrudan calistirmayin. service_install_ ile baslayan dosyalari kullanin.
    pause
    exit /b 1
)

set "ARCH=x86"
if /i "%PROCESSOR_ARCHITECTURE%"=="AMD64" set "ARCH=x86_64"
if /i "%PROCESSOR_ARCHITEW6432%"=="AMD64" set "ARCH=x86_64"
if /i "%PROCESSOR_ARCHITECTURE%"=="ARM64" goto arm
if /i "%PROCESSOR_ARCHITEW6432%"=="ARM64" goto arm

set "SRC=%~dp0%ARCH%"
set "BASE=%ProgramFiles%"
if defined ProgramW6432 set "BASE=%ProgramW6432%"
set "DEST=%BASE%\GoodbyeDPI-Turkey\%ARCH%"
set "DRIVER=WinDivert32.sys"
if "%ARCH%"=="x86_64" set "DRIVER=WinDivert64.sys"

echo %GDPI_DESC%
echo.
echo GoodbyeDPI hizmeti kurulacak. Yonetici izni gerekir:
echo Sag Tik - Yonetici Olarak Calistir.
if defined GDPI_MANUAL_DNS (
    echo Kurulumdan sonra Windows ayarlarindan DNS degistirmeyi unutmayin.
    echo DNS degisikliginin ardindan bilgisayarinizi yeniden baslatin.
)
echo Devam etmek icin bir tusa basin. Iptal icin pencereyi kapatin.
pause

"%SYS%\reg.exe" query "HKU\S-1-5-19" >nul 2>&1
if errorlevel 1 goto notadmin

for %%F in (goodbyedpi.exe WinDivert.dll %DRIVER%) do (
    if not exist "%SRC%\%%F" (
        echo Dosya bulunamadi: "%SRC%\%%F"
        goto missing
    )
)

rem Remove the previous service and wait until Windows has really deleted it.
rem Creating it again earlier fails with error 1072.
%SC% stop GoodbyeDPI >nul 2>&1
%SC% delete GoodbyeDPI >nul 2>&1
set /a tries=0
:waitgone
%SC% query GoodbyeDPI >nul 2>&1
if "%errorlevel%"=="1060" goto gone
set /a tries+=1
if %tries% geq 30 goto pending
call :sleep 1
goto waitgone

:gone
if not exist "%DEST%\" mkdir "%DEST%"
if not exist "%DEST%\" goto copyfailed
for %%F in (goodbyedpi.exe WinDivert.dll %DRIVER%) do (
    call :install "%%F"
    if errorlevel 1 goto copyfailed
)

%SC% create GoodbyeDPI binPath= "\"%DEST%\goodbyedpi.exe\" %GDPI_ARGS%" start= auto
if errorlevel 1 goto createfailed
%SC% description GoodbyeDPI "%GDPI_DESC%" >nul
rem Restart after a crash or an unexpected stop, for example a driver error.
%SC% failure GoodbyeDPI reset= 86400 actions= restart/5000/restart/30000/restart/60000 >nul
%SC% failureflag GoodbyeDPI 1 >nul
%SC% start GoodbyeDPI >nul
if errorlevel 1 goto startfailed
call :sleep 4
%SC% query GoodbyeDPI | "%SYS%\findstr.exe" /c:"RUNNING" >nul
if errorlevel 1 goto startfailed

echo.
echo Hizmet kuruldu ve calisiyor. Bilgisayar her acildiginda otomatik baslar.
echo Kurulum yeri: "%DEST%"
echo Kaldirmak icin service_remove.cmd dosyasini yonetici olarak calistirin.
pause
exit /b 0

rem Copy one file unless an identical one is already there. WinDivert keeps its
rem driver loaded until reboot, so overwriting the same .sys would fail.
:install
set /a copytries=0
:copyagain
"%SYS%\fc.exe" /b "%SRC%\%~1" "%DEST%\%~1" >nul 2>&1
if not errorlevel 1 exit /b 0
copy /b /y "%SRC%\%~1" "%DEST%\%~1" >nul 2>&1
if not errorlevel 1 exit /b 0
set /a copytries+=1
if %copytries% geq 5 (
    echo Kopyalanamadi: %~1
    exit /b 1
)
call :sleep 1
goto copyagain

:sleep
set /a pings=%1+1
"%SYS%\ping.exe" -n %pings% 127.0.0.1 >nul
exit /b 0

:arm
echo ARM64 islemcili Windows desteklenmiyor: WinDivert surucusunun ARM64 surumu yok.
goto fail

:notadmin
echo Yonetici izni yok. Dosyaya sag tiklayip Yonetici Olarak Calistir secenegini secin.
goto fail

:missing
echo ZIP dosyasinin tamamini bir klasore cikarin ve oradan calistirin.
echo Dosya cikardiktan sonra kaybolduysa antivirus koruma gecmisini kontrol edin.
goto fail

:pending
echo Eski hizmet silinmeyi bekliyor. Acik Hizmetler pencerelerini kapatin
echo veya bilgisayari yeniden baslatip bu dosyayi tekrar calistirin.
goto fail

:copyfailed
echo Dosyalar "%DEST%" klasorune kopyalanamadi.
echo Bilgisayari yeniden baslatip bu dosyayi tekrar calistirin.
goto fail

:createfailed
echo Hizmet olusturulamadi. Bilgisayari yeniden baslatip tekrar deneyin.
goto fail

:startfailed
echo Hizmet kuruldu ama calismiyor.
echo Hatayi gormek icin ayni yontemin turkey_dnsredir dosyasini calistirin.
goto fail

:fail
pause
exit /b 1
