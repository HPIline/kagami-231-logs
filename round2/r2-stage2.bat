@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
set "KAGAMI_REQUIRE_GPU=1"
echo === r2 stage2 summary === > E:\kagami\reports\r2-stage2-summary.txt
ctest --test-dir build/msvc-dev -L gpu -LE "perf|stress|display|live" -j1 --output-on-failure --timeout 3600 > E:\kagami\reports\ctest-gpu-r2.log 2>&1
echo CTEST_GPU_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage2-summary.txt
echo R2_STAGE2_DONE >> E:\kagami\reports\r2-stage2-summary.txt
endlocal
