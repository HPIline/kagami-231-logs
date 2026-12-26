@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" > E:\kagami\reports\r2-stage1-vcvars.log 2>&1
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "VULKAN_SDK=C:\VulkanSDK\1.4.363.1"
set "PATH=%PATH%;C:\VulkanSDK\1.4.363.1\Bin"
cd /d E:\kagami
set "FC=-DFETCHCONTENT_SOURCE_DIR_KAGAMI_SLANG=E:/kagami/deps/kagami_slang -DFETCHCONTENT_SOURCE_DIR_KAGAMI_DOCTEST=E:/kagami/deps/kagami_doctest -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VULKAN_HEADERS=E:/kagami/deps/kagami_vulkan_headers -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VOLK=E:/kagami/deps/kagami_volk -DFETCHCONTENT_SOURCE_DIR_KAGAMI_VMA=E:/kagami/deps/kagami_vma -DFETCHCONTENT_SOURCE_DIR_KAGAMI_CGLTF=E:/kagami/deps/kagami_cgltf -DFETCHCONTENT_SOURCE_DIR_KAGAMI_MESHOPTIMIZER=E:/kagami/deps/kagami_meshoptimizer -DFETCHCONTENT_SOURCE_DIR_KAGAMI_STB=E:/kagami/deps/kagami_stb -DFETCHCONTENT_SOURCE_DIR_KAGAMI_YYJSON=E:/kagami/deps/kagami_yyjson -DFETCHCONTENT_SOURCE_DIR_KAGAMI_XXHASH=E:/kagami/deps/kagami_xxhash -DFETCHCONTENT_SOURCE_DIR_KAGAMI_JOLT=E:/kagami/deps/kagami_jolt -DFETCHCONTENT_SOURCE_DIR_KAGAMI_LUAU=E:/kagami/deps/kagami_luau -DFETCHCONTENT_SOURCE_DIR_KAGAMI_HARFBUZZ=E:/kagami/deps/kagami_harfbuzz -DFETCHCONTENT_SOURCE_DIR_KAGAMI_SHEENBIDI=E:/kagami/deps/kagami_sheenbidi -DFETCHCONTENT_SOURCE_DIR_KAGAMI_MSDFGEN=E:/kagami/deps/kagami_msdfgen -DFETCHCONTENT_SOURCE_DIR_KAGAMI_LIBUNIBREAK=E:/kagami/deps/kagami_libunibreak -DFETCHCONTENT_SOURCE_DIR_KAGAMI_IMGUI=E:/kagami/deps/kagami_imgui"
echo === r2 stage1 summary === > E:\kagami\reports\r2-stage1-summary.txt
git rev-parse HEAD >> E:\kagami\reports\r2-stage1-summary.txt 2>&1
cmake --version >> E:\kagami\reports\r2-stage1-summary.txt 2>&1
ninja --version >> E:\kagami\reports\r2-stage1-summary.txt 2>&1
echo === configure === >> E:\kagami\reports\r2-stage1-summary.txt
cmake --preset msvc-dev %FC% > E:\kagami\reports\configure-msvc-dev-r2.log 2>&1
echo CONFIGURE_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage1-summary.txt
echo === build -k 0 === >> E:\kagami\reports\r2-stage1-summary.txt
cmake --build --preset msvc-dev -- -k 0 > E:\kagami\reports\build-msvc-dev-r2.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage1-summary.txt
echo === ctest cpu === >> E:\kagami\reports\r2-stage1-summary.txt
ctest --test-dir build/msvc-dev -LE "gpu|live|display" --output-on-failure > E:\kagami\reports\ctest-cpu-r2.log 2>&1
echo CTEST_CPU_EXIT=%ERRORLEVEL% >> E:\kagami\reports\r2-stage1-summary.txt
echo R2_STAGE1_DONE >> E:\kagami\reports\r2-stage1-summary.txt
endlocal
