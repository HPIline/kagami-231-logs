@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > NUL 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
set "FC=-DFETCHCONTENT_SOURCE_DIR_KAGAMI_SLANG=E:/kagami/deps/kagami_slang -DFETCHCONTENT_SOURCE_DIR_KAGAMI_DOCTEST=E:/kagami/deps/kagami_doctest -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VULKAN_HEADERS=E:/kagami/deps/kagami_vulkan_headers -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VOLK=E:/kagami/deps/kagami_volk -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VMA=E:/kagami/deps/kagami_vma -DFETCHCONTENT_SOURCE_DIR_KAGAMI_CGLTF=E:/kagami/deps/kagami_cgltf -DFETCHCONTENT_SOURCE_DIR_KAGAMI_MESHOPTIMIZER=E:/kagami/deps/kagami_meshoptimizer -DFETCHCONTENT_SOURCE_DIR_KAGAMI_STB=E:/kagami/deps/kagami_stb -DFETCHCONTENT_SOURCE_DIR_KAGAMI_YYJSON=E:/kagami/deps/kagami_yyjson -DFETCHCONTENT_SOURCE_DIR_KAGAMI_XXHASH=E:/kagami/deps/kagami_xxhash -DFETCHCONTENT_SOURCE_DIR_KAGAMI_JOLT=E:/kagami/deps/kagami_jolt -DFETCHCONTENT_SOURCE_DIR_KAGAMI_LUAU=E:/kagami/deps/kagami_luau -DFETCHCONTENT_SOURCE_DIR_KAGAMI_HARFBUZZ=E:/kagami/deps/kagami_harfbuzz -DFETCHCONTENT_SOURCE_DIR_KAGAMI_SHEENBIDI=E:/kagami/deps/kagami_sheenbidi -DFETCHCONTENT_SOURCE_DIR_KAGAMI_MSDFGEN=E:/kagami/deps/kagami_msdfgen -DFETCHCONTENT_SOURCE_DIR_KAGAMI_LIBUNIBREAK=E:/kagami/deps/kagami_libunibreak -DFETCHCONTENT_SOURCE_DIR_KAGAMI_IMGUI=E:/kagami/deps/kagami_imgui"
echo === r2 stage4 summary === > E:\kagami\reports\r2-stage4-summary.txt
cmake -S . -B build/msvc-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl %FC% > E:\kagami\reports\configure-msvc-release-r2.log 2>&1
echo CONFIGURE_REL_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage4-summary.txt
cmake --build build/msvc-release --target kagami_mirror0 kagami_cook kagami_renderer_gpu_tests > E:\kagami\reports\build-msvc-release-r2.log 2>&1
echo BUILD_REL_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage4-summary.txt
build\msvc-release\apps\kagami_mirror0.exe --perf --frames 400 --assets build/msvc-dev/assets/mirror0 > E:\kagami\reports\perf-8gb-r2.log 2>&1
echo PERF_8GB_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage4-summary.txt
build\msvc-release\apps\kagami_mirror0.exe --perf --frames 400 --memory 12gb --assets build/msvc-dev/assets/mirror0 > E:\kagami\reports\perf-12gb-r2.log 2>&1
echo PERF_12GB_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage4-summary.txt
set "KAGAMI_REQUIRE_GPU=1"
ctest --test-dir build/msvc-release -R "renderer.gpu.perf" -V > E:\kagami\reports\perf-ui-r2.log 2>&1
echo PERF_UI_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage4-summary.txt
echo R2_STAGE4_DONE >> E:\kagami\reports\r2-stage4-summary.txt
endlocal
