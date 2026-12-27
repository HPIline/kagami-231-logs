// Minimal Vulkan 1.4 reproducer testing dynamic OpAccessChain into a
// PushConstant uint array at non-zero offset (offset 68 of a 136-byte struct,
// inside a 256-byte push constant range) with Kagami-sized bindless arrays.
//
// Build (x64 Native Tools Command Prompt with VULKAN_SDK set):
//   cl /nologo /std:c++20 /EHsc /W4 /I"%VULKAN_SDK%\Include" repro_pc_array.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
//
// Usage:
//   repro_pc_array.exe <shader.spv> [--validate]

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{

constexpr uint32_t kWidth = 64;
constexpr uint32_t kHeight = 64;
constexpr uint32_t kMaxSampledTextures = 16384;
constexpr uint32_t kMaxSamplers = 256;
constexpr uint32_t kMaxStorageTextures = 4096;
constexpr uint32_t kPushConstantRangeSize = 256;
uint32_t gValidationIssues = 0;

struct PushConstants
{
    uint32_t head[17];
    uint32_t pyramid[3];
    uint32_t outputSlot;
    uint32_t samplerSlot;
    uint32_t width;
    uint32_t height;
    uint32_t tail[10];
};
static_assert(sizeof(PushConstants) == 136);
static_assert(offsetof(PushConstants, pyramid) == 68);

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

uint32_t findMemoryType(VkPhysicalDevice pd, uint32_t typeBits, VkMemoryPropertyFlags required)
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

struct Image
{
    VkImage handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

Image createImage(VkPhysicalDevice pd, VkDevice device, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage)
{
    Image img{};
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    check(vkCreateImage(device, &ici, nullptr, &img.handle), "vkCreateImage");

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, img.handle, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(pd, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkAllocateMemory(device, &mai, nullptr, &img.memory), "vkAllocateMemory");
    check(vkBindImageMemory(device, img.handle, img.memory, 0), "vkBindImageMemory");

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = img.handle;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = fmt;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.layerCount = 1;
    check(vkCreateImageView(device, &ivci, nullptr, &img.view), "vkCreateImageView");
    return img;
}

void destroyImage(VkDevice device, Image& img)
{
    if (img.view)
    {
        vkDestroyImageView(device, img.view, nullptr);
    }
    if (img.handle)
    {
        vkDestroyImage(device, img.handle, nullptr);
    }
    if (img.memory)
    {
        vkFreeMemory(device, img.memory, nullptr);
    }
    img = {};
}

void transition(VkCommandBuffer cmd, VkImage img, VkImageLayout oldLayout, VkImageLayout newLayout)
{
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;

    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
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
    if (argc < 2 || argc > 3)
    {
        std::fprintf(stderr, "Usage: %s <shader.spv> [--validate]\n", argv[0]);
        return 2;
    }
    const char* spvPath = argv[1];
    bool validate = (argc == 3 && std::strcmp(argv[2], "--validate") == 0);

    std::printf("Shader: %s | Validation: %s\n", spvPath, validate ? "on" : "off");
    std::fflush(stdout);

    const char* layers[] = {"VK_LAYER_KHRONOS_validation"};
    const char* instanceExts[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "repro_pc_array";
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

    VkPhysicalDeviceVulkan13Features vk13{};
    vk13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    vk13.synchronization2 = VK_TRUE;

    VkPhysicalDeviceVulkan12Features vk12{};
    vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vk12.pNext = &vk13;
    vk12.descriptorIndexing = VK_TRUE;
    vk12.runtimeDescriptorArray = VK_TRUE;
    vk12.descriptorBindingPartiallyBound = VK_TRUE;
    vk12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    vk12.descriptorBindingStorageImageUpdateAfterBind = VK_TRUE;
    vk12.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
    vk12.scalarBlockLayout = VK_TRUE;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &vk12;

    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.pNext = &features2;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &queueInfo;

    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(chosen, &devInfo, nullptr, &device), "vkCreateDevice");

    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, qFamily, 0, &queue);

    // 3 tiny sampled pyramid levels (Rg16Float) + 1 output storage image (R8Unorm).
    Image pyramid[3]{};
    pyramid[0] = createImage(chosen, device, kWidth, kHeight, VK_FORMAT_R16G16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    pyramid[1] = createImage(chosen, device, kWidth / 2, kHeight / 2, VK_FORMAT_R16G16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    pyramid[2] = createImage(chosen, device, kWidth / 4, kHeight / 4, VK_FORMAT_R16G16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    Image outImg = createImage(chosen, device, kWidth, kHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_STORAGE_BIT);

    VkSamplerCreateInfo sampInfo{};
    sampInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler sampler = VK_NULL_HANDLE;
    check(vkCreateSampler(device, &sampInfo, nullptr, &sampler), "vkCreateSampler");

    // Host-visible 6-uint readback buffer.
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = sizeof(uint32_t) * 6;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer rbBuf = VK_NULL_HANDLE;
    check(vkCreateBuffer(device, &bci, nullptr, &rbBuf), "vkCreateBuffer");

    VkMemoryRequirements rbReq{};
    vkGetBufferMemoryRequirements(device, rbBuf, &rbReq);
    VkMemoryAllocateInfo rbMai{};
    rbMai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    rbMai.allocationSize = rbReq.size;
    rbMai.memoryTypeIndex = findMemoryType(chosen, rbReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory rbMem = VK_NULL_HANDLE;
    check(vkAllocateMemory(device, &rbMai, nullptr, &rbMem), "vkAllocateMemory(readback)");
    check(vkBindBufferMemory(device, rbBuf, rbMem, 0), "vkBindBufferMemory(readback)");
    void* rbPtr = nullptr;
    check(vkMapMemory(device, rbMem, 0, sizeof(uint32_t) * 6, 0, &rbPtr), "vkMapMemory");
    uint32_t* rb = static_cast<uint32_t*>(rbPtr);
    for (int i = 0; i < 6; ++i)
    {
        rb[i] = 0xCAFEBABEu;
    }

    // Bindless descriptor set layout matching Kagami's capacities & flags (+ binding 3 readback).
    // Note: SAMPLED_IMAGE=0, SAMPLER=1, STORAGE_IMAGE=2 matches Kagami bindless.hpp.
    VkDescriptorSetLayoutBinding bindings[4]{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxSampledTextures, VK_SHADER_STAGE_ALL, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLER, kMaxSamplers, VK_SHADER_STAGE_ALL, nullptr};
    bindings[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kMaxStorageTextures, VK_SHADER_STAGE_ALL, nullptr};
    bindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};

    const VkDescriptorBindingFlags kBindlessFlags =
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
        VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
    const VkDescriptorBindingFlags bflags[4] = {
        kBindlessFlags,
        kBindlessFlags,
        kBindlessFlags,
        0u,
    };
    VkDescriptorSetLayoutBindingFlagsCreateInfo bfci{};
    bfci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    bfci.bindingCount = 4;
    bfci.pBindingFlags = bflags;

    VkDescriptorSetLayoutCreateInfo dslInfo{};
    dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslInfo.pNext = &bfci;
    dslInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    dslInfo.bindingCount = 4;
    dslInfo.pBindings = bindings;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    check(vkCreateDescriptorSetLayout(device, &dslInfo, nullptr, &dsl), "vkCreateDescriptorSetLayout");

    VkDescriptorPoolSize poolSizes[4]{};
    poolSizes[0] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxSampledTextures};
    poolSizes[1] = {VK_DESCRIPTOR_TYPE_SAMPLER, kMaxSamplers};
    poolSizes[2] = {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kMaxStorageTextures};
    poolSizes[3] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 4;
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

    VkDescriptorImageInfo sampledInfos[3]{};
    for (uint32_t i = 0; i < 3; ++i)
    {
        sampledInfos[i].imageView = pyramid[i].view;
        sampledInfos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorImageInfo samplerInfo{};
    samplerInfo.sampler = sampler;
    VkDescriptorImageInfo storageInfo{};
    storageInfo.imageView = outImg.view;
    storageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkDescriptorBufferInfo rbInfo{};
    rbInfo.buffer = rbBuf;
    rbInfo.offset = 0;
    rbInfo.range = sizeof(uint32_t) * 6;

    VkWriteDescriptorSet writes[4]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = ds;
    writes[0].dstBinding = 0;
    writes[0].dstArrayElement = 1;
    writes[0].descriptorCount = 3;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].pImageInfo = sampledInfos;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = ds;
    writes[1].dstBinding = 1;
    writes[1].dstArrayElement = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[1].pImageInfo = &samplerInfo;

    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = ds;
    writes[2].dstBinding = 2;
    writes[2].dstArrayElement = 1;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[2].pImageInfo = &storageInfo;

    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = ds;
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[3].pBufferInfo = &rbInfo;
    vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_ALL;
    pcr.offset = 0;
    pcr.size = kPushConstantRangeSize;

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

    for (uint32_t i = 0; i < 3; ++i)
    {
        transition(cmd, pyramid[i].handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue cv{};
        cv.float32[0] = 0.25f * static_cast<float>(i + 1);
        cv.float32[1] = 0.1f;
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, pyramid[i].handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &range);
        transition(cmd, pyramid[i].handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    transition(cmd, outImg.handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

    PushConstants pc{};
    for (uint32_t i = 0; i < 17; ++i)
    {
        pc.head[i] = 0xDEAD0000u + i;
    }
    pc.pyramid[0] = 1;
    pc.pyramid[1] = 2;
    pc.pyramid[2] = 3;
    pc.outputSlot = 1;
    pc.samplerSlot = 1;
    pc.width = kWidth;
    pc.height = kHeight;
    for (uint32_t i = 0; i < 10; ++i)
    {
        pc.tail[i] = 0xBEEF0000u + i;
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, nullptr);
    vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_ALL, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, kWidth / 8, kHeight / 8, 1);
    fullBarrier(cmd);

    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    check(vkCreateFence(device, &fci, nullptr, &fence), "vkCreateFence");

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    std::printf("Submitting dispatch...\n");
    std::fflush(stdout);
    const VkResult subRes = vkQueueSubmit(queue, 1, &submit, fence);
    const VkResult waitRes = (subRes == VK_SUCCESS)
        ? vkWaitForFences(device, 1, &fence, VK_TRUE, 10'000'000'000ull)
        : subRes;

    std::printf("vkQueueSubmit: %d | vkWaitForFences: %d (%s) | Validation issues: %u\n",
        static_cast<int>(subRes),
        static_cast<int>(waitRes),
        waitRes == VK_SUCCESS ? "VK_SUCCESS"
            : (waitRes == VK_ERROR_DEVICE_LOST ? "VK_ERROR_DEVICE_LOST"
                : (waitRes == VK_TIMEOUT ? "VK_TIMEOUT" : "ERROR")),
        gValidationIssues);
    if (waitRes == VK_SUCCESS)
    {
        std::printf("readback[0..2] = [0x%08X, 0x%08X, 0x%08X]\n", rb[0], rb[1], rb[2]);
        std::printf("readback[3..5] = [0x%08X, 0x%08X, 0x%08X]\n", rb[3], rb[4], rb[5]);
    }
    std::fflush(stdout);

    if (waitRes == VK_SUCCESS)
    {
        vkDestroyFence(device, fence, nullptr);
        vkDestroyCommandPool(device, cmdPool, nullptr);
        vkDestroyPipeline(device, pipe, nullptr);
        vkDestroyShaderModule(device, sm, nullptr);
        vkDestroyPipelineLayout(device, pl, nullptr);
        vkDestroyDescriptorPool(device, pool, nullptr);
        vkDestroyDescriptorSetLayout(device, dsl, nullptr);
        vkUnmapMemory(device, rbMem);
        vkDestroyBuffer(device, rbBuf, nullptr);
        vkFreeMemory(device, rbMem, nullptr);
        vkDestroySampler(device, sampler, nullptr);
        destroyImage(device, outImg);
        for (Image& img : pyramid)
        {
            destroyImage(device, img);
        }
        vkDestroyDevice(device, nullptr);
        if (messenger)
        {
            destroyMessenger(instance, messenger, nullptr);
        }
        vkDestroyInstance(instance, nullptr);
        return gValidationIssues == 0 ? 0 : 1;
    }

    return 1;
}
