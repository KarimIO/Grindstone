#include <cassert>

#include <set>
#include <algorithm>
#include <array>
#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>
#include <GLFW/glfw3.h>

#include <GFSDK_Aftermath.h>
#include "GFSDK_Aftermath_GpuCrashDump.h"
#include "GFSDK_Aftermath_GpuCrashDumpDecoding.h"

#include <Common/Logger.hpp>
#include <EngineCore/EngineCore.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>

#include <Grindstone.RHI.Vulkan/include/VulkanWindowGraphicsBinding.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanCore.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanCommandBuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanSampler.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanImage.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanFramebuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanGraphicsPipeline.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanComputePipeline.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanPipelineLayout.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanRenderPass.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanVertexArrayObject.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanBuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanDescriptorSet.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanDescriptorSetLayout.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanFormat.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanUtils.hpp>
#include <Grindstone.RHI.Vulkan/include/GpuCrashTracker/NsightAftermathGpuCrashTracker.h>

#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"

namespace Base = Grindstone::GraphicsAPI;
namespace Vulkan = Grindstone::GraphicsAPI::Vulkan;
using namespace Grindstone::Memory;

const int MAX_FRAMES_IN_FLIGHT = 2;

const float B_IN_KB = 1024;
const float KB_IN_MB = 1024;
const float MB_IN_GB = 1024;
const float HEAP_SIZE_IN_GB_MULTIPLIER = 1.0f / B_IN_KB / KB_IN_MB / MB_IN_GB;

const size_t DISCRETE_GPU_BONUS = 200;
const size_t INTEGRATED_GPU_BONUS = 100;
const float HEAP_SCORE_MULTIPLIER = 10.0f;

const std::vector<const char*> validationLayers = {
	"VK_LAYER_KHRONOS_validation"
};

std::vector<const char*> requiredDeviceExtensions = {
	VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME,
	VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
	VK_KHR_SWAPCHAIN_EXTENSION_NAME,
	VK_GOOGLE_HLSL_FUNCTIONALITY_1_EXTENSION_NAME,
	VK_GOOGLE_USER_TYPE_EXTENSION_NAME,
};

#ifdef NDEBUG
const bool enableValidationLayers = false;
#else
const bool enableValidationLayers = true;
#endif

constexpr auto vkApiVersion = VK_API_VERSION_1_3;

static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(
	VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
	[[maybe_unused]] VkDebugUtilsMessageTypeFlagsEXT messageType,
	const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
	[[maybe_unused]] void* pUserData
) {
	if (pCallbackData->messageIdNumber == 1402107823 || -507995293 == pCallbackData->messageIdNumber || 941228658 == pCallbackData->messageIdNumber || pCallbackData->messageIdNumber == 941228658) {
		return VK_FALSE;
	}

	Grindstone::LogSeverity logSeverity = Grindstone::LogSeverity::Info;
	switch (messageSeverity) {
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
		logSeverity = Grindstone::LogSeverity::Error;
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
		logSeverity = Grindstone::LogSeverity::Warning;
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
		logSeverity = Grindstone::LogSeverity::Info;
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
		logSeverity = Grindstone::LogSeverity::Trace;
		break;
	}

	GPRINT_TYPED(logSeverity, Grindstone::LogSource::GraphicsAPI, pCallbackData->messageIdNumber, pCallbackData->pMessage);

	return VK_FALSE;
}

static VkResult CreateDebugUtilsMessengerEXT(VkInstance instance, const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkDebugUtilsMessengerEXT* pDebugMessenger) {
	auto func = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
	if (func != nullptr) {
		return func(instance, pCreateInfo, pAllocator, pDebugMessenger);
	}
	else {
		return VK_ERROR_EXTENSION_NOT_PRESENT;
	}
}

static void DestroyDebugUtilsMessengerEXT(VkInstance instance, VkDebugUtilsMessengerEXT debugMessenger, const VkAllocationCallbacks* pAllocator) {
	auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
	if (func != nullptr) {
		func(instance, debugMessenger, pAllocator);
	}
}

static std::pair<const char*, Grindstone::GraphicsAPI::VendorType> GetVendorNameFromID(uint32_t vendorID) {
	using VendorType = Grindstone::GraphicsAPI::VendorType;

	switch (vendorID) {
	case 0x1002:
		return { "Advanced Micro Devices (AMD)", VendorType::AMD };
	case 0x1010:
		return { "Imagination Technologies", VendorType::Imagination };
	case 0x10DE:
		return { "NVIDIA Corporation", VendorType::Nvidia };
	case 0x13B5:
		return { "Arm Limited", VendorType::Arm };
	case 0x5143:
		return { "Qualcomm Technologies, Inc.", VendorType::Qualcomm };
	case 0x163C:
	case 0x8086:
	case 0x8087:
		return { "Intel Corporation", VendorType::Intel };
	default:
		return { "Unknown", VendorType::Unknown };
	}
};

static bool IsExtensionSupported(const std::vector<VkExtensionProperties>& supportedExtensions, const char* extensionName) {
	return std::find_if(
		supportedExtensions.begin(),
		supportedExtensions.end(),
		[extensionName](const VkExtensionProperties& o) { return strcmp(o.extensionName, extensionName) == 0; }
	) != supportedExtensions.end();
}

Vulkan::Core *Vulkan::Core::graphicsWrapper = nullptr;

bool Vulkan::Core::Initialize(const Base::Core::CreateInfo& ci) {
	apiType = API::Vulkan;
	graphicsWrapper = this;
	debug = ci.debug;
	primaryWindow = ci.window;

	CreateInstance();
	auto wgb = AllocatorCore::Allocate<Vulkan::WindowGraphicsBinding>();
	primaryWindow->AddBinding(wgb);
	wgb->Initialize(primaryWindow);
	if (ci.debug) {
		SetupDebugMessenger();
	}

	PickPhysicalDevice();
	CreateLogicalDevice();
	CreateAllocator();

	pfnDebugUtilsSetObjectName = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(vkGetDeviceProcAddr(device, "vkSetDebugUtilsObjectNameEXT"));
	Vulkan::CommandBuffer::SetupDebugLabelUtils(instance);

	if (primaryWindow->IsSwapchainControlledByEngine()) {
		wgb->CreateSwapChain();
	}
	wgb->CreateSyncObjects();
	CreateCommandPool();
	CreateDescriptorPool();

	VkQueryPoolCreateInfo queryPoolInfo{
		.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
		.queryType = VK_QUERY_TYPE_TIMESTAMP,
		.queryCount = static_cast<uint32_t>(1024),
	};

	[[maybe_unused]]VkResult queryPoolCreationResult = vkCreateQueryPool(device, &queryPoolInfo, nullptr, &timestampQueryPool);
	GS_ASSERT_ENGINE(queryPoolCreationResult == VK_SUCCESS);

	descriptorSetLayoutCache.SetFactory([this](const auto& ci) -> Base::DescriptorSetLayout* { return this->CreateDescriptorSetLayout(ci); });
	descriptorSetLayoutCache.SetDeleter([this](auto ptr) { return this->DeleteDescriptorSetLayout(ptr); });
	
	pipelineLayoutCache.SetFactory([this](const auto& ci) -> Base::PipelineLayout* { return this->CreatePipelineLayout(ci); });
	pipelineLayoutCache.SetDeleter([this](auto ptr) { return this->DeletePipelineLayout(ptr); });
	
	graphicsPipelineCache.SetFactory([this](const auto& ci) -> Base::GraphicsPipeline* { return this->CreateGraphicsPipeline(ci); });
	graphicsPipelineCache.SetDeleter([this](auto ptr) { return this->DeleteGraphicsPipeline(ptr); });
	
	samplerCache.SetFactory([this](const auto& ci) -> Base::Sampler* { return this->CreateSampler(ci); });
	samplerCache.SetDeleter([this](auto ptr) { return this->DeleteSampler(ptr); });

	return true;
}

VkQueryPool Vulkan::Core::GetQueryPool() const {
	return timestampQueryPool;
}

void Vulkan::Core::GetTimestamps(uint64_t* dataPtr, size_t count) {
	vkGetQueryPoolResults(
		device,
		timestampQueryPool,
		0, // firstQuery
		static_cast<uint32_t>(count), // queryCount
		count * 2 * sizeof(uint64_t),	// dataSize
		dataPtr, // array output
		2 * sizeof(uint64_t), // stride
		VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT
	);
}

void Vulkan::Core::CreateAllocator() {
	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.vulkanApiVersion = vkApiVersion;
	allocatorInfo.physicalDevice = physicalDevice;
	allocatorInfo.device = device;
	allocatorInfo.instance = instance;

	vmaCreateAllocator(&allocatorInfo, &allocator);
}

void Vulkan::Core::CreateInstance() {
	bool areValidationLayersFound = CheckValidationLayerSupport();
	if (enableValidationLayers && !areValidationLayersFound) {
		GPRINT_ERROR(LogSource::GraphicsAPI, "Vulkan validation support is requested, but not available. Please install https://vulkan.lunarg.com/");
	}

	VkApplicationInfo appInfo = {};
	appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	appInfo.pApplicationName = "Grindstone";
	appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
	appInfo.pEngineName = "Grindstone Engine";
	appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
	appInfo.apiVersion = vkApiVersion;

	VkValidationFeatureEnableEXT enables[] = {
		VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT,
		VK_VALIDATION_FEATURE_ENABLE_BEST_PRACTICES_EXT,
		VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT,
	};

	VkValidationFeaturesEXT features{
		.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
		.enabledValidationFeatureCount = 3,
		.pEnabledValidationFeatures = enables
	};

	VkInstanceCreateInfo createInfo = {
		.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.pNext = &features,
		.pApplicationInfo = &appInfo
	};

	std::vector<const char*> usedExtensions = GetRequiredExtensions();

	uint32_t extensionCount = 0;
	vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
	std::vector<VkExtensionProperties> supportedExtensions(extensionCount);
	vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, supportedExtensions.data());

	// Check required extensions.
	std::vector<const char*> missingExtensions;
	for (const char* extensionName : usedExtensions) {
		bool isFound = IsExtensionSupported(supportedExtensions, extensionName);
		if (!isFound) {
			missingExtensions.emplace_back(extensionName);
		}
	}

	if (!missingExtensions.empty()) {
		std::string missingExtensionsStr;

		for (auto missingExtension : missingExtensions) {
			missingExtensionsStr += std::string("\n - ") + missingExtension;
		}

		GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan required extensions not supported:{}", missingExtensionsStr);
	}

	// Add optional extensions.
	bool isDebugUtilsSupported = IsExtensionSupported(supportedExtensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	if (isDebugUtilsSupported) {
		usedExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	}
	else {
		GPRINT_WARN(LogSource::GraphicsAPI, "Vulkan Debug Utilities extension not supported.");
	}

	createInfo.enabledExtensionCount = static_cast<uint32_t>(usedExtensions.size());
	createInfo.ppEnabledExtensionNames = usedExtensions.data();

	VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo;
	if (enableValidationLayers && areValidationLayersFound) {
		createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
		createInfo.ppEnabledLayerNames = validationLayers.data();

		PopulateDebugMessengerCreateInfo(debugCreateInfo);
		createInfo.pNext = (VkDebugUtilsMessengerCreateInfoEXT*)&debugCreateInfo;
	}
	else {
		createInfo.enabledLayerCount = 0;
		createInfo.ppEnabledLayerNames = nullptr;

		createInfo.pNext = nullptr;
	}

	if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to create instance!");
	}
}

GpuCrashTracker& Vulkan::Core::GetGpuCrashTracker() {
	return *gpuCrashTracker;
}

void Vulkan::Core::SetupDebugMessenger() {
	if (!enableValidationLayers) return;

	VkDebugUtilsMessengerCreateInfoEXT createInfo;
	PopulateDebugMessengerCreateInfo(createInfo);

	if (CreateDebugUtilsMessengerEXT(instance, &createInfo, nullptr, &debugMessenger) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to set up debug messenger!");
	}
}

void Vulkan::Core::PickPhysicalDevice() {
	uint32_t deviceCount = 0;
	vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);

	if (deviceCount == 0) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to find GPUs with Vulkan:: support!");
	}

	std::vector<VkPhysicalDevice> devices(deviceCount);
	vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

	uint16_t scoreMax = 0;

	for (const VkPhysicalDevice& testPhysicalDevice : devices) {
		uint16_t score = ScoreDevice(testPhysicalDevice);
		if (score > scoreMax) {
			physicalDevice = testPhysicalDevice;
			scoreMax = score;
		}
	}

	if (physicalDevice == VK_NULL_HANDLE) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan: Failed to find a suitable GPU!");
	}

	VkPhysicalDeviceProperties gpuProperties{};
	vkGetPhysicalDeviceProperties(physicalDevice, &gpuProperties);

	GPRINT_INFO(LogSource::GraphicsAPI, "Timestamp Period: {}", gpuProperties.limits.timestampPeriod);
	GPRINT_INFO(LogSource::GraphicsAPI, "Timestamp Compute & Graphics: {}", gpuProperties.limits.timestampComputeAndGraphics ? "true" : "false");

	GPRINT_INFO(LogSource::GraphicsAPI, "Using Device: {}", gpuProperties.deviceName);

	auto [newVendorName, newVendorType] = GetVendorNameFromID(gpuProperties.vendorID);
	if (newVendorType == VendorType::Unknown || vendorType == VendorType::Unset) {
		vendorName = std::string("Unknown Vendor(") + std::to_string(gpuProperties.vendorID) + ")";
	}
	else {
		vendorName = newVendorName;
	}
	vendorType = newVendorType;
	adapterName = gpuProperties.deviceName;

	unsigned int versionMajor = (gpuProperties.apiVersion >> 22) & 0x3FF;
	unsigned int versionMinor = (gpuProperties.apiVersion >> 12) & 0x3FF;
	unsigned int versionPatch = (gpuProperties.apiVersion) & 0xfff;
	apiVersion = std::to_string(versionMajor)+"."+ std::to_string(versionMinor) + "." + std::to_string(versionPatch);

	QueueFamilyIndices indices = FindQueueFamilies(physicalDevice);
	graphicsFamily = indices.graphicsFamily;
	presentFamily = indices.presentFamily;
}

void Vulkan::Core::CreateLogicalDevice() {
	std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
	std::set<uint32_t> uniqueQueueFamilies = { graphicsFamily, presentFamily };

	float queuePriority = 1.0f;
	for (uint32_t queueFamily : uniqueQueueFamilies) {
		VkDeviceQueueCreateInfo queueCreateInfo = {};
		queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
		queueCreateInfo.queueFamilyIndex = queueFamily;
		queueCreateInfo.queueCount = 1;
		queueCreateInfo.pQueuePriorities = &queuePriority;
		queueCreateInfos.push_back(queueCreateInfo);
	}

	VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR computeShaderDerivativeFeatures{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR,
		.pNext = nullptr,
		.computeDerivativeGroupQuads = VK_TRUE,
		.computeDerivativeGroupLinear = VK_TRUE
	};

	VkPhysicalDeviceVulkan13Features deviceFeatures13 {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
		.pNext = &computeShaderDerivativeFeatures,
		.synchronization2 = VK_TRUE,
		.dynamicRendering = VK_TRUE,
	};

	VkPhysicalDeviceVulkan12Features deviceFeatures12 {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
		.pNext = &deviceFeatures13
	};

	VkPhysicalDeviceVulkan11Features deviceFeatures11 {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
		.pNext = &deviceFeatures12,
		.shaderDrawParameters = VK_TRUE,
	};

	VkPhysicalDeviceFeatures2 deviceFeatures2 {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
		.pNext = &deviceFeatures11,
		.features = {
			.multiDrawIndirect = VK_TRUE,
			.fillModeNonSolid = VK_TRUE,
			.samplerAnisotropy = VK_TRUE,
			.fragmentStoresAndAtomics = VK_TRUE,
		},
	};

	// Handle optional features
	uint32_t extensionCount = 0;
	vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
	std::vector<VkExtensionProperties> supportedExtensions(extensionCount);
	vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, supportedExtensions.data());

	std::vector<const char*> usedDeviceExtensions = requiredDeviceExtensions;

	void* firstDeviceFeature = &deviceFeatures2;

	VkPhysicalDeviceFaultFeaturesEXT faultFeatures{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT,
		.deviceFault = VK_TRUE,
	};

	if (debug && IsExtensionSupported(supportedExtensions, VK_EXT_DEVICE_FAULT_EXTENSION_NAME)) {
		usedDeviceExtensions.emplace_back(VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
		faultFeatures.pNext = firstDeviceFeature;
		firstDeviceFeature = &faultFeatures;
	}

	VkDeviceDiagnosticsConfigFlagsNV aftermathFlags =
		VK_DEVICE_DIAGNOSTICS_CONFIG_ENABLE_AUTOMATIC_CHECKPOINTS_BIT_NV |  // Enable automatic call stack checkpoints.
		VK_DEVICE_DIAGNOSTICS_CONFIG_ENABLE_RESOURCE_TRACKING_BIT_NV |      // Enable tracking of resources.
		VK_DEVICE_DIAGNOSTICS_CONFIG_ENABLE_SHADER_DEBUG_INFO_BIT_NV |      // Generate debug information for shaders.
		VK_DEVICE_DIAGNOSTICS_CONFIG_ENABLE_SHADER_ERROR_REPORTING_BIT_NV;  // Enable additional runtime shader error reporting.

	VkDeviceDiagnosticsConfigCreateInfoNV aftermathInfo{
		.sType = VK_STRUCTURE_TYPE_DEVICE_DIAGNOSTICS_CONFIG_CREATE_INFO_NV,
		.flags = aftermathFlags
	};

	if (debug &&
		vendorType == VendorType::Nvidia &&
		IsExtensionSupported(supportedExtensions, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME) &&
		IsExtensionSupported(supportedExtensions, VK_NV_DEVICE_DIAGNOSTICS_CONFIG_EXTENSION_NAME)
	) {
		static GpuCrashTracker::MarkerMap markerMap;
		gpuCrashTracker = Grindstone::Memory::AllocatorCore::Allocate<GpuCrashTracker>(markerMap);
		gpuCrashTracker->Initialize(true);

		usedDeviceExtensions.emplace_back(VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
		usedDeviceExtensions.emplace_back(VK_NV_DEVICE_DIAGNOSTICS_CONFIG_EXTENSION_NAME);
		aftermathInfo.pNext = firstDeviceFeature;
		firstDeviceFeature = &aftermathInfo;
	}

	VkDeviceCreateInfo createInfo {
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.pNext = firstDeviceFeature,
		.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size()),
		.pQueueCreateInfos = queueCreateInfos.data(),
		.enabledLayerCount = 0,				// DEPRECATED, use instance layers.
		.ppEnabledLayerNames = nullptr,		// DEPRECATED, use instance layers.
		.enabledExtensionCount = static_cast<uint32_t>(usedDeviceExtensions.size()),
		.ppEnabledExtensionNames = usedDeviceExtensions.data(),
	};

	if (vkCreateDevice(physicalDevice, &createInfo, nullptr, &device) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to create logical device!");
	}

	vkGetDeviceQueue(device, graphicsFamily, 0, &graphicsQueue);
	vkGetDeviceQueue(device, presentFamily, 0, &presentQueue);
}

void Vulkan::Core::CreateCommandPool() {
	VkCommandPoolCreateInfo poolCreateInfo = {};
	poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	poolCreateInfo.queueFamilyIndex = graphicsFamily;

	if (vkCreateCommandPool(device, &poolCreateInfo, allocator->GetAllocationCallbacks(), &commandPoolGraphics) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to create graphics command pool!");
	}
}

bool Vulkan::Core::CheckValidationLayerSupport() {
	uint32_t layerCount;
	vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

	std::vector<VkLayerProperties> availableLayers(layerCount);
	vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

	for (const char* layerName : validationLayers) {
		bool layerFound = false;

		for (const auto& layerProperties : availableLayers) {
			if (strcmp(layerName, layerProperties.layerName) == 0) {
				layerFound = true;
				break;
			}
		}

		if (!layerFound) {
			return false;
		}
	}

	return true;
}

Vulkan::QueueFamilyIndices Vulkan::Core::FindQueueFamilies(VkPhysicalDevice testPhysicaldevice) {
	QueueFamilyIndices indices;

	uint32_t queueFamilyCount = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(testPhysicaldevice, &queueFamilyCount, nullptr);

	std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
	vkGetPhysicalDeviceQueueFamilyProperties(testPhysicaldevice, &queueFamilyCount, queueFamilies.data());

	int i = 0;
	for (const VkQueueFamilyProperties& queueFamily : queueFamilies) {
		if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
			indices.graphicsFamily = i;
			indices.hasGraphicsFamily = true;
		}

		if (glfwGetPhysicalDevicePresentationSupport(instance, testPhysicaldevice, i)) {
			indices.presentFamily = i;
			indices.hasPresentFamily = true;
		}

		if (indices.IsComplete()) {
			break;
		}

		i++;
	}

	return indices;
}

std::vector<const char*> Vulkan::Core::GetRequiredExtensions() {
	std::vector<const char*> extensions;
	/* TODO: This was removed to switch to glfw. When supporting Win32 or Xlib again, reimplement this.
	= {
		VK_KHR_SURFACE_EXTENSION_NAME,
#ifdef VK_USE_PLATFORM_WIN32_KHR
		VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
#elif defined(VK_USE_PLATFORM_XLIB_KHR)
		VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
#endif
	};
	*/

	uint32_t glfwExtensionCount;
	const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

	uint32_t extensionCount = enableValidationLayers
		? glfwExtensionCount + 1
		: glfwExtensionCount;

	extensions.reserve(extensionCount);

	for (uint32_t i = 0; i < glfwExtensionCount; ++i) {
		extensions.push_back(glfwExtensions[i]);
	}

	return extensions;
}

void Vulkan::Core::PopulateDebugMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createInfo) {
	createInfo = {};
	createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
	createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
	createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
	createInfo.pfnUserCallback = DebugCallback;
	createInfo.pUserData = this;
}

uint16_t Vulkan::Core::ScoreDevice(VkPhysicalDevice testPhysicalDevice) {
	QueueFamilyIndices indices = FindQueueFamilies(testPhysicalDevice);

	VkPhysicalDeviceProperties gpuProps{};
	vkGetPhysicalDeviceProperties(testPhysicalDevice, &gpuProps);
	GPRINT_INFO(LogSource::GraphicsAPI, "Evaluating device '{}':", gpuProps.deviceName);

	bool extensionsSupported = CheckDeviceExtensionSupport(testPhysicalDevice);

	bool swapChainAdequate = false;
	if (extensionsSupported) {
		auto wgb = static_cast<Vulkan::WindowGraphicsBinding*>(primaryWindow->GetWindowGraphicsBinding());
		SwapChainSupportDetails swapChainSupport = wgb->QuerySwapChainSupport(testPhysicalDevice);
		swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
		GPRINT_INFO(LogSource::GraphicsAPI, "\t- Swapchain Support:");
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t- Supported Formats:");
		for (VkSurfaceFormatKHR format : swapChainSupport.formats) {
			VkFormatProperties formatProperties{};
			vkGetPhysicalDeviceFormatProperties(testPhysicalDevice, format.format, &formatProperties);
			GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- {} - {}", string_VkFormat(format.format), string_VkColorSpaceKHR(format.colorSpace));
		}

		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t- Supported Present Modes:");
		for (VkPresentModeKHR presentMode : swapChainSupport.presentModes) {
			const char* presentModeName = "Unknown";
			switch (presentMode) {
				case VK_PRESENT_MODE_IMMEDIATE_KHR: presentModeName = "Immediate"; break;
				case VK_PRESENT_MODE_MAILBOX_KHR: presentModeName = "Mailbox"; break;
				case VK_PRESENT_MODE_FIFO_KHR: presentModeName = "FIFO"; break;
				case VK_PRESENT_MODE_FIFO_RELAXED_KHR: presentModeName = "FIFO Relaxed"; break;
				case VK_PRESENT_MODE_SHARED_DEMAND_REFRESH_KHR: presentModeName = "Shared Demand Refresh"; break;
				case VK_PRESENT_MODE_SHARED_CONTINUOUS_REFRESH_KHR: presentModeName = "Shared Continuous Refresh"; break;
			}
			GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- {}", presentModeName);
		}
	}

	GPRINT_INFO(LogSource::GraphicsAPI, "\t\t- Queue Families:");
	if (indices.hasGraphicsFamily) {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- Graphics Queue Index: {}", indices.graphicsFamily);
	}
	else {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- Graphics Queue Index: NONE");
	}

	if (indices.hasPresentFamily) {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- Present Queue Index: {}", indices.presentFamily);
	}
	else {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t\t- Present Queue Index: NONE");
	}

	if (!indices.IsComplete() || !extensionsSupported || !swapChainAdequate) {
		return 0;
	}

	size_t gpuTypeScore = 0;
	if (gpuProps.deviceType == VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
		GPRINT_INFO(LogSource::GraphicsAPI, " - GPU Type: Discrete");
		gpuTypeScore += DISCRETE_GPU_BONUS;
	}
	else if (gpuProps.deviceType == VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
		GPRINT_INFO(LogSource::GraphicsAPI, " - GPU Type: Integrated");
		gpuTypeScore += INTEGRATED_GPU_BONUS;
	}

	VkPhysicalDeviceMemoryProperties memoryProps{};
	vkGetPhysicalDeviceMemoryProperties(testPhysicalDevice, &memoryProps);

	auto heapsPointer = memoryProps.memoryHeaps;
	auto heaps = std::vector<VkMemoryHeap>(heapsPointer, heapsPointer + memoryProps.memoryHeapCount);

	float heapScore = 0;
	for (const auto& heap : heaps) {
		if (heap.flags & VkMemoryHeapFlagBits::VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
			float deviceSize = heap.size * HEAP_SIZE_IN_GB_MULTIPLIER;
			GPRINT_INFO(LogSource::GraphicsAPI, " - Heap Size: {}GB", deviceSize);
			heapScore += deviceSize * HEAP_SCORE_MULTIPLIER;
			break;
		}
	}

	return static_cast<uint16_t>(heapScore + gpuTypeScore);
}

bool Vulkan::Core::CheckDeviceExtensionSupport(VkPhysicalDevice testPhysicalDevice) {
	uint32_t extensionCount;
	vkEnumerateDeviceExtensionProperties(testPhysicalDevice, nullptr, &extensionCount, nullptr);

	std::vector<VkExtensionProperties> availableExtensions(extensionCount);
	vkEnumerateDeviceExtensionProperties(testPhysicalDevice, nullptr, &extensionCount, availableExtensions.data());

	std::set<std::string> requiredExtensions(requiredDeviceExtensions.begin(), requiredDeviceExtensions.end());

	if (requiredExtensions.empty()) {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t- Supported Required Extensions: NONE");
	}
	else {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t- Supported Required Extensions:");
	}
	for (const auto& extension : availableExtensions) {
		if (requiredExtensions.contains(extension.extensionName)) {
			GPRINT_INFO(LogSource::GraphicsAPI, "\t\t- {}", extension.extensionName);
			requiredExtensions.erase(extension.extensionName);
		}
	}

	if (requiredExtensions.empty()) {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t- Unsupported Required Extensions: NONE");
	}
	else {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t- Unsupported Required Extensions:");
	}
	for (const auto& extension : requiredExtensions) {
		GPRINT_INFO(LogSource::GraphicsAPI, "\t\t- {}", extension);
	}

	return requiredExtensions.empty();
}

Vulkan::Core::~Core() {
	graphicsPipelineCache.TrimImmediately();
	pipelineLayoutCache.TrimImmediately();
	descriptorSetLayoutCache.TrimImmediately();
	samplerCache.TrimImmediately();

	vkDestroyCommandPool(device, commandPoolGraphics, allocator->GetAllocationCallbacks());
	vkDestroyDescriptorPool(device, descriptorPool, allocator->GetAllocationCallbacks());

	vkDestroyDevice(device, allocator->GetAllocationCallbacks());

	Grindstone::Memory::AllocatorCore::Free(gpuCrashTracker);

	if (enableValidationLayers) {
		DestroyDebugUtilsMessengerEXT(instance, debugMessenger, allocator->GetAllocationCallbacks());
	}

	vkDestroyInstance(instance, allocator->GetAllocationCallbacks());

}

void Vulkan::Core::WaitUntilIdle() {
	vkDeviceWaitIdle(device);
}

void Vulkan::Core::CreateDescriptorPool() {
	std::array<VkDescriptorPoolSize, 6> poolSizes = {};
	poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	poolSizes[0].descriptorCount = 1000;
	poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	poolSizes[1].descriptorCount = 1000;
	poolSizes[2].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	poolSizes[2].descriptorCount = 1000;
	poolSizes[3].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	poolSizes[3].descriptorCount = 1000;
	poolSizes[4].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
	poolSizes[4].descriptorCount = 1000;
	poolSizes[5].type = VK_DESCRIPTOR_TYPE_SAMPLER;
	poolSizes[5].descriptorCount = 1000;

	VkDescriptorPoolCreateInfo poolInfo = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
		.maxSets = static_cast<uint32_t>(poolSizes.size() * 1000),
		.poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
		.pPoolSizes = poolSizes.data()
	};

	if (vkCreateDescriptorPool(device, &poolInfo, allocator->GetAllocationCallbacks(), &descriptorPool) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "failed to create descriptor pool!");
	}
}

Vulkan::Core &Vulkan::Core::Get() {
	return *graphicsWrapper;
}

void Vulkan::Core::RegisterWindow(Window* window) {
	auto wgb = AllocatorCore::Allocate<Vulkan::WindowGraphicsBinding>();
	window->AddBinding(wgb);
	wgb->Initialize(window);
	//wgb->shareLists((VulkanWindowGraphicsBinding*)primary_window_->getWindowGraphicsBinding());
}

uint32_t Vulkan::Core::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
	VkPhysicalDeviceMemoryProperties memProperties;
	vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

	for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
		if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
			return i;
		}
	}

	GPRINT_FATAL(LogSource::GraphicsAPI, "failed to find suitable memory type!");

	return UINT32_MAX;
}

VkInstance Vulkan::Core::GetInstance() {
	return instance;
}

VkDevice Vulkan::Core::GetDevice() {
	return device;
}

VkPhysicalDevice Vulkan::Core::GetPhysicalDevice() {
	return physicalDevice;
}

VkCommandBuffer Vulkan::Core::BeginSingleTimeCommands(const char* debugName) {
	return Vulkan::BeginSingleTimeCommands(debugName);
}

uint32_t Vulkan::Core::GetGraphicsFamily() {
	return graphicsFamily;
}

void Vulkan::Core::EndSingleTimeCommands(VkCommandBuffer commandBuffer) {
	Vulkan::EndSingleTimeCommands(commandBuffer);
}

VkCommandPool Vulkan::Core::GetGraphicsCommandPool() const {
	return commandPoolGraphics;
}

void Vulkan::Core::AdjustPerspective(float *perspective) {
	perspective[1*4 + 1] *= -1;
}

void Vulkan::Core::NameObject(
	VkObjectType objectType,
	void* object,
	const char* objectName
) {
	VkDebugUtilsObjectNameInfoEXT nameInfo{};
	nameInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
	nameInfo.objectType = objectType;
	nameInfo.objectHandle = (uint64_t)object;
	nameInfo.pObjectName = objectName;
	pfnDebugUtilsSetObjectName(device, &nameInfo);
}

//==================================
// Get Text Metainfo
//==================================
const char* Vulkan::Core::GetVendorName() const {
	return vendorName.c_str();
}

const char* Vulkan::Core::GetAdapterName() const {
	return adapterName.c_str();
}

const char* Vulkan::Core::GetAPIName() const {
	return "Vulkan";
}

const char* Vulkan::Core::GetAPIVersion() const {
	return apiVersion.c_str();
}

const char* Vulkan::Core::GetDefaultShaderExtension() const {
	return ".vk.spv";
}

//==================================
// Creators
//==================================
Base::Framebuffer* Vulkan::Core::CreateFramebuffer(const Base::Framebuffer::CreateInfo& ci) {
	return static_cast<Base::Framebuffer*>(AllocatorCore::AllocateNamed<Vulkan::Framebuffer>(ci.debugName ? ci.debugName : "Vulkan::Framebuffer", ci));
}

Base::RenderPass* Vulkan::Core::CreateRenderPass(const Base::RenderPass::CreateInfo& ci) {
	return static_cast<Base::RenderPass*>(AllocatorCore::AllocateNamed<Vulkan::RenderPass>(ci.debugName ? ci.debugName : "Vulkan::RenderPass", ci));
}

Base::ComputePipeline* Vulkan::Core::CreateComputePipeline(const Base::ComputePipeline::CreateInfo& ci) {
	return static_cast<Base::ComputePipeline*>(AllocatorCore::AllocateNamed<Vulkan::ComputePipeline>(ci.debugName ? ci.debugName : "Vulkan::ComputePipeline", ci));
}

Base::GraphicsPipeline* Vulkan::Core::CreateGraphicsPipeline(const Base::GraphicsPipeline::CreateInfo& ci) {
	return static_cast<Base::GraphicsPipeline*>(AllocatorCore::AllocateNamed<Vulkan::GraphicsPipeline>(ci.pipelineData.debugName ? ci.pipelineData.debugName : "Vulkan::GraphicsPipeline", ci));
}

Base::PipelineLayout* Vulkan::Core::CreatePipelineLayout(const Base::PipelineLayout::CreateInfo& ci) {
	return static_cast<Base::PipelineLayout*>(AllocatorCore::AllocateNamed<Vulkan::PipelineLayout>(!ci.debugName.empty() ? ci.debugName.c_str() : "Vulkan::PipelineLayout", ci));
}

Base::CommandBuffer* Vulkan::Core::CreateCommandBuffer(const Base::CommandBuffer::CreateInfo& ci) {
	return static_cast<Base::CommandBuffer*>(AllocatorCore::AllocateNamed<Vulkan::CommandBuffer>(ci.debugName ? ci.debugName : "Vulkan::CommandBuffer", ci));
}

Base::VertexArrayObject* Vulkan::Core::CreateVertexArrayObject(const Base::VertexArrayObject::CreateInfo& ci) {
	return static_cast<Base::VertexArrayObject*>(AllocatorCore::AllocateNamed<Vulkan::VertexArrayObject>(ci.debugName ? ci.debugName : "Vulkan::VertexArrayObject", ci));
}

Base::Buffer* Vulkan::Core::CreateBuffer(const Base::Buffer::CreateInfo& ci) {
	return static_cast<Base::Buffer*>(AllocatorCore::AllocateNamed<Vulkan::Buffer>(ci.debugName ? ci.debugName : "Vulkan::Buffer", ci));
}

Base::Sampler* Vulkan::Core::CreateSampler(const Base::Sampler::CreateInfo& createInfo) {
	return static_cast<Base::Sampler*>(AllocatorCore::AllocateNamed<Vulkan::Sampler>(!createInfo.debugName.empty() ? createInfo.debugName.c_str() : "Vulkan::Sampler", createInfo));
}

Base::Image* Vulkan::Core::CreateImage(const Base::Image::CreateInfo& createInfo) {
	return static_cast<Base::Image*>(AllocatorCore::AllocateNamed<Vulkan::Image>(createInfo.debugName ? createInfo.debugName : "Vulkan::Image", createInfo));
}

Base::ImageView* Vulkan::Core::CreateImageView(Base::Image* image) {
	std::string debugName = std::string(image->GetDisplayName()) + " View";
	return static_cast<Base::ImageView*>(AllocatorCore::AllocateNamed<Vulkan::ImageView>(debugName.c_str(), Base::ImageView::CreateInfo{ .image = image }));
}

Base::ImageView* Vulkan::Core::CreateImageView(const Base::ImageView::CreateInfo& createInfo) {
	std::string debugName = std::string(createInfo.image->GetDisplayName()) + " View";
	return static_cast<Base::ImageView*>(AllocatorCore::AllocateNamed<Vulkan::ImageView>(debugName.c_str(), createInfo));
}

Base::DescriptorSet* Vulkan::Core::CreateDescriptorSet(const Base::DescriptorSet::CreateInfo& ci) {
	return static_cast<Base::DescriptorSet*>(AllocatorCore::AllocateNamed<Vulkan::DescriptorSet>(ci.debugName ? ci.debugName : "Vulkan::DescriptorSet", ci));
}

Base::DescriptorSetLayout* Vulkan::Core::CreateDescriptorSetLayout(const Base::DescriptorSetLayout::CreateInfo& ci) {
	return static_cast<Base::DescriptorSetLayout*>(AllocatorCore::AllocateNamed<Vulkan::DescriptorSetLayout>(!ci.debugName.empty() ? ci.debugName.c_str() : "Vulkan::DescriptorSetLayout", ci));
}

//==================================
// Cache Accessors
//==================================
Base::GraphicsPipelineRef Vulkan::Core::GetOrCreateGraphicsPipelineFromCache(
	Base::PipelineLayout* pipelineLayout,
	const GraphicsPipeline::PipelineData& pipelineData,
	const VertexInputLayout* vertexInputLayout
) {
	Grindstone::GraphicsAPI::GraphicsPipeline::CreateInfo createInfo{
		.pipelineLayout = pipelineLayout,
		.pipelineData = pipelineData,
	};

	if (vertexInputLayout != nullptr) {
		createInfo.vertexInputLayout = *vertexInputLayout;
	}

	return graphicsPipelineCache.GetOrCreate(createInfo);
}

Base::GraphicsPipeline* Vulkan::Core::GetOrCreateGraphicsPipelineFromCacheNoRef(
	GraphicsAPI::PipelineLayout* pipelineLayout,
	const GraphicsAPI::GraphicsPipeline::PipelineData& pipelineData,
	const GraphicsAPI::VertexInputLayout* vertexInputLayout
) {
	Grindstone::GraphicsAPI::GraphicsPipeline::CreateInfo createInfo{
		.pipelineLayout = pipelineLayout,
		.pipelineData = pipelineData,
	};

	if (vertexInputLayout != nullptr) {
		createInfo.vertexInputLayout = *vertexInputLayout;
	}

	size_t hash = std::hash<GraphicsAPI::GraphicsPipeline::CreateInfo>{}(createInfo);

	auto gpIt = graphicsPipelineMap.find(hash);
	if (gpIt != graphicsPipelineMap.end()) {
		return gpIt->second;
	}

	auto gpNew = CreateGraphicsPipeline(createInfo);
	graphicsPipelineMap[hash] = gpNew;

	return gpNew;
}

Base::PipelineLayoutRef Vulkan::Core::GetOrCreatePipelineLayoutFromCache(const Grindstone::GraphicsAPI::PipelineLayout::CreateInfo& createInfo) {
	return pipelineLayoutCache.GetOrCreate(createInfo);
}

Base::DescriptorSetLayoutRef Vulkan::Core::GetOrCreateDescriptorSetLayoutFromCache(const Grindstone::GraphicsAPI::DescriptorSetLayout::CreateInfo& createInfo) {
	return descriptorSetLayoutCache.GetOrCreate(createInfo);
}

Base::SamplerRef Vulkan::Core::GetOrCreateSampler(const Grindstone::GraphicsAPI::Sampler::CreateInfo& createInfo) {
	return samplerCache.GetOrCreate(createInfo);
}

//==================================
// Deleters
//==================================
void Vulkan::Core::DeleteFramebuffer(Base::Framebuffer *ptr) {
	AllocatorCore::Free(static_cast<Vulkan::Framebuffer*>(ptr));
}

void Vulkan::Core::DeleteVertexArrayObject(Base::VertexArrayObject* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::VertexArrayObject*>(ptr));
}

void Vulkan::Core::DeleteBuffer(Base::Buffer *ptr) {
	AllocatorCore::Free(static_cast<Vulkan::Buffer*>(ptr));
}

void Vulkan::Core::DeleteComputePipeline(Base::ComputePipeline* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::ComputePipeline*>(ptr));
}

void Vulkan::Core::DeleteGraphicsPipeline(Base::GraphicsPipeline *ptr) {
	AllocatorCore::Free(static_cast<Vulkan::GraphicsPipeline*>(ptr));
}

void Vulkan::Core::DeletePipelineLayout(Base::PipelineLayout* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::PipelineLayout*>(ptr));
}

void Vulkan::Core::DeleteRenderPass(Base::RenderPass *ptr) {
	AllocatorCore::Free(static_cast<Vulkan::RenderPass*>(ptr));
}

void Vulkan::Core::DeleteSampler(Base::Sampler* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::Sampler*>(ptr));
}

void Vulkan::Core::DeleteImage(Base::Image* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::Image*>(ptr));
}

void Vulkan::Core::DeleteImageView(Base::ImageView* ptr) {
	AllocatorCore::Free(static_cast<Vulkan::ImageView*>(ptr));
}

void Vulkan::Core::DeleteDescriptorSet(Base::DescriptorSet* ptr) {
	Vulkan::DescriptorSet* vkDescriptorSetWrapper = static_cast<Vulkan::DescriptorSet*>(ptr);
	VkDescriptorSet vkDescriptorSet = vkDescriptorSetWrapper->GetDescriptorSet();
	if (vkDescriptorSet != nullptr) {
		vkFreeDescriptorSets(device, descriptorPool, 1u, &vkDescriptorSet);
	}
	AllocatorCore::Free(vkDescriptorSetWrapper);
}

void Vulkan::Core::DeleteDescriptorSetLayout(Base::DescriptorSetLayout * ptr) {
	AllocatorCore::Free(static_cast<Vulkan::DescriptorSetLayout*>(ptr));
}

void Vulkan::Core::DeleteCommandBuffer(Base::CommandBuffer *ptr) {
	AllocatorCore::Free(static_cast<Vulkan::CommandBuffer*>(ptr));
}

//==================================
// Booleans
//==================================
inline bool Vulkan::Core::ShouldUseImmediateMode() const {
	return false;
}
inline bool Vulkan::Core::SupportsCommandBuffers() const {
	return false;
}
inline bool Vulkan::Core::SupportsTesselation() const {
	return false;
}
inline bool Vulkan::Core::SupportsGeometryShader() const {
	return false;
}
inline bool Vulkan::Core::SupportsComputeShader() const {
	return false;
}
inline bool Vulkan::Core::SupportsMultiDrawIndirect() const {
	return false;
}

//==================================
// Unused
//==================================
void Vulkan::Core::Clear(
	[[maybe_unused]] ClearMode mask,
	[[maybe_unused]] float clear_color[4],
	[[maybe_unused]] float clear_depth,
	[[maybe_unused]] uint32_t clear_stencil
) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::Clear is not used.");
	assert(false);
}
void Vulkan::Core::BindGraphicsPipeline(Base::GraphicsPipeline*) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::BindGraphicsPipeline is not used.");
	assert(false);
}
void Vulkan::Core::BindVertexArrayObject(Base::VertexArrayObject *) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::BindVertexArrayObject is not used.");
	assert(false);
}
void Vulkan::Core::DrawImmediateIndexed(
	[[maybe_unused]] GeometryType geometryType,
	[[maybe_unused]] bool largeBuffer,
	[[maybe_unused]] int32_t baseVertex,
	[[maybe_unused]] uint32_t indexOffsetPtr,
	[[maybe_unused]] uint32_t indexCount
) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::DrawImmediateIndexed is not used.");
	assert(false);
}
void Vulkan::Core::DrawImmediateVertices(
	[[maybe_unused]] GeometryType geometryType,
	[[maybe_unused]] uint32_t base,
	[[maybe_unused]] uint32_t count
) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::DrawImmediateVertices is not used.");
	assert(false);
}
void Vulkan::Core::SetImmediateBlending(
	[[maybe_unused]] BlendOperation colorOp, [[maybe_unused]] BlendFactor colorSrc, [[maybe_unused]] BlendFactor colorDst,
	[[maybe_unused]] BlendOperation alphaOp, [[maybe_unused]] BlendFactor alphaSrc, [[maybe_unused]] BlendFactor alphaDst
) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::SetImmediateBlending is not used.");
	assert(false);
}
void Vulkan::Core::EnableDepthWrite([[maybe_unused]] bool state) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::EnableDepthWrite is not used.");
	assert(false);
}
void Vulkan::Core::SetColorMask([[maybe_unused]] ColorMask mask) {
	GPRINT_FATAL(LogSource::GraphicsAPI, "Vulkan::Core::SetColorMask is not used.");
	assert(false);
}

void Vulkan::Core::CopyDepthBufferFromReadToWrite(
	[[maybe_unused]] uint32_t srcWidth, [[maybe_unused]] uint32_t srcHeight,
	[[maybe_unused]] uint32_t dstWidth, [[maybe_unused]] uint32_t dstHeight) {}

void Vulkan::Core::BindDefaultFramebuffer() {
}

void Vulkan::Core::BindDefaultFramebufferWrite() {
}

void Vulkan::Core::BindDefaultFramebufferRead() {
}

void Vulkan::Core::ResizeViewport([[maybe_unused]] uint32_t w, [[maybe_unused]] uint32_t h) {}
