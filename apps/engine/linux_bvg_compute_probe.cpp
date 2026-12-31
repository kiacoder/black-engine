// Narrow headless software-Vulkan qualification of checked-in BVG prefix and scatter shaders.
// This is not a native renderer, physical GPU, or performance qualification.
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr std::uint32_t count = 2304;
constexpr std::uint32_t capacity = 518400;
constexpr std::uint32_t cases = 48;
constexpr std::uint32_t scatterCases = 32;
constexpr std::uint32_t scatterPixels = 513;
constexpr std::uint32_t scatterCapacity = 257;
constexpr std::uint32_t poison = 0xffffffffu;
constexpr std::uint64_t fenceBudgetNs = 10'000'000'000ull;
bool enableGpuAssisted=false;

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " VkResult=" + std::to_string(result));
}

template <class T>
T info(VkStructureType type) {
    T value{};
    value.sType = type;
    return value;
}

VKAPI_ATTR VkBool32 VKAPI_CALL validationCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data, void* opaque) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        static_cast<std::atomic<unsigned>*>(opaque)->fetch_add(1, std::memory_order_relaxed);
    std::cerr << "Vulkan validation: " << (data && data->pMessage ? data->pMessage : "(no message)") << '\n';
    return VK_FALSE;
}

std::vector<std::uint32_t> readShader(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open SPIR-V path");
    const auto length = file.tellg();
    if (length < 20 || length > 1024 * 1024 || length % 4 != 0)
        throw std::runtime_error("Invalid SPIR-V length");
    std::vector<std::uint32_t> words(static_cast<std::size_t>(length) / sizeof(std::uint32_t));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(words.data()), static_cast<std::streamsize>(length)) ||
        words.front() != 0x07230203u)
        throw std::runtime_error("Invalid SPIR-V magic or read");
    return words;
}

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

struct Probe {
    std::atomic<unsigned> validationErrors{0};
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    PFN_vkDestroyDebugUtilsMessengerEXT destroyMessenger = nullptr;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer command = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    std::array<Buffer, 3> buffers{};
    bool workPending = false;

    // On uncertain completion, do not destroy in-use Vulkan resources or call
    // unbounded vkDeviceWaitIdle; terminate this isolated process instead.
    ~Probe() {
        if (workPending) {
            std::cerr << "Uncertain command completion; aborting isolated software probe\n" << std::flush;
            std::_Exit(EXIT_FAILURE);
        }
        if (device) {
            if (fence) vkDestroyFence(device, fence, nullptr);
            if (commandPool) vkDestroyCommandPool(device, commandPool, nullptr);
            if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
            if (pipelineLayout) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
            if (descriptorPool) vkDestroyDescriptorPool(device, descriptorPool, nullptr);
            if (setLayout) vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
            if (shader) vkDestroyShaderModule(device, shader, nullptr);
            for (const auto& b : buffers) {
                if (b.mapped) vkUnmapMemory(device, b.memory);
                if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
                if (b.memory) vkFreeMemory(device, b.memory, nullptr);
            }
            vkDestroyDevice(device, nullptr);
        }
        // Capture validation errors from teardown before destroying messenger.
        if (messenger && destroyMessenger) destroyMessenger(instance, messenger, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
        if (validationErrors.load(std::memory_order_relaxed) != 0) {
            std::cerr << "FAIL: Vulkan validation errors: " << validationErrors.load() << '\n' << std::flush;
            std::_Exit(EXIT_FAILURE);
        }
    }

    void open() {
        auto debug = info<VkDebugUtilsMessengerCreateInfoEXT>(VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
        debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        debug.pfnUserCallback = validationCallback;
        debug.pUserData = &validationErrors;

        auto app = info<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
        app.pApplicationName = "Black Engine BVG software Vulkan probe";
        app.apiVersion = VK_API_VERSION_1_1;
        const char* layer = "VK_LAYER_KHRONOS_validation";
        const char* extensions[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME,VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME};
        const VkValidationFeatureEnableEXT enabledFeatures[] = {
            VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT,
            VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_RESERVE_BINDING_SLOT_EXT};
        auto validation=info<VkValidationFeaturesEXT>(VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT);
        if(enableGpuAssisted) {
            std::uint32_t extensionCount=0;
            check(vkEnumerateInstanceExtensionProperties(layer,&extensionCount,nullptr),"enumerate validation extensions");
            std::vector<VkExtensionProperties> layerExtensions(extensionCount);
            check(vkEnumerateInstanceExtensionProperties(layer,&extensionCount,layerExtensions.data()),
                "read validation extensions");
            if(!std::any_of(layerExtensions.begin(),layerExtensions.end(),[](const auto& e){
                return std::strcmp(e.extensionName,VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME)==0;}))
                throw std::runtime_error("GPU-assisted validation feature extension unavailable");
            validation.enabledValidationFeatureCount=2;
            validation.pEnabledValidationFeatures=enabledFeatures;
            validation.pNext=&debug;
            std::cout<<"GPU-assisted validation requested with reserved binding slot"<<std::endl;
        }
        auto create = info<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
        create.pApplicationInfo = &app;
        create.enabledLayerCount = 1;
        create.ppEnabledLayerNames = &layer;
        create.enabledExtensionCount = enableGpuAssisted?2u:1u;
        create.ppEnabledExtensionNames = extensions;
        create.pNext = enableGpuAssisted?static_cast<const void*>(&validation):static_cast<const void*>(&debug);
        check(vkCreateInstance(&create, nullptr, &instance), "create validation-enabled instance");
        const auto makeMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
        destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
        if (!makeMessenger || !destroyMessenger) throw std::runtime_error("Debug utils unavailable");
        check(makeMessenger(instance, &debug, nullptr, &messenger), "create validation messenger");

        std::uint32_t n = 0;
        check(vkEnumeratePhysicalDevices(instance, &n, nullptr), "enumerate adapters");
        if (n == 0 || n > 64) throw std::runtime_error("Unexpected Vulkan adapter count");
        std::vector<VkPhysicalDevice> adapters(n);
        check(vkEnumeratePhysicalDevices(instance, &n, adapters.data()), "read adapters");
        adapters.resize(n);
        VkPhysicalDeviceProperties properties{};
        for (auto adapter : adapters) {
            VkPhysicalDeviceProperties candidate{};
            vkGetPhysicalDeviceProperties(adapter, &candidate);
            if (candidate.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) {
                if (physical) throw std::runtime_error("Multiple CPU Vulkan adapters; pin one software ICD");
                physical = adapter;
                properties = candidate;
            }
        }
        if (!physical) throw std::runtime_error("No CPU-type Vulkan adapter; no hardware fallback");
        std::cout << "Adapter: " << properties.deviceName << " (VK_PHYSICAL_DEVICE_TYPE_CPU)"
                  << ", API " << VK_VERSION_MAJOR(properties.apiVersion) << '.'
                  << VK_VERSION_MINOR(properties.apiVersion) << '\n';
        if (properties.apiVersion < VK_API_VERSION_1_1 ||
            properties.limits.maxComputeWorkGroupInvocations < 256 ||
            properties.limits.maxComputeWorkGroupSize[0] < 256 ||
            properties.limits.maxComputeSharedMemorySize < 256 * sizeof(std::uint32_t) ||
            properties.limits.maxStorageBufferRange < (capacity + 2) * sizeof(std::uint32_t) ||
            properties.limits.maxPerStageDescriptorStorageBuffers < 3)
            throw std::runtime_error("CPU Vulkan adapter lacks required BVG compute limits");

        n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
        if (n == 0 || n > 64) throw std::runtime_error("Unexpected Vulkan queue family count");
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, families.data());
        std::uint32_t family = n;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (families[i].queueCount && (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) {
                family = i;
                break;
            }
        }
        if (family == n) throw std::runtime_error("CPU Vulkan adapter has no compute queue");
        const float priority = 1.0f;
        auto queueInfo = info<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
        queueInfo.queueFamilyIndex = family;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        auto deviceInfo = info<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        check(vkCreateDevice(physical, &deviceInfo, nullptr, &device), "create CPU Vulkan device");
        vkGetDeviceQueue(device, family, 0, &queue);

        auto poolInfo = info<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        poolInfo.queueFamilyIndex = family;
        check(vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool), "create command pool");
        auto commandInfo = info<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        commandInfo.commandPool = commandPool;
        commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commandInfo.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device, &commandInfo, &command), "allocate command");
        auto fenceInfo = info<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
        check(vkCreateFence(device, &fenceInfo, nullptr, &fence), "create fence");
    }

    void allocate(Buffer& b, VkDeviceSize size) {
        b.size = size;
        auto create = info<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        create.size = size;
        create.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        create.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(device, &create, nullptr, &b.buffer), "create storage buffer");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(device, b.buffer, &requirements);
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(physical, &props);
        const auto flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        std::uint32_t type = props.memoryTypeCount;
        for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i) {
            if ((requirements.memoryTypeBits & (1u << i)) &&
                (props.memoryTypes[i].propertyFlags & flags) == flags) {
                type = i;
                break;
            }
        }
        if (type == props.memoryTypeCount)
            throw std::runtime_error("No coherent host-visible storage memory on CPU adapter");
        auto alloc = info<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
        alloc.allocationSize = requirements.size;
        alloc.memoryTypeIndex = type;
        check(vkAllocateMemory(device, &alloc, nullptr, &b.memory), "allocate storage memory");
        check(vkBindBufferMemory(device, b.buffer, b.memory, 0), "bind storage memory");
        check(vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.mapped), "map storage memory");
    }

    void configure(const std::vector<std::uint32_t>& words,
                   const std::array<VkDeviceSize, 3>& sizes, std::uint32_t groups,
                   const std::array<VkDeviceSize,3>& descriptorRanges={},std::uint32_t groupsY=1) {
        auto shaderInfo = info<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        shaderInfo.codeSize = words.size() * sizeof(words.front());
        shaderInfo.pCode = words.data();
        check(vkCreateShaderModule(device, &shaderInfo, nullptr, &shader), "create SPIR-V shader");

        for (std::size_t i = 0; i < buffers.size(); ++i)
            allocate(buffers[i], sizes[i]);

        std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
        for (std::uint32_t i = 0; i < bindings.size(); ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        auto layout = info<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        layout.bindingCount = static_cast<std::uint32_t>(bindings.size());
        layout.pBindings = bindings.data();
        check(vkCreateDescriptorSetLayout(device, &layout, nullptr, &setLayout), "create descriptor layout");
        const VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3};
        auto pool = info<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &poolSize;
        check(vkCreateDescriptorPool(device, &pool, nullptr, &descriptorPool), "create descriptor pool");
        auto setInfo = info<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        setInfo.descriptorPool = descriptorPool;
        setInfo.descriptorSetCount = 1;
        setInfo.pSetLayouts = &setLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        check(vkAllocateDescriptorSets(device, &setInfo, &set), "allocate descriptors");

        std::array<VkDescriptorBufferInfo, 3> ranges{};
        std::array<VkWriteDescriptorSet, 3> writes{};
        for (std::uint32_t i = 0; i < writes.size(); ++i) {
            const auto range=descriptorRanges[i]?descriptorRanges[i]:buffers[i].size;
            if(range>buffers[i].size||range%sizeof(std::uint32_t)!=0)
                throw std::runtime_error("Invalid software probe descriptor range");
            ranges[i] = {buffers[i].buffer, 0, range};
            writes[i] = info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            writes[i].dstSet = set;
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[i].pBufferInfo = &ranges[i];
        }
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);

        auto pipelineLayoutInfo = info<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &setLayout;
        check(vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &pipelineLayout), "create pipeline layout");
        auto stage = info<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = shader;
        stage.pName = "main";
        auto pipelineInfo = info<VkComputePipelineCreateInfo>(VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO);
        pipelineInfo.stage = stage;
        pipelineInfo.layout = pipelineLayout;
        check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline), "create BVG pipeline");

        auto begin = info<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        check(vkBeginCommandBuffer(command, &begin), "begin reusable command buffer");
        auto barrier = info<VkMemoryBarrier>(VK_STRUCTURE_TYPE_MEMORY_BARRIER);
        barrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
            1, &barrier, 0, nullptr, 0, nullptr);
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &set, 0, nullptr);
        vkCmdDispatch(command, groups, groupsY, 1);
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
            1, &barrier, 0, nullptr, 0, nullptr);
        check(vkEndCommandBuffer(command), "end compute command");
    }

    void submitAndWait(std::uint32_t test) {
        check(vkResetFences(device, 1, &fence), "reset fence");
        auto submit = info<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        workPending = true;
        const auto submitResult = vkQueueSubmit(queue, 1, &submit, fence);
        if (submitResult != VK_SUCCESS) {
            std::cerr << "Submit result=" << submitResult << " in case " << test << '\n';
            check(submitResult, "submit BVG dispatch");
        }
        const auto waitResult = vkWaitForFences(device, 1, &fence, VK_TRUE, fenceBudgetNs);
        if (waitResult != VK_SUCCESS) {
            std::cerr << "Fence result=" << waitResult << " in case " << test << '\n';
            check(waitResult, "wait for BVG dispatch (10s budget)");
        }
        workPending = false;
    }

    void verify() {
        std::mt19937 rng(390040u);
        for (std::uint32_t test = 0; test < cases; ++test) {
            std::array<std::uint32_t, count> input{}, expected{}, actual{};
            if (test == 1) input.front() = 1;
            else if (test == 2) input.back() = capacity;
            else if (test == 3) input.back() = capacity + 1;
            else if (test == 4) { input[8] = capacity - 1; input[9] = 1; }
            else if (test == 5) { input[8] = capacity; input[9] = 1; }
            else if (test == 6) input.fill(900);
            else if (test >= 7)
                for (auto& x : input) x = (rng() % 4 == 0) ? static_cast<std::uint32_t>(rng() % 2000) : 0u;

            std::exclusive_scan(input.begin(), input.end(), expected.begin(), 0u);
            const auto total = std::accumulate(input.begin(), input.end(), 0u);
            const auto accepted = total <= capacity ? total : 0u;
            // Poison buffers afresh: a skipped or stale dispatch cannot pass.
            std::memcpy(buffers[0].mapped, input.data(), sizeof(input));
            std::memset(buffers[1].mapped, 0xff, static_cast<std::size_t>(buffers[1].size));
            std::memset(buffers[2].mapped, 0xff, static_cast<std::size_t>(buffers[2].size));

            submitAndWait(test);

            std::array<std::uint32_t, 4> head{};
            std::array<std::uint32_t, 3> indirect{};
            std::memcpy(actual.data(), buffers[0].mapped, sizeof(actual));
            std::memcpy(head.data(), buffers[1].mapped, sizeof(head));
            std::memcpy(indirect.data(), buffers[2].mapped, sizeof(indirect));
            const std::array<std::uint32_t, 3> expectedArgs{(accepted + 31) / 32, 1, 1};
            const std::array<std::uint32_t, 4> expectedHead{accepted, total, 0xffffffffu, 0xffffffffu};
            if (actual != expected || head != expectedHead || indirect != expectedArgs)
                throw std::runtime_error("BVG prefix/header/indirect readback mismatch in case " + std::to_string(test));
            if (validationErrors.load(std::memory_order_relaxed))
                throw std::runtime_error("Vulkan validation found errors");
        }
    }

    // Feed the real scatter shader the CPU reference's bucket offsets and
    // accepted-count header. Atomics deliberately do not promise within-bin
    // ordering; compare exact membership, histogram cursors and untouched
    // storage instead of accidentally requiring a particular scheduler.
    void verifyScatter(bool compact) {
        const auto keyWords = scatterPixels + (compact ? 8 * scatterCapacity : 0u);
        std::mt19937 rng(390041u);
        for (std::uint32_t test = 0; test < scatterCases; ++test) {
            std::vector<std::uint32_t> input(keyWords, poison);
            std::array<std::uint32_t, count> counts{}, offsets{}, actualHist{};
            std::vector<std::vector<std::uint32_t>> bins(count);
            for (std::uint32_t id = 0; id < scatterPixels; ++id) {
                std::uint32_t key = poison;
                switch (test) {
                case 0: break; // all invalid
                case 1: if (id == 0) key = 0; else if (id == scatterPixels-1) key = count-1; break;
                case 2: key = id % count; break; // overflowing capacity
                case 3: if (id < scatterCapacity) key = id % count; break; // exact capacity
                case 4: if (id <= scatterCapacity) key = id % count; break; // one too many
                case 5: if (id < scatterCapacity) key = 8; break; // single contended atomics bin
                case 6: if (id % 4 == 0) key = (id % 8 == 0) ? 8u : 9u; break;
                default: if (rng() % 4 == 0) key = static_cast<std::uint32_t>(rng() % count); break;
                }
                if (key < count) {
                    ++counts[key];
                    bins[key].push_back(id);
                    input[id] = compact ? key + 1u : key;
                } else {
                    // Both shader-specific invalid encodings, including one
                    // just beyond the legal range and the all-ones sentinel.
                    input[id] = compact ? (id % 2 == 0 ? 0u : count + 1u)
                                        : (id % 2 == 0 ? count : poison);
                }
            }
            std::exclusive_scan(counts.begin(), counts.end(), offsets.begin(), 0u);
            const auto total = std::accumulate(counts.begin(), counts.end(), 0u);
            const auto accepted = total <= scatterCapacity ? total : 0u;
            std::vector<std::uint32_t> queueData(scatterCapacity + 2, poison);
            queueData[0] = accepted;
            queueData[1] = total;
            std::memcpy(buffers[0].mapped, input.data(), input.size() * sizeof(input.front()));
            std::memcpy(buffers[1].mapped, offsets.data(), sizeof(offsets));
            std::memcpy(buffers[2].mapped, queueData.data(), queueData.size() * sizeof(queueData.front()));
            submitAndWait(test);

            std::vector<std::uint32_t> actualInput(input.size());
            std::memcpy(actualInput.data(), buffers[0].mapped, actualInput.size() * sizeof(actualInput.front()));
            std::memcpy(actualHist.data(), buffers[1].mapped, sizeof(actualHist));
            std::memcpy(queueData.data(), buffers[2].mapped, queueData.size() * sizeof(queueData.front()));
            if (compact) std::fill_n(input.begin(), scatterPixels, 0u);
            if (actualInput != input || queueData[0] != accepted || queueData[1] != total)
                throw std::runtime_error("BVG scatter input/header mismatch in case " + std::to_string(test));
            for (std::size_t k = 0; k < count; ++k) {
                const auto expectedCursor = offsets[k] + (accepted ? counts[k] : 0u);
                if (actualHist[k] != expectedCursor)
                    throw std::runtime_error("BVG scatter histogram mismatch in case " + std::to_string(test));
                if (!accepted) continue;
                auto first = queueData.begin() + static_cast<std::ptrdiff_t>(2u + offsets[k]);
                auto last = first + static_cast<std::ptrdiff_t>(counts[k]);
                std::sort(first, last);
                if (!std::equal(first, last, bins[k].begin(), bins[k].end()))
                    throw std::runtime_error("BVG scatter queue membership mismatch in case " + std::to_string(test));
            }
            if (!std::all_of(queueData.begin() + static_cast<std::ptrdiff_t>(accepted + 2u), queueData.end(),
                    [](std::uint32_t v) { return v == poison; }))
                throw std::runtime_error("BVG scatter overwrote unused queue in case " + std::to_string(test));
            if (validationErrors.load(std::memory_order_relaxed))
                throw std::runtime_error("Vulkan validation found errors");
        }
    }

};

using GuardedWords=std::array<std::vector<std::uint32_t>,3>;
using WordRanges=std::array<std::uint32_t,3>;
constexpr std::uint32_t guard=0x9a7c531du;
GuardedWords guardedInput(const WordRanges& ranges) {
    GuardedWords data;
    for(std::size_t i=0;i<3;++i)data[i].assign(ranges[i]+8u,guard);
    return data;
}
// Allocate guard words beyond every descriptor range and compare all
// backing memory after a real, validation-enabled CPU Vulkan dispatch.
void runGuarded(const std::vector<std::uint32_t>& shader,const char* label,
                const WordRanges& ranges,const GuardedWords& input,
                const GuardedWords& expected,std::uint32_t groups=1,
                std::uint32_t groupsY=1) {
    Probe probe;probe.open();
    std::array<VkDeviceSize,3> backing{},visible{};
    for(std::size_t i=0;i<3;++i) {
        if(input[i].size()!=expected[i].size()||input[i].size()!=ranges[i]+8u)
            throw std::runtime_error("Invalid guarded fixture");
        backing[i]=input[i].size()*sizeof(std::uint32_t);
        visible[i]=ranges[i]*sizeof(std::uint32_t);
    }
    probe.configure(shader,backing,groups,visible,groupsY);
    for(std::size_t i=0;i<3;++i)
        std::memcpy(probe.buffers[i].mapped,input[i].data(),static_cast<std::size_t>(backing[i]));
    probe.submitAndWait(0);
    for(std::size_t i=0;i<3;++i) {
        std::vector<std::uint32_t> actual(input[i].size());
        std::memcpy(actual.data(),probe.buffers[i].mapped,static_cast<std::size_t>(backing[i]));
        if(actual!=expected[i])
            throw std::runtime_error(std::string("BVG guarded descriptor mismatch: ")+label+
                ", binding "+std::to_string(i));
    }
    if(probe.validationErrors.load(std::memory_order_relaxed))
        throw std::runtime_error("BVG guarded validation error");
    std::cout<<"PASS guarded BVG: "<<label<<std::endl;
}
void verifyPrefixBounds(const std::vector<std::uint32_t>& shader) {
    const std::array<WordRanges,5> invalid{{{2303,6,3},{2305,6,3},{2304,1,3},{2304,6,2},{1,1,1}}};
    const std::array<const char*,5> names{{"short histogram","oversized histogram","short queue header","short indirect arguments","all short"}};
    for(std::size_t i=0;i<invalid.size();++i) {
        const auto& ranges=invalid[i];auto input=guardedInput(ranges);
        std::fill_n(input[0].begin(),ranges[0],1u);
        auto expected=input;
        expected[1][0]=0u;
        if(ranges[1]>=2u)expected[1][1]=0u;
        expected[2][0]=0u;
        if(ranges[2]>=2u)expected[2][1]=1u;
        if(ranges[2]>=3u)expected[2][2]=1u;
        runGuarded(shader,names[i],ranges,input,expected);
    }
    constexpr WordRanges ranges{2304,6,3};
    const std::array<const char*,4> arithmetic{{"same-lane uint overflow","cross-lane uint overflow",
        "exact capacity and extra workgroup","one beyond capacity remains fail closed"}};
    for(std::size_t test=0;test<arithmetic.size();++test) {
        auto input=guardedInput(ranges);
        std::fill_n(input[0].begin(),ranges[0],0u);
        if(test==0){input[0][0]=0xfffffffeu;input[0][1]=3u;}
        else if(test==1){input[0][8]=0xfffffffeu;input[0][9]=3u;}
        else if(test==2){input[0][8]=2u;input[0][9]=2u;}
        else {input[0][8]=2u;input[0][9]=3u;}
        auto expected=input;
        // Independent wide integer oracle, clamp only on publication.
        std::uint64_t sum=0;
        for(std::uint32_t i=0;i<ranges[0];++i) {
            expected[0][i]=static_cast<std::uint32_t>(std::min<std::uint64_t>(sum,UINT32_MAX));
            sum+=input[0][i];
        }
        const auto capacityWords=ranges[1]-2u;
        const auto accepted=sum<=capacityWords?static_cast<std::uint32_t>(sum):0u;
        expected[1][0]=accepted;
        expected[1][1]=static_cast<std::uint32_t>(std::min<std::uint64_t>(sum,UINT32_MAX));
        expected[2][0]=accepted/32u+(accepted%32u!=0u?1u:0u);
        expected[2][1]=expected[2][2]=1u;
        runGuarded(shader,arithmetic[test],ranges,input,expected,test==2?2u:1u);
    }
    std::cout<<"PASS software Vulkan BVG prefix bounds: 9 cases, exact guarded ranges, saturated totals and fail-closed overflow"<<std::endl;
}
void verifyCompactBounds(const std::vector<std::uint32_t>& shader) {
    const std::array<WordRanges,4> invalid{{{8,4,1},{31,4,6},{36,4,6},{32,4,6}}};
    const std::array<const char*,4> names{{"short compact queue header","insufficient result reserve",
        "accepted beyond capacity","exact reserve contains no pixels"}};
    for(std::size_t i=0;i<invalid.size();++i) {
        const auto& ranges=invalid[i];auto input=guardedInput(ranges);
        std::fill_n(input[0].begin(),ranges[0],1u);
        std::fill_n(input[1].begin(),ranges[1],0u);
        if(ranges[2]>=2u){input[2][0]=i==2?5u:0u;input[2][1]=input[2][0];}
        runGuarded(shader,names[i],ranges,input,input,2u);
    }
    constexpr WordRanges ranges{36,4,6};
    for(unsigned test=0;test<2;++test) {
        auto input=guardedInput(ranges);
        input[0][0]=1u;input[0][1]=0u;input[0][2]=2u;input[0][3]=0u;
        input[1][0]=0u;input[1][1]=1u;input[1][2]=input[1][3]=2u;
        input[2][0]=test?2u:0u;input[2][1]=2u;
        auto expected=input;
        std::fill_n(expected[0].begin(),4u,0u);
        if(test) {
            expected[1][0]=1u;expected[1][1]=2u;
            expected[2][2]=0u;expected[2][3]=2u;
        }
        runGuarded(shader,test?"valid compact layout and extra Y group":"valid zero accepted clears pixel map",
            ranges,input,expected,2u,test?2u:1u);
    }
    std::cout<<"PASS software Vulkan BVG compact scatter bounds: 6 cases, exact guarded ranges and pixel/queue boundaries"<<std::endl;
}
} // namespace

int main(int argc, char** argv) {
    std::cout<<"CTEST_FULL_OUTPUT"<<std::endl;
    if(argc>1&&std::string(argv[1])=="--gpu-assisted"){enableGpuAssisted=true;--argc;++argv;}
    const bool prefix = argc == 2;
    const bool scatter = argc == 3 && std::string(argv[1]) == "--scatter";
    const bool compact = argc == 3 && std::string(argv[1]) == "--compact-scatter";
    if (!prefix && !scatter && !compact) {
        std::cerr << "Usage: black_linux_bvg_compute_probe [--gpu-assisted] [--scatter|--compact-scatter] <BVG SPIR-V path>\n";
        return EXIT_FAILURE;
    }
    try {
        const auto words = readShader(argv[prefix ? 1 : 2]);
        {
            Probe probe;
            probe.open();
            if (prefix) {
                probe.configure(words, {count * sizeof(std::uint32_t),
                    (capacity + 2) * sizeof(std::uint32_t), 3 * sizeof(std::uint32_t)}, 1);
                probe.verify();
            } else {
                const auto keyWords = scatterPixels + (compact ? 8 * scatterCapacity : 0u);
                probe.configure(words, {keyWords * sizeof(std::uint32_t),
                    count * sizeof(std::uint32_t), (scatterCapacity + 2) * sizeof(std::uint32_t)},
                    (scatterPixels + 63u) / 64u);
                probe.verifyScatter(compact);
            }
        }
        if(prefix)verifyPrefixBounds(words);
        else if(compact)verifyCompactBounds(words);
        if (prefix)
            std::cout << "PASS software Vulkan BVG prefix: " << cases << " cases, " << cases * count
                      << " exact offsets, queue/header and indirect arguments, zero validation errors.\n";
        else
            std::cout << "PASS software Vulkan BVG " << (compact ? "compact scatter" : "scatter") << ": "
                      << scatterCases << " cases, " << scatterCases * scatterPixels
                      << " pixel slots, " << scatterCases * count
                      << " histogram cursors, exact bucket membership, header and untouched storage, zero validation errors.\n";
        std::cout << "CPU-type Vulkan adapter only; no physical GPU or performance claim.\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& e) {
        std::cerr << "FAIL software Vulkan BVG compute: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
