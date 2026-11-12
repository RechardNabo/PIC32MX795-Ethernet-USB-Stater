@echo off
setlocal
set "PATH=C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin;C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin;C:\Program Files\Microchip\xc32\v5.10\bin;%PATH%"
cd /d "C:\Users\rnabo\Desktop\RM-projects\PIC32MX795-Ethernet-USB-Stater\PIC32_ETH_Kit.X"
if "%~1"=="clobber" (
  "C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin\make.exe" -f nbproject\Makefile-default.mk SUBPROJECTS= clobber
)
"C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin\make.exe" -f nbproject\Makefile-default.mk SUBPROJECTS= %*
exit /b %ERRORLEVEL%
