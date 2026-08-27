@echo off
setlocal

set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
set "CMAKE=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "BUILD_DIR=%~dp0build"
set "EXE=%BUILD_DIR%\src\daw_gui.exe"

if not exist "%VCVARS%" (
    echo [ERRORE] vcvars64.bat non trovato: %VCVARS%
    exit /b 1
)
if not exist "%CMAKE%" (
    echo [ERRORE] cmake.exe non trovato: %CMAKE%
    exit /b 1
)

call "%VCVARS%" >nul
if errorlevel 1 (
    echo [ERRORE] Impossibile inizializzare l'ambiente Visual Studio.
    exit /b 1
)

echo === Compilazione daw_gui ===
"%CMAKE%" --build "%BUILD_DIR%" --target daw_gui -j 4
if errorlevel 1 (
    echo [ERRORE] Compilazione fallita.
    exit /b 1
)

if not exist "%EXE%" (
    echo [ERRORE] Eseguibile non trovato: %EXE%
    exit /b 1
)

echo === Avvio daw_gui ===
start "" "%EXE%"

endlocal
