@echo off
chcp 65001 >nul
setlocal EnableDelayedExpansion
rem Double-click: downloads JUCE, builds Glimt and puts Glimt.vst3 into the output folder (Windows)
cd /d "%~dp0"

echo === Glimt: сборка VST3 для Windows ===
echo.

rem --- Visual Studio (C++ compiler) ---
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto novs
set "VSVER="
for /f "usebackq delims=" %%v in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property catalog_productLineVersion`) do set "VSVER=%%v"
if "%VSVER%"=="" goto novs
set "GEN=Visual Studio 17 2022"
if "%VSVER%"=="2019" set "GEN=Visual Studio 16 2019"
echo Найден Visual Studio %VSVER%

rem --- CMake: the installed one, or a portable copy in tools\ ---
set "CMAKE=cmake"
where cmake >nul 2>nul
if errorlevel 1 (
    set "CMAKE=%CD%\tools\cmake\bin\cmake.exe"
    if not exist "!CMAKE!" (
        echo Скачиваю CMake...
        if not exist tools mkdir tools
        powershell -NoProfile -ExecutionPolicy Bypass -Command "$ProgressPreference='SilentlyContinue'; Invoke-WebRequest -Uri 'https://github.com/Kitware/CMake/releases/download/v3.30.5/cmake-3.30.5-windows-x86_64.zip' -OutFile 'tools\cmake.zip'; Expand-Archive -Path 'tools\cmake.zip' -DestinationPath 'tools' -Force; Rename-Item 'tools\cmake-3.30.5-windows-x86_64' 'cmake'; Remove-Item 'tools\cmake.zip'"
        if not exist "!CMAKE!" (
            echo Не удалось скачать CMake.
            pause
            exit /b 1
        )
    )
)

echo Собираю (в первый раз скачивается JUCE, это несколько минут)...
"%CMAKE%" -B build-win -G "%GEN%" -A x64
if errorlevel 1 (
    echo Ошибка настройки, пришли текст выше.
    pause
    exit /b 1
)
"%CMAKE%" --build build-win --config Release --parallel
if errorlevel 1 (
    echo Ошибка сборки, пришли текст выше.
    pause
    exit /b 1
)

if exist output rmdir /s /q output
mkdir output
xcopy /e /i /q /y "build-win\Glimt_artefacts\Release\VST3\Glimt.vst3" "output\Glimt.vst3" >nul

echo.
echo Готово: output\Glimt.vst3
echo Скопируй папку Glimt.vst3 в C:\Program Files\Common Files\VST3\ и сделай Re-scan в REAPER.
start "" "%CD%\output"
pause
exit /b 0

:novs
echo Нужен компилятор C++ от Microsoft (бесплатный).
echo Установи "Build Tools for Visual Studio 2022" и при установке отметь
echo "Desktop development with C++" (Разработка классических приложений на C++):
echo https://visualstudio.microsoft.com/visual-cpp-build-tools/
echo Потом запусти этот файл ещё раз.
start "" "https://visualstudio.microsoft.com/visual-cpp-build-tools/"
pause
exit /b 1
