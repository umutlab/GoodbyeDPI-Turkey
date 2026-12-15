@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ERRORLEVEL="
echo Yalnizca GoodbyeDPI hizmeti kaldirilacak. Paylasilan suruculer korunacak.
echo Yonetici izni gerekir. Iptal etmek icin pencereyi kapatin.
pause

"%SystemRoot%\System32\sc.exe" stop GoodbyeDPI
set "rc=%errorlevel%"
if "%rc%"=="1060" goto absent
if "%rc%"=="1072" goto pending
if "%rc%"=="1062" goto remove
if not "%rc%"=="0" goto failed

:remove
"%SystemRoot%\System32\sc.exe" delete GoodbyeDPI
set "rc=%errorlevel%"
if "%rc%"=="1060" goto absent
if "%rc%"=="1072" goto pending
if not "%rc%"=="0" goto failed

:pending
echo Hizmet silinmek uzere isaretlendi. Acik hizmet pencerelerini kapatin.
echo Gerekirse Windows'u yeniden baslatin.
goto done

:absent
echo GoodbyeDPI hizmeti zaten yok.

:done
pause
exit /b 0

:failed
echo Islem tamamlanamadi. Windows hata kodu: %rc%
if "%rc%"=="5" echo Dosyayi yonetici olarak calistirin.
pause
exit /b %rc%
