@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 || exit /b 1
set "PATH=C:\Program Files\LLVM\bin;%PATH%"
clang-cl --version || exit /b 1
cmake -S . -B build/windows -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DTERMAGE_BUILD_SAMPLES=ON -DCMAKE_INSTALL_PREFIX="%CD%\build\windows-install" || exit /b 1
cmake --build build/windows || exit /b 1
ctest --test-dir build/windows --output-on-failure || exit /b 1
cmake --install build/windows || exit /b 1
dumpbin /exports build\windows\termage.dll > build\windows\exports.txt || exit /b 1
powershell -NoProfile -Command "$exports = Get-Content build/windows/exports.txt -Raw; $missing = Get-Content scripts/abi-baseline.txt | Where-Object { $exports -notmatch ('\b' + [regex]::Escape($_) + '\b') }; if ($missing) { $missing; exit 1 }" || exit /b 1
rem Use the Visual Studio C++ compiler with its matching standard library headers.
cmake -S tests/install-consumer -B build/windows-consumer -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_PREFIX_PATH="%CD%\build\windows-install" || exit /b 1
cmake --build build/windows-consumer || exit /b 1
set "PATH=%CD%\build\windows-install\bin;%PATH%"
ctest --test-dir build/windows-consumer --output-on-failure || exit /b 1
cmake -S . -B build/windows-debug -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Debug || exit /b 1
cmake --build build/windows-debug || exit /b 1
ctest --test-dir build/windows-debug --output-on-failure || exit /b 1
