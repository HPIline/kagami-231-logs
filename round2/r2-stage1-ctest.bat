@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
cd /d E:\kagami
ctest --test-dir build/msvc-dev -LE "gpu|live|display" --output-on-failure > E:\kagami\reports\ctest-cpu-r2-final.log 2>&1
echo CTEST_CPU_FINAL_EXIT=%ERRORLEVEL% > E:\kagami\reports\r2-stage1-ctest-summary.txt
echo DONE >> E:\kagami\reports\r2-stage1-ctest-summary.txt
endlocal
