Beat FX (By: M32 Producciones) - Windows VST3 Build Instructions

1. GitHub Actions (Recommended):
   - Upload all files from this folder to a GitHub repository.
   - If uploading via browser skips ".github", go to Actions -> "set up a workflow yourself"
     and paste the contents of ".github/workflows/build.yml" into ".github/workflows/main.yml".
   - Once the workflow finishes green, download "BeatFX-VST3-Windows".
   - If the extracted folder contains "Contents\" directly, rename the folder to "Beat FX.vst3".
   - Copy "Beat FX.vst3" into: C:\Program Files\Common Files\VST3

2. Local Windows Build:
   - Requires Visual Studio 2022/2026 (Desktop C++), CMake, and Git.
   - Double-click build_windows.bat.
