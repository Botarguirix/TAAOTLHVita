@echo off
rem Doble clic: prepara los datos para la PS Vita desde tu copia de Steam (tools\convertir\convertir.ps1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\convertir\convertir.ps1" %*
echo.
pause
