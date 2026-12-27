// Minimal Vulkan 1.4 reproducer for an igc-default64.dll crash when creating
// a VK_EXT_mesh_shader graphics pipeline from a single multi-entry SPIR-V module
// containing both MeshEXT and Fragment entry points.
//
// Build (x64 Native Tools Command Prompt with VULKAN_SDK set):
//   cl /nologo /std:c++20 /EHsc /W4 /I"%VULKAN_SDK%\Include" repro_mesh.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
//
// Usage:
//   repro_mesh.exe --combined mesh_combined.spv [--validate]
//   repro_mesh.exe --split mesh_only.spv frag_only.spv [--validate]

#include <vulkan/vulkan.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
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

VkShaderModule createModule(VkDevice device, const std::vector<uint32_t>& code)
{
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.size() * sizeof(uint32_t);
    info.pCode = code.data();

    VkShaderModule module = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
    return module;
}

} // namespace

int main(int argc, char** argv)
{
    bool combined = false;
    bool validate = false;
    const char* meshSpvPath = nullptr;
    const char* fragSpvPath = nullptr;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--validate") == 0)
        {
            validate = true;
        }
        else if (std::strcmp(argv[i], "--combined") == 0 && i + 1 < argc)
        {
            combined = true;
            meshSpvPath = argv[++i];
            fragSpvPath = meshSpvPath;
        }
        else if (std::strcmp(argv[i], "--split") == 0 && i + 2 < argc)
        {
            combined = false;
            meshSpvPath = argv[++i];
            fragSpvPath = argv[++i];
        }
        else
        {
            std::fprintf(stderr,
                "Usage:\n"
                "  %s --combined <combined.spv> [--validate]\n"
                "  %s --split <mesh.spv> <frag.spv> [--validate]\n",
                argv[0], argv[0]);
            return 2;
        }
    }

    if (!meshSpvPath || !fragSpvPath)
    {
        std::fprintf(stderr, "FATAL: specify --combined or --split\n");
        return 2;
    }

    std::printf("Mode: %s | Validation: %s\n", combined ? "combined" : "split", validate ? "on" : "off");
    std::fflush(stdout);

    const char* layers[] = {"VK_LAYER_KHRONOS_validation"};
    const char* instanceExts[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "repro_mesh_multientry";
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
        if (!createMessenger || !destroyMessenger)
        {
            std::fprintf(stderr, "FATAL: VK_EXT_debug_utils messenger functions missing\n");
            return 2;
        }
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
    if (chosen == VK_NULL_HANDLE)
    {
        for (VkPhysicalDevice pd : gpus)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(pd, &props);
            if (props.vendorID == 0x8086)
            {
                chosen = pd;
                chosenProps = props;
                break;
            }
        }
    }
    if (chosen == VK_NULL_HANDLE && !gpus.empty())
    {
        chosen = gpus[0];
        vkGetPhysicalDeviceProperties(chosen, &chosenProps);
    }
    if (chosen == VK_NULL_HANDLE)
    {
        std::fprintf(stderr, "FATAL: no Vulkan physical device found\n");
        return 2;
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
    uint32_t gfxFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; ++i)
    {
        if (qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
        {
            gfxFamily = i;
            break;
        }
    }
    if (gfxFamily == UINT32_MAX)
    {
        std::fprintf(stderr, "FATAL: no graphics queue family\n");
        return 2;
    }

    float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = gfxFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    VkPhysicalDeviceMeshShaderFeaturesEXT meshFeatures{};
    meshFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT;
    meshFeatures.meshShader = VK_TRUE;

    VkPhysicalDeviceVulkan13Features vk13{};
    vk13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    vk13.pNext = &meshFeatures;
    vk13.dynamicRendering = VK_TRUE;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &vk13;

    const char* deviceExts[] = {VK_EXT_MESH_SHADER_EXTENSION_NAME};
    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.pNext = &features2;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &queueInfo;
    devInfo.enabledExtensionCount = 1;
    devInfo.ppEnabledExtensionNames = deviceExts;

    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(chosen, &devInfo, nullptr, &device), "vkCreateDevice");

    const std::vector<uint32_t> meshCode = readSpirv(meshSpvPath);
    VkShaderModule meshModule = createModule(device, meshCode);
    VkShaderModule fragModule = meshModule;
    if (!combined)
    {
        const std::vector<uint32_t> fragCode = readSpirv(fragSpvPath);
        fragModule = createModule(device, fragCode);
    }

    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    check(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout), "vkCreatePipelineLayout");

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_MESH_BIT_EXT;
    stages[0].module = meshModule;
    stages[0].pName = "meshMain";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragModule;
    stages[1].pName = "fragmentMain";

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterState{};
    rasterState.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterState.polygonMode = VK_POLYGON_MODE_FILL;
    rasterState.cullMode = VK_CULL_MODE_NONE;
    rasterState.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterState.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo msaaState{};
    msaaState.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    msaaState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAttach{};
    blendAttach.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo blendState{};
    blendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blendState.attachmentCount = 1;
    blendState.pAttachments = &blendAttach;

    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynState{};
    dynState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynState.dynamicStateCount = 2;
    dynState.pDynamicStates = dynamicStates;

    const VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
    VkPipelineRenderingCreateInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachmentFormats = &colorFormat;

    VkGraphicsPipelineCreateInfo pipeInfo{};
    pipeInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeInfo.pNext = &renderingInfo;
    pipeInfo.stageCount = 2;
    pipeInfo.pStages = stages;
    pipeInfo.pViewportState = &viewportState;
    pipeInfo.pRasterizationState = &rasterState;
    pipeInfo.pMultisampleState = &msaaState;
    pipeInfo.pColorBlendState = &blendState;
    pipeInfo.pDynamicState = &dynState;
    pipeInfo.layout = layout;

    std::printf("Calling vkCreateGraphicsPipelines...\n");
    std::fflush(stdout);

    VkPipeline pipeline = VK_NULL_HANDLE;
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &pipeline),
        "vkCreateGraphicsPipelines");

    std::printf("vkCreateGraphicsPipelines: VK_SUCCESS (validation issues: %u)\n", gValidationIssues);
    std::fflush(stdout);

    vkDestroyPipeline(device, pipeline, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    if (!combined)
    {
        vkDestroyShaderModule(device, fragModule, nullptr);
    }
    vkDestroyShaderModule(device, meshModule, nullptr);
    vkDestroyDevice(device, nullptr);
    if (messenger)
    {
        destroyMessenger(instance, messenger, nullptr);
    }
    vkDestroyInstance(instance, nullptr);

    return gValidationIssues == 0 ? 0 : 1;
}
