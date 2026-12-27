// Minimal Vulkan 1.4 reproducer for RayQuery missing all rays when indexing a
// non-zero element of a VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR array on
// Intel Arc B580 (32.0.101.9261), while element [0] and the TLAS device address
// both hit the exact same TLAS.
//
// Build (x64 Native Tools Command Prompt with VULKAN_SDK set):
//   cl /nologo /std:c++20 /EHsc /W4 /I"%VULKAN_SDK%\Include" repro_as_slot.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
//
// Usage:
//   repro_as_slot.exe ray_query_slot.spv [--validate] [--uab]

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{

constexpr uint32_t kTlasArrayCount = 16;
uint32_t gValidationIssues = 0;

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS)
    {
        std::fprintf(stderr, "FATAL: %s failed with VkResult %d\n", what, static_cast<int>(result));
        std::exit(2);
    }
}

std::vector<uint32_t> readSpirv(const char* path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        std::fprintf(stderr, "FATAL: failed to open %s\n", path);
        std::exit(2);
    }
    const std::streamsize size = file.tellg();
    if (size <= 0 || (size % 4) != 0)
    {
        std::fprintf(stderr, "FATAL: invalid SPIR-V size for %s\n", path);
        std::exit(2);
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint32_t> words(static_cast<size_t>(size) / 4);
    if (!file.read(reinterpret_cast<char*>(words.data()), size))
    {
        std::fprintf(stderr, "FATAL: failed to read %s\n", path);
        std::exit(2);
    }
    return words;
}

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT /*type*/,
    const VkDebugUtilsMessengerCallbackDataEXT* data,
    void* /*userData*/)
{
    const char* tag = "INFO";
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
    {
        tag = "ERROR";
        ++gValidationIssues;
    }
    else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
    {
        tag = "WARNING";
        ++gValidationIssues;
    }
    std::fprintf(stderr, "[VVL %s] %s\n", tag, data->pMessage ? data->pMessage : "(null)");
    return VK_FALSE;
}

struct Buffer
{
    VkBuffer handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceAddress address = 0;
    void* mapped = nullptr;
};

uint32_t findMemoryType(
    VkPhysicalDevice pd,
    uint32_t typeBits,
    VkMemoryPropertyFlags required)
{
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(pd, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
    {
        if ((typeBits & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & required) == required)
        {
            return i;
        }
    }
    std::fprintf(stderr, "FATAL: no suitable memory type found\n");
    std::exit(2);
}

Buffer createBuffer(
    VkPhysicalDevice pd,
    VkDevice device,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memProps,
    bool map)
{
    Buffer out{};
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device, &bci, nullptr, &out.handle), "vkCreateBuffer");

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, out.handle, &req);

    VkMemoryAllocateFlagsInfo flagsInfo{};
    flagsInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    flagsInfo.flags = (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
        ? VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT
        : 0;

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.pNext = flagsInfo.flags ? &flagsInfo : nullptr;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(pd, req.memoryTypeBits, memProps);
    check(vkAllocateMemory(device, &mai, nullptr, &out.memory), "vkAllocateMemory");
    check(vkBindBufferMemory(device, out.handle, out.memory, 0), "vkBindBufferMemory");

    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
    {
        VkBufferDeviceAddressInfo bdai{};
        bdai.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        bdai.buffer = out.handle;
        out.address = vkGetBufferDeviceAddress(device, &bdai);
    }
    if (map)
    {
        check(vkMapMemory(device, out.memory, 0, size, 0, &out.mapped), "vkMapMemory");
    }
    return out;
}

void destroyBuffer(VkDevice device, Buffer& buf)
{
    if (buf.mapped)
    {
        vkUnmapMemory(device, buf.memory);
        buf.mapped = nullptr;
    }
    if (buf.handle)
    {
        vkDestroyBuffer(device, buf.handle, nullptr);
        buf.handle = VK_NULL_HANDLE;
    }
    if (buf.memory)
    {
        vkFreeMemory(device, buf.memory, nullptr);
        buf.memory = VK_NULL_HANDLE;
    }
}

void fullBarrier(VkCommandBuffer cmd)
{
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    mb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    mb.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;

    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

int main(int argc, char** argv)
{
    bool validate = false;
    bool useUpdateAfterBind = false;
    bool usePartiallyBound = false;
    const char* spvPath = nullptr;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--validate") == 0)
        {
            validate = true;
        }
        else if (std::strcmp(argv[i], "--uab") == 0)
        {
            useUpdateAfterBind = true;
        }
        else if (std::strcmp(argv[i], "--pb") == 0)
        {
            usePartiallyBound = true;
        }
        else if (!spvPath)
        {
            spvPath = argv[i];
        }
        else
        {
            std::fprintf(stderr, "Usage: %s <shader.spv> [--validate] [--uab] [--pb]\n", argv[0]);
            return 2;
        }
    }
    if (!spvPath)
    {
        std::fprintf(stderr, "Usage: %s <shader.spv> [--validate] [--uab] [--pb]\n", argv[0]);
        return 2;
    }

    std::printf("Mode: uab=%d pb=%d | Validation: %s\n",
        useUpdateAfterBind ? 1 : 0,
        usePartiallyBound ? 1 : 0,
        validate ? "on" : "off");

    const char* layers[] = {"VK_LAYER_KHRONOS_validation"};
    const char* instanceExts[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "repro_rayquery_as_slot";
    appInfo.apiVersion = VK_API_VERSION_1_4;

    VkInstanceCreateInfo instInfo{};
    instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instInfo.pApplicationInfo = &appInfo;
    if (validate)
    {
        instInfo.enabledLayerCount = 1;
        instInfo.ppEnabledLayerNames = layers;
        instInfo.enabledExtensionCount = 1;
        instInfo.ppEnabledExtensionNames = instanceExts;
    }

    VkInstance instance = VK_NULL_HANDLE;
    check(vkCreateInstance(&instInfo, nullptr, &instance), "vkCreateInstance");

    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    PFN_vkDestroyDebugUtilsMessengerEXT destroyMessenger = nullptr;
    if (validate)
    {
        auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
        destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
        VkDebugUtilsMessengerCreateInfoEXT dbgInfo{};
        dbgInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        dbgInfo.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        dbgInfo.messageType =
            VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        dbgInfo.pfnUserCallback = debugCallback;
        check(createMessenger(instance, &dbgInfo, nullptr, &messenger), "vkCreateDebugUtilsMessengerEXT");
    }

    uint32_t gpuCount = 0;
    check(vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr), "vkEnumeratePhysicalDevices(count)");
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    check(vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data()), "vkEnumeratePhysicalDevices");

    VkPhysicalDevice chosen = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties chosenProps{};
    for (VkPhysicalDevice pd : gpus)
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.vendorID == 0x8086 && props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        {
            chosen = pd;
            chosenProps = props;
            break;
        }
    }
    if (chosen == VK_NULL_HANDLE && !gpus.empty())
    {
        chosen = gpus[0];
        vkGetPhysicalDeviceProperties(chosen, &chosenProps);
    }
    std::printf("Device: %s (vendor=0x%04X device=0x%04X api=%u.%u.%u driverVersion=0x%08X)\n",
        chosenProps.deviceName,
        chosenProps.vendorID,
        chosenProps.deviceID,
        VK_API_VERSION_MAJOR(chosenProps.apiVersion),
        VK_API_VERSION_MINOR(chosenProps.apiVersion),
        VK_API_VERSION_PATCH(chosenProps.apiVersion),
        chosenProps.driverVersion);

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(chosen, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(chosen, &qCount, qProps.data());
    uint32_t qFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; ++i)
    {
        if (qProps[i].queueFlags & VK_QUEUE_COMPUTE_BIT)
        {
            qFamily = i;
            break;
        }
    }

    float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = qFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    VkPhysicalDeviceRayQueryFeaturesKHR rqFeat{};
    rqFeat.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    rqFeat.rayQuery = VK_TRUE;

    VkPhysicalDeviceAccelerationStructureFeaturesKHR asFeat{};
    asFeat.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    asFeat.pNext = &rqFeat;
    asFeat.accelerationStructure = VK_TRUE;
    asFeat.descriptorBindingAccelerationStructureUpdateAfterBind = useUpdateAfterBind ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceVulkan13Features vk13{};
    vk13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    vk13.pNext = &asFeat;
    vk13.synchronization2 = VK_TRUE;

    VkPhysicalDeviceVulkan12Features vk12{};
    vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vk12.pNext = &vk13;
    vk12.bufferDeviceAddress = VK_TRUE;
    vk12.descriptorIndexing = VK_TRUE;
    vk12.runtimeDescriptorArray = VK_TRUE;
    vk12.descriptorBindingPartiallyBound = usePartiallyBound ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &vk12;
    features2.features.shaderInt64 = VK_TRUE;

    const char* deviceExts[] = {
        VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
        VK_KHR_RAY_QUERY_EXTENSION_NAME,
        VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
    };

    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.pNext = &features2;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &queueInfo;
    devInfo.enabledExtensionCount = 3;
    devInfo.ppEnabledExtensionNames = deviceExts;

    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(chosen, &devInfo, nullptr, &device), "vkCreateDevice");

    auto pfnCreateAS = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
        vkGetDeviceProcAddr(device, "vkCreateAccelerationStructureKHR"));
    auto pfnDestroyAS = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
        vkGetDeviceProcAddr(device, "vkDestroyAccelerationStructureKHR"));
    auto pfnGetASBuildSizes = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
        vkGetDeviceProcAddr(device, "vkGetAccelerationStructureBuildSizesKHR"));
    auto pfnCmdBuildAS = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
        vkGetDeviceProcAddr(device, "vkCmdBuildAccelerationStructuresKHR"));
    auto pfnGetASAddress = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
        vkGetDeviceProcAddr(device, "vkGetAccelerationStructureDeviceAddressKHR"));

    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, qFamily, 0, &queue);

    // Geometry: single triangle in z=0 plane covering (0, 0, 0).
    const float vertices[9] = {
        -1.0f, -1.0f, 0.0f,
         1.0f, -1.0f, 0.0f,
         0.0f,  1.0f, 0.0f,
    };
    const VkMemoryPropertyFlags hostMem =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const VkBufferUsageFlags bdaInput =
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

    Buffer vertexBuf = createBuffer(chosen, device, sizeof(vertices), bdaInput, hostMem, true);
    std::memcpy(vertexBuf.mapped, vertices, sizeof(vertices));

    VkAccelerationStructureGeometryKHR blasGeom{};
    blasGeom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    blasGeom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    blasGeom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    blasGeom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    blasGeom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    blasGeom.geometry.triangles.vertexData.deviceAddress = vertexBuf.address;
    blasGeom.geometry.triangles.vertexStride = sizeof(float) * 3;
    blasGeom.geometry.triangles.maxVertex = 2;
    blasGeom.geometry.triangles.indexType = VK_INDEX_TYPE_NONE_KHR;

    VkAccelerationStructureBuildGeometryInfoKHR blasBuild{};
    blasBuild.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    blasBuild.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    blasBuild.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    blasBuild.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    blasBuild.geometryCount = 1;
    blasBuild.pGeometries = &blasGeom;

    const uint32_t primCount = 1;
    VkAccelerationStructureBuildSizesInfoKHR blasSizes{};
    blasSizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    pfnGetASBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &blasBuild, &primCount, &blasSizes);

    Buffer blasBuf = createBuffer(chosen, device, blasSizes.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    Buffer blasScratch = createBuffer(chosen, device, blasSizes.buildScratchSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);

    VkAccelerationStructureCreateInfoKHR blasCi{};
    blasCi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    blasCi.buffer = blasBuf.handle;
    blasCi.size = blasSizes.accelerationStructureSize;
    blasCi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    VkAccelerationStructureKHR blas = VK_NULL_HANDLE;
    check(pfnCreateAS(device, &blasCi, nullptr, &blas), "vkCreateAccelerationStructureKHR(BLAS)");

    VkAccelerationStructureDeviceAddressInfoKHR blasAddrInfo{};
    blasAddrInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    blasAddrInfo.accelerationStructure = blas;
    const VkDeviceAddress blasAddr = pfnGetASAddress(device, &blasAddrInfo);

    // TLAS with 1 identity instance.
    VkAccelerationStructureInstanceKHR inst{};
    inst.transform.matrix[0][0] = 1.0f;
    inst.transform.matrix[1][1] = 1.0f;
    inst.transform.matrix[2][2] = 1.0f;
    inst.mask = 0xFF;
    inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
    inst.accelerationStructureReference = blasAddr;

    Buffer instBuf = createBuffer(chosen, device, sizeof(inst), bdaInput, hostMem, true);
    std::memcpy(instBuf.mapped, &inst, sizeof(inst));

    VkAccelerationStructureGeometryKHR tlasGeom{};
    tlasGeom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    tlasGeom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    tlasGeom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    tlasGeom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    tlasGeom.geometry.instances.arrayOfPointers = VK_FALSE;
    tlasGeom.geometry.instances.data.deviceAddress = instBuf.address;

    VkAccelerationStructureBuildGeometryInfoKHR tlasBuild{};
    tlasBuild.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    tlasBuild.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    tlasBuild.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    tlasBuild.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    tlasBuild.geometryCount = 1;
    tlasBuild.pGeometries = &tlasGeom;

    VkAccelerationStructureBuildSizesInfoKHR tlasSizes{};
    tlasSizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    pfnGetASBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &tlasBuild, &primCount, &tlasSizes);

    Buffer tlasBuf = createBuffer(chosen, device, tlasSizes.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    Buffer tlasScratch = createBuffer(chosen, device, tlasSizes.buildScratchSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);

    VkAccelerationStructureCreateInfoKHR tlasCi{};
    tlasCi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    tlasCi.buffer = tlasBuf.handle;
    tlasCi.size = tlasSizes.accelerationStructureSize;
    tlasCi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    VkAccelerationStructureKHR tlas = VK_NULL_HANDLE;
    check(pfnCreateAS(device, &tlasCi, nullptr, &tlas), "vkCreateAccelerationStructureKHR(TLAS)");

    VkAccelerationStructureDeviceAddressInfoKHR tlasAddrInfo{};
    tlasAddrInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    tlasAddrInfo.accelerationStructure = tlas;
    const VkDeviceAddress tlasAddr = pfnGetASAddress(device, &tlasAddrInfo);

    // Output buffer: 4 uint32s (slot 0, slot 1, slot 2, deviceAddress).
    Buffer outBuf = createBuffer(chosen, device, sizeof(uint32_t) * 4,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostMem, true);
    const uint32_t sentinel[4] = {0xDEADu, 0xDEADu, 0xDEADu, 0xDEADu};
    std::memcpy(outBuf.mapped, sentinel, sizeof(sentinel));

    // Descriptor set layout: binding 0 = AS array[16], binding 1 = storage buffer.
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    bindings[0].descriptorCount = kTlasArrayCount;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    const VkDescriptorBindingFlags asFlags =
        (useUpdateAfterBind ? VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT : 0u) |
        (usePartiallyBound ? VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT : 0u);
    VkDescriptorBindingFlags bindingFlags[2] = {asFlags, 0u};
    VkDescriptorSetLayoutBindingFlagsCreateInfo bfci{};
    bfci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    bfci.bindingCount = 2;
    bfci.pBindingFlags = bindingFlags;

    VkDescriptorSetLayoutCreateInfo dslInfo{};
    dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslInfo.pNext = (useUpdateAfterBind || usePartiallyBound) ? &bfci : nullptr;
    dslInfo.flags = useUpdateAfterBind ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT : 0;
    dslInfo.bindingCount = 2;
    dslInfo.pBindings = bindings;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    check(vkCreateDescriptorSetLayout(device, &dslInfo, nullptr, &dsl), "vkCreateDescriptorSetLayout");

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    poolSizes[0].descriptorCount = kTlasArrayCount;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[1].descriptorCount = 1;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = useUpdateAfterBind ? VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT : 0;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    check(vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool), "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = pool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &dsl;
    VkDescriptorSet ds = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device, &dsai, &ds), "vkAllocateDescriptorSets");

    // Fill all 16 elements of binding 0 with the exact same TLAS handle.
    std::array<VkAccelerationStructureKHR, kTlasArrayCount> tlasArray{};
    tlasArray.fill(tlas);

    VkWriteDescriptorSetAccelerationStructureKHR writeAs{};
    writeAs.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
    writeAs.accelerationStructureCount = kTlasArrayCount;
    writeAs.pAccelerationStructures = tlasArray.data();

    VkDescriptorBufferInfo outInfo{};
    outInfo.buffer = outBuf.handle;
    outInfo.offset = 0;
    outInfo.range = sizeof(uint32_t) * 4;

    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].pNext = &writeAs;
    writes[0].dstSet = ds;
    writes[0].dstBinding = 0;
    writes[0].dstArrayElement = 0;
    writes[0].descriptorCount = kTlasArrayCount;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = ds;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo = &outInfo;
    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

    // Compute pipeline.
    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(uint64_t);

    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &dsl;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pcr;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    check(vkCreatePipelineLayout(device, &plInfo, nullptr, &pl), "vkCreatePipelineLayout");

    const std::vector<uint32_t> code = readSpirv(spvPath);
    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = code.size() * sizeof(uint32_t);
    smci.pCode = code.data();
    VkShaderModule sm = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device, &smci, nullptr, &sm), "vkCreateShaderModule");

    VkComputePipelineCreateInfo cpci{};
    cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cpci.layout = pl;
    cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cpci.stage.module = sm;
    cpci.stage.pName = "main";
    VkPipeline pipe = VK_NULL_HANDLE;
    check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpci, nullptr, &pipe), "vkCreateComputePipelines");

    // Command buffer: build BLAS -> barrier -> build TLAS -> barrier -> dispatch -> wait.
    VkCommandPoolCreateInfo cmdPoolInfo{};
    cmdPoolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cmdPoolInfo.queueFamilyIndex = qFamily;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    check(vkCreateCommandPool(device, &cmdPoolInfo, nullptr, &cmdPool), "vkCreateCommandPool");

    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = cmdPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    check(vkAllocateCommandBuffers(device, &cbai, &cmd), "vkAllocateCommandBuffers");

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &beginInfo), "vkBeginCommandBuffer");

    blasBuild.dstAccelerationStructure = blas;
    blasBuild.scratchData.deviceAddress = blasScratch.address;
    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = 1;
    const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;
    pfnCmdBuildAS(cmd, 1, &blasBuild, &pRange);

    fullBarrier(cmd);

    tlasBuild.dstAccelerationStructure = tlas;
    tlasBuild.scratchData.deviceAddress = tlasScratch.address;
    pfnCmdBuildAS(cmd, 1, &tlasBuild, &pRange);

    fullBarrier(cmd);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, nullptr);
    const uint64_t pushAddr = tlasAddr;
    vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushAddr), &pushAddr);
    vkCmdDispatch(cmd, 1, 1, 1);

    fullBarrier(cmd);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit");
    check(vkQueueWaitIdle(queue), "vkQueueWaitIdle");

    const uint32_t* res = static_cast<const uint32_t*>(outBuf.mapped);
    std::printf("slot[0]       = %u (%s)\n", res[0], res[0] == 1 ? "HIT" : "MISS");
    std::printf("slot[1]       = %u (%s)\n", res[1], res[1] == 1 ? "HIT" : "MISS");
    std::printf("slot[2]       = %u (%s)\n", res[2], res[2] == 1 ? "HIT" : "MISS");
    std::printf("deviceAddress = %u (%s)\n", res[3], res[3] == 1 ? "HIT" : "MISS");
    std::printf("Validation issues: %u\n", gValidationIssues);

    vkDestroyCommandPool(device, cmdPool, nullptr);
    vkDestroyPipeline(device, pipe, nullptr);
    vkDestroyShaderModule(device, sm, nullptr);
    vkDestroyPipelineLayout(device, pl, nullptr);
    vkDestroyDescriptorPool(device, pool, nullptr);
    vkDestroyDescriptorSetLayout(device, dsl, nullptr);
    pfnDestroyAS(device, tlas, nullptr);
    pfnDestroyAS(device, blas, nullptr);
    destroyBuffer(device, outBuf);
    destroyBuffer(device, tlasScratch);
    destroyBuffer(device, tlasBuf);
    destroyBuffer(device, instBuf);
    destroyBuffer(device, blasScratch);
    destroyBuffer(device, blasBuf);
    destroyBuffer(device, vertexBuf);
    vkDestroyDevice(device, nullptr);
    if (messenger)
    {
        destroyMessenger(instance, messenger, nullptr);
    }
    vkDestroyInstance(instance, nullptr);

    return (gValidationIssues == 0 && res[0] == 1 && res[1] == 1 && res[2] == 1 && res[3] == 1) ? 0 : 1;
}
