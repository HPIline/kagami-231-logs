@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
echo === r2 stage6 summary === > E:\kagami\reports\r2-stage6-summary.txt
cmake --build build/msvc-release --target kagami_stress7b_assets > E:\kagami\reports\build-stress7b-assets-r2.log 2>&1
echo BUILD_STRESS_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage6-summary.txt
build\msvc-release\apps\kagami_mirror0.exe --perf --frames 2060 --camera-path walk --assets build/msvc-release/assets/stress7b --scene stress7b > E:\kagami\reports\perf-stress7b-r2.log 2>&1
echo PERF_STRESS_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage6-summary.txt
echo R2_STAGE6_DONE >> E:\kagami\reports\r2-stage6-summary.txt
endlocal
