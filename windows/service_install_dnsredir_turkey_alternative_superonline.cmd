@echo off
rem DNS adresini veya portunu degistirmek icin GDPI_ARGS satirini duzenleyin.
setlocal EnableExtensions DisableDelayedExpansion
set "GDPI_DESC=Turkiye icin DNS zorlamasini kaldirir. Alternatif Metod"
set "GDPI_ARGS=--set-ttl 3"
set "GDPI_MANUAL_DNS=1"
rem No "call" here: it would misread ^ or % in the folder path.
"%~dp0_service_install.cmd"
