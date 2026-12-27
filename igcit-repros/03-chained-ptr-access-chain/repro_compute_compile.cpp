// Minimal Vulkan 1.4 compute pipeline creation reproducer for an
// igc-default64.dll crash in vkCreateComputePipelines when a shader chains
// PhysicalStorageBuffer OpPtrAccessChain across a loop.
//
// Build (x64 Native Tools Command Prompt with VULKAN_SDK set):
//   cl /nologo /std:c++20 /EHsc /W4 /I"%VULKAN_SDK%\Include" repro_compute_compile.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
//
// Usage:
//   repro_compute_compile.exe <shader.spv> <entryName> [--validate]

#include <vulkan/vulkan.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{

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

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4)
    {
        std::fprintf(stderr, "Usage: %s <shader.spv> <entryName> [--validate]\n", argv[0]);
        return 2;
    }
    const char* spvPath = argv[1];
    const char* entryName = argv[2];
    bool validate = (argc == 4 && std::strcmp(argv[3], "--validate") == 0);

    std::printf("Shader: %s | Entry: %s | Validation: %s\n", spvPath, entryName, validate ? "on" : "off");
    std::fflush(stdout);

    const char* layers[] = {"VK_LAYER_KHRONOS_validation"};
    const char* instanceExts[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "repro_chained_ptr";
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
    std::fflush(stdout);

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

    VkPhysicalDeviceVulkan12Features vk12{};
    vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vk12.bufferDeviceAddress = VK_TRUE;
    vk12.scalarBlockLayout = VK_TRUE;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &vk12;
    features2.features.shaderInt64 = VK_TRUE;

    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.pNext = &features2;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &queueInfo;

    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(chosen, &devInfo, nullptr, &device), "vkCreateDevice");

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = 64;

    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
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
    cpci.stage.pName = entryName;

    std::printf("Calling vkCreateComputePipelines...\n");
    std::fflush(stdout);

    VkPipeline pipe = VK_NULL_HANDLE;
    check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpci, nullptr, &pipe),
        "vkCreateComputePipelines");

    std::printf("vkCreateComputePipelines: VK_SUCCESS (validation issues: %u)\n", gValidationIssues);
    std::fflush(stdout);

    vkDestroyPipeline(device, pipe, nullptr);
    vkDestroyShaderModule(device, sm, nullptr);
    vkDestroyPipelineLayout(device, pl, nullptr);
    vkDestroyDevice(device, nullptr);
    if (messenger)
    {
        destroyMessenger(instance, messenger, nullptr);
    }
    vkDestroyInstance(instance, nullptr);

    return gValidationIssues == 0 ? 0 : 1;
}
