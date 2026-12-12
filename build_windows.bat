@echo off
echo Configuring Beat FX VST3 (JUCE 8)...
cmake -B build
if errorlevel 1 goto :err

echo Building Beat FX VST3 (Release)...
cmake --build build --config Release --target BeatFX_VST3
if errorlevel 1 goto :err

echo.
echo Build succeeded!
echo Output VST3: build\BeatFX_artefacts\Release\VST3\Beat FX.vst3
pause
exit /b 0

:err
echo.
echo Build failed! Check that CMake, Git, and Visual Studio C++ Build Tools are installed.
pause
exit /b 1
