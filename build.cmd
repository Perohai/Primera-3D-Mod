@echo off
setlocal
call "%~dp0msvc-env.cmd"
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not defined PRIMERA_OUTPUT_DIR if defined BS220_OUTPUT_DIR set "PRIMERA_OUTPUT_DIR=%BS220_OUTPUT_DIR%"
if not defined PRIMERA_OUTPUT_DIR set "PRIMERA_OUTPUT_DIR=bin"
if not exist "%PRIMERA_OUTPUT_DIR%" mkdir "%PRIMERA_OUTPUT_DIR%"
if /I "%~1"=="--code-only" goto compile
call :find_python
if errorlevel 1 exit /b 1
%PRIMERA_PYTHON_CMD% compile_geometry.py
if errorlevel 1 exit /b 1
:compile
if not exist "character_layers.generated.h" (
    echo Missing character layer metadata. Run build.cmd without --code-only to generate it.
    exit /b 1
)
if not exist "clothing_presets.generated.h" (
    echo Missing clothing preset metadata. Run compile_clothing_presets.py or build.cmd without --code-only first.
    exit /b 1
)
if not exist "hair_eye_cover.generated.h" (
    echo Missing exact hair face-cover metadata. Run build.cmd without --code-only first.
    exit /b 1
)
call views-resource.cmd
if errorlevel 1 exit /b 1
call %PRIMERA_CXX% /nologo /W4 /O2 /std:c++17 /EHsc /LD /MT probe.cpp volume.cpp first_person.cpp /Fe"%PRIMERA_OUTPUT_DIR%\scene_probe.dll" /Fo"%PRIMERA_OUTPUT_DIR%\\" /link /OUT:"%PRIMERA_OUTPUT_DIR%\scene_probe.dll" "%PRIMERA_OUTPUT_DIR%\views.res" d3d9.lib d3dcompiler.lib user32.lib
if errorlevel 1 exit /b 1
call %PRIMERA_CXX% /nologo /W4 /O2 /EHsc /MT launch.cpp /Fe"%PRIMERA_OUTPUT_DIR%\launch.exe" /Fo"%PRIMERA_OUTPUT_DIR%\launch.obj" /link user32.lib
if errorlevel 1 exit /b 1
call build-launcher.cmd
exit /b %errorlevel%

:find_python
if not defined PRIMERA_PYTHON if exist "..\Primera\tools\bootstrap\.cache\python-3.11.0\python.exe" set "PRIMERA_PYTHON=%~dp0..\Primera\tools\bootstrap\.cache\python-3.11.0\python.exe"
if defined PRIMERA_PYTHON (
    set "PRIMERA_PYTHON_CMD=%PRIMERA_PYTHON%"
    if exist "%PRIMERA_PYTHON%" set PRIMERA_PYTHON_CMD="%PRIMERA_PYTHON%"
    exit /b 0
)
python -c "import sys" >nul 2>nul
if not errorlevel 1 set "PRIMERA_PYTHON_CMD=python" & exit /b 0
py -3 -c "import sys" >nul 2>nul
if not errorlevel 1 set "PRIMERA_PYTHON_CMD=py -3" & exit /b 0
echo Python 3 with Pillow is required. Set PRIMERA_PYTHON to python.exe.
exit /b 1
