@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
cmake --build --preset msvc-dev -- -k 0 > E:\kagami\reports\build-msvc-dev-r2-retry.log 2>&1
echo BUILD_RETRY_EXIT=%ERRORLEVEL% > E:\kagami\reports\r2-stage1-rebuild-summary.txt
echo R2_STAGE1_REBUILD_DONE >> E:\kagami\reports\r2-stage1-rebuild-summary.txt
endlocal
