@echo off
REM ============================================================
REM  Crema Cloud - Desktop (Windows) SIN hot reload
REM  Compila y ejecuta la version de escritorio de forma estandar.
REM ============================================================
cd /d "%~dp0"
call gradlew.bat :desktopApp:run %*
