@echo off
rem DNS adresini veya portunu degistirmek icin GDPI_ARGS satirini duzenleyin.
setlocal EnableExtensions DisableDelayedExpansion
set "GDPI_DESC=Turkiye icin DNS zorlamasini kaldirir. Alternatif Metod 3"
set "GDPI_ARGS=--set-ttl 3 --dns-addr 77.88.8.8 --dns-port 1253 --dnsv6-addr 2a02:6b8::feed:0ff --dnsv6-port 1253"
set "GDPI_MANUAL_DNS="
rem No "call" here: it would misread ^ or % in the folder path.
"%~dp0_service_install.cmd"
