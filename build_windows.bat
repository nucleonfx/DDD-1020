@echo off
REM Builds the Windows plugin. Needs Visual Studio 2022 (Desktop development with C++), CMake 3.22 or later, and Git.
REM Add -DJUCE_DIR=C:\path\to\JUCE to the first command to use a copy of JUCE you already have.
cmake -S . -B build -A x64
if errorlevel 1 exit /b 1
cmake --build build --config Release --target DDD1020_VST3 --parallel
if errorlevel 1 exit /b 1
echo Done: build\DDD1020_artefacts\Release\VST3\DDD-1020 Dual Delay.vst3
