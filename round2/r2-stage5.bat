@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
echo === r2 stage5 summary === > E:\kagami\reports\r2-stage5-summary.txt
build\msvc-release\apps\kagami_mirror0.exe --offscreen --assets build/msvc-dev/assets/mirror0 --scene mirror0 --capture captures/mirror0 --frames 256 > E:\kagami\reports\capture-mirror0-r2.log 2>&1
echo CAPTURE_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage5-summary.txt
echo R2_STAGE5_DONE >> E:\kagami\reports\r2-stage5-summary.txt
endlocal
