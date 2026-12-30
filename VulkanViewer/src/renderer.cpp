#include "renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
	const uint32_t VERTEX_SHADER[] =
#include "shaders/scene_vert.h"
		;
	const uint32_t FRAGMENT_SHADER[] =
#include "shaders/scene_frag.h"
		;

	const uint32_t MIN_IMAGE_COUNT = 2;
	const VkFormat COLOR_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
	const VkFormat PICK_FORMAT = VK_FORMAT_R32_UINT;
	const VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;
	const float FIELD_OF_VIEW = glm::radians(35.f);

	struct PushConstants
	{
		glm::mat4 mvp;
		glm::vec4 normalMatrix[3];
		uint32_t diffuse;
		uint32_t ambient;
		uint32_t pickID;
		uint32_t flags;
	};
	static_assert(sizeof(PushConstants) == 128, "Guaranteed push constants size");

	void check(VkResult result)
	{
		if (result < 0) {
			throw std::runtime_error("Vulkan error " + std::to_string(result));
		}
	}

	VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT,
		VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* pData, void*)
	{
		std::cerr << "[validation] " << pData->pMessage << std::endl;

		return VK_FALSE;
	}
}

// ************************************************************************************************
glm::mat4 Camera::view() const
{
	// Z-up, as IFC and STEP models
	const glm::vec3 direction(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));

	return glm::lookAt(target + direction * distance, target, glm::vec3(0.f, 0.f, 1.f));
}

glm::mat4 Camera::projection(float fAspect) const
{
	const float fNear = std::max(distance - sceneRadius * 2.f, distance * 0.01f);
	const float fFar = distance + sceneRadius * 4.f;

	glm::mat4 matrix = glm::perspectiveRH_ZO(FIELD_OF_VIEW, fAspect, fNear, fFar);
	matrix[1][1] *= -1.f; // Vulkan clip space has Y down

	return matrix;
}

void Camera::fit(const Box& box)
{
	if (!box.valid()) {
		return;
	}

	target = (box.min + box.max) * 0.5f;
	const float fRadius = std::max(glm::length(box.max - box.min) * 0.5f, 1e-3f);
	sceneRadius = std::max(sceneRadius, fRadius);
	distance = fRadius / std::sin(FIELD_OF_VIEW * 0.5f);
}

void Camera::orbit(float fDeltaX, float fDeltaY)
{
	yaw -= fDeltaX * 0.008f;
	pitch = std::clamp(pitch + fDeltaY * 0.008f, -1.55f, 1.55f);
}

void Camera::pan(float fDeltaX, float fDeltaY, float fViewportHeight)
{
	const glm::mat4 matrix = view();
	const glm::vec3 right(matrix[0][0], matrix[1][0], matrix[2][0]);
	const glm::vec3 up(matrix[0][1], matrix[1][1], matrix[2][1]);
	const float fScale = 2.f * distance * std::tan(FIELD_OF_VIEW * 0.5f) / fViewportHeight;

	target += (-right * fDeltaX + up * fDeltaY) * fScale;
}

void Camera::zoom(float fSteps)
{
	distance = std::clamp(distance * std::pow(0.85f, fSteps), 1e-3f, 1e3f);
}

// ************************************************************************************************
void Renderer::init(GLFWwindow* pWindow, bool bValidation)
{
	m_pWindow = pWindow;

	createInstance(bValidation);
	check(glfwCreateWindowSurface(m_instance, pWindow, nullptr, &m_surface));
	createDevice();

	VkDescriptorPoolSize poolSize = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16 };
	VkDescriptorPoolCreateInfo poolInfo = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
	poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
	poolInfo.maxSets = 16;
	poolInfo.poolSizeCount = 1;
	poolInfo.pPoolSizes = &poolSize;
	check(vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptorPool));

	VkCommandPoolCreateInfo commandPoolInfo = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
	commandPoolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
	commandPoolInfo.queueFamilyIndex = m_iQueueFamily;
	check(vkCreateCommandPool(m_device, &commandPoolInfo, nullptr, &m_commandPool));

	const VkFormat surfaceFormats[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM };
	const VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
	m_window.Surface = m_surface;
	m_window.SurfaceFormat = ImGui_ImplVulkanH_SelectSurfaceFormat(m_physicalDevice, m_surface, surfaceFormats, 2,
		VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
	m_window.PresentMode = ImGui_ImplVulkanH_SelectPresentMode(m_physicalDevice, m_surface, &presentMode, 1);

	int iWidth = 0, iHeight = 0;
	glfwGetFramebufferSize(pWindow, &iWidth, &iHeight);
	ImGui_ImplVulkanH_CreateOrResizeWindow(m_instance, m_physicalDevice, m_device, &m_window, m_iQueueFamily,
		nullptr, iWidth, iHeight, MIN_IMAGE_COUNT);

	createRenderPass();
	createPipelines();

	VkSamplerCreateInfo samplerInfo = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
	samplerInfo.magFilter = VK_FILTER_LINEAR;
	samplerInfo.minFilter = VK_FILTER_LINEAR;
	samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	check(vkCreateSampler(m_device, &samplerInfo, nullptr, &m_sampler));

	m_pickBuffer = createBuffer(sizeof(uint32_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

	ImGui_ImplVulkan_InitInfo initInfo = {};
	initInfo.Instance = m_instance;
	initInfo.PhysicalDevice = m_physicalDevice;
	initInfo.Device = m_device;
	initInfo.QueueFamily = m_iQueueFamily;
	initInfo.Queue = m_queue;
	initInfo.DescriptorPool = m_descriptorPool;
	initInfo.RenderPass = m_window.RenderPass;
	initInfo.MinImageCount = MIN_IMAGE_COUNT;
	initInfo.ImageCount = m_window.ImageCount;
	initInfo.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
	initInfo.CheckVkResultFn = check;
	ImGui_ImplVulkan_Init(&initInfo);
}

void Renderer::shutdown()
{
	vkDeviceWaitIdle(m_device);

	ImGui_ImplVulkan_Shutdown();

	destroyViewport();
	destroy(m_vertexBuffer);
	destroy(m_indexBuffer);
	destroy(m_pickBuffer);
	vkDestroySampler(m_device, m_sampler, nullptr);
	vkDestroyPipeline(m_device, m_trianglesPipeline, nullptr);
	vkDestroyPipeline(m_device, m_transparentPipeline, nullptr);
	vkDestroyPipeline(m_device, m_linesPipeline, nullptr);
	vkDestroyPipeline(m_device, m_pointsPipeline, nullptr);
	vkDestroyPipelineLayout(m_device, m_pipelineLayout, nullptr);
	vkDestroyRenderPass(m_device, m_renderPass, nullptr);
	ImGui_ImplVulkanH_DestroyWindow(m_instance, m_device, &m_window, nullptr);
	vkDestroyCommandPool(m_device, m_commandPool, nullptr);
	vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
	vkDestroyDevice(m_device, nullptr);

	if (m_messenger != VK_NULL_HANDLE) {
		auto destroyMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)
			vkGetInstanceProcAddr(m_instance, "vkDestroyDebugUtilsMessengerEXT");
		destroyMessenger(m_instance, m_messenger, nullptr);
	}

	vkDestroyInstance(m_instance, nullptr);
}

void Renderer::createInstance(bool bValidation)
{
	uint32_t iCount = 0;
	const char** ppExtensions = glfwGetRequiredInstanceExtensions(&iCount);
	if (ppExtensions == nullptr) {
		throw std::runtime_error("Vulkan is not available");
	}

	std::vector<const char*> vecExtensions(ppExtensions, ppExtensions + iCount);
	std::vector<const char*> vecLayers;

	VkDebugUtilsMessengerCreateInfoEXT messengerInfo = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
	messengerInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
	messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
	messengerInfo.pfnUserCallback = debugCallback;

	if (bValidation) {
		vecLayers.push_back("VK_LAYER_KHRONOS_validation");
		vecExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	}

	VkApplicationInfo applicationInfo = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
	applicationInfo.pApplicationName = "VulkanViewer";
	applicationInfo.apiVersion = VK_API_VERSION_1_1;

	VkInstanceCreateInfo instanceInfo = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	instanceInfo.pNext = bValidation ? &messengerInfo : nullptr;
	instanceInfo.pApplicationInfo = &applicationInfo;
	instanceInfo.enabledLayerCount = (uint32_t)vecLayers.size();
	instanceInfo.ppEnabledLayerNames = vecLayers.data();
	instanceInfo.enabledExtensionCount = (uint32_t)vecExtensions.size();
	instanceInfo.ppEnabledExtensionNames = vecExtensions.data();
	check(vkCreateInstance(&instanceInfo, nullptr, &m_instance));

	if (bValidation) {
		auto createMessenger = (PFN_vkCreateDebugUtilsMessengerEXT)
			vkGetInstanceProcAddr(m_instance, "vkCreateDebugUtilsMessengerEXT");
		check(createMessenger(m_instance, &messengerInfo, nullptr, &m_messenger));
	}
}

void Renderer::createDevice()
{
	uint32_t iCount = 0;
	vkEnumeratePhysicalDevices(m_instance, &iCount, nullptr);
	std::vector<VkPhysicalDevice> vecDevices(iCount);
	vkEnumeratePhysicalDevices(m_instance, &iCount, vecDevices.data());

	// Prefer discrete GPUs
	std::stable_sort(vecDevices.begin(), vecDevices.end(), [](VkPhysicalDevice a, VkPhysicalDevice b) {
		VkPhysicalDeviceProperties propertiesA, propertiesB;
		vkGetPhysicalDeviceProperties(a, &propertiesA);
		vkGetPhysicalDeviceProperties(b, &propertiesB);

		return propertiesA.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU &&
			propertiesB.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
	});

	for (auto physicalDevice : vecDevices) {
		uint32_t iFamilies = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &iFamilies, nullptr);
		std::vector<VkQueueFamilyProperties> vecFamilies(iFamilies);
		vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &iFamilies, vecFamilies.data());

		for (uint32_t i = 0; i < iFamilies && m_physicalDevice == VK_NULL_HANDLE; i++) {
			VkBool32 bPresent = VK_FALSE;
			vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, i, m_surface, &bPresent);
			if (bPresent && (vecFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
				m_physicalDevice = physicalDevice;
				m_iQueueFamily = i;
			}
		}
	}

	if (m_physicalDevice == VK_NULL_HANDLE) {
		throw std::runtime_error("No suitable Vulkan device");
	}

	// The two color attachments have different blend states
	VkPhysicalDeviceFeatures supported;
	vkGetPhysicalDeviceFeatures(m_physicalDevice, &supported);
	if (!supported.independentBlend) {
		throw std::runtime_error("The Vulkan device does not support independentBlend");
	}

	VkPhysicalDeviceFeatures features = {};
	features.independentBlend = VK_TRUE;

	const float fPriority = 1.f;
	VkDeviceQueueCreateInfo queueInfo = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
	queueInfo.queueFamilyIndex = m_iQueueFamily;
	queueInfo.queueCount = 1;
	queueInfo.pQueuePriorities = &fPriority;

	const char* szExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
	VkDeviceCreateInfo deviceInfo = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
	deviceInfo.queueCreateInfoCount = 1;
	deviceInfo.pQueueCreateInfos = &queueInfo;
	deviceInfo.enabledExtensionCount = 1;
	deviceInfo.ppEnabledExtensionNames = &szExtension;
	deviceInfo.pEnabledFeatures = &features;
	check(vkCreateDevice(m_physicalDevice, &deviceInfo, nullptr, &m_device));

	vkGetDeviceQueue(m_device, m_iQueueFamily, 0, &m_queue);
}

void Renderer::createRenderPass()
{
	VkAttachmentDescription attachments[3] = {};
	const VkFormat formats[] = { COLOR_FORMAT, PICK_FORMAT, DEPTH_FORMAT };
	const VkImageLayout finalLayouts[] = { VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
	for (int i = 0; i < 3; i++) {
		attachments[i].format = formats[i];
		attachments[i].samples = VK_SAMPLE_COUNT_1_BIT;
		attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
		attachments[i].storeOp = i < 2 ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
		attachments[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		attachments[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		attachments[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		attachments[i].finalLayout = finalLayouts[i];
	}

	const VkAttachmentReference colorReferences[] = {
		{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, { 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL } };
	const VkAttachmentReference depthReference = { 2, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

	VkSubpassDescription subpass = {};
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 2;
	subpass.pColorAttachments = colorReferences;
	subpass.pDepthStencilAttachment = &depthReference;

	// The images are reused every frame and read afterwards by ImGui and by picking
	VkSubpassDependency dependencies[2] = {};
	dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
	dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT |
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	dependencies[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
	dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	dependencies[1].srcSubpass = 0;
	dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
	dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;

	VkRenderPassCreateInfo renderPassInfo = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
	renderPassInfo.attachmentCount = 3;
	renderPassInfo.pAttachments = attachments;
	renderPassInfo.subpassCount = 1;
	renderPassInfo.pSubpasses = &subpass;
	renderPassInfo.dependencyCount = 2;
	renderPassInfo.pDependencies = dependencies;
	check(vkCreateRenderPass(m_device, &renderPassInfo, nullptr, &m_renderPass));
}

void Renderer::createPipelines()
{
	VkPushConstantRange range = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants) };
	VkPipelineLayoutCreateInfo layoutInfo = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
	layoutInfo.pushConstantRangeCount = 1;
	layoutInfo.pPushConstantRanges = &range;
	check(vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_pipelineLayout));

	m_trianglesPipeline = createPipeline(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, false);
	m_transparentPipeline = createPipeline(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true);
	m_linesPipeline = createPipeline(VK_PRIMITIVE_TOPOLOGY_LINE_LIST, false);
	m_pointsPipeline = createPipeline(VK_PRIMITIVE_TOPOLOGY_POINT_LIST, false);
}

VkPipeline Renderer::createPipeline(VkPrimitiveTopology topology, bool bTransparent)
{
	auto createModule = [&](const uint32_t* pCode, size_t iSize) {
		VkShaderModuleCreateInfo moduleInfo = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
		moduleInfo.codeSize = iSize;
		moduleInfo.pCode = pCode;
		VkShaderModule module = VK_NULL_HANDLE;
		check(vkCreateShaderModule(m_device, &moduleInfo, nullptr, &module));

		return module;
	};

	VkPipelineShaderStageCreateInfo stages[2] = {};
	for (auto& stage : stages) {
		stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage.pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = createModule(VERTEX_SHADER, sizeof(VERTEX_SHADER));
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = createModule(FRAGMENT_SHADER, sizeof(FRAGMENT_SHADER));

	const VkVertexInputBindingDescription binding = { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
	const VkVertexInputAttributeDescription attributes[] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position) },
		{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal) } };
	VkPipelineVertexInputStateCreateInfo vertexInput = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
	vertexInput.vertexBindingDescriptionCount = 1;
	vertexInput.pVertexBindingDescriptions = &binding;
	vertexInput.vertexAttributeDescriptionCount = 2;
	vertexInput.pVertexAttributeDescriptions = attributes;

	VkPipelineInputAssemblyStateCreateInfo inputAssembly = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
	inputAssembly.topology = topology;

	VkPipelineViewportStateCreateInfo viewport = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
	viewport.viewportCount = 1;
	viewport.scissorCount = 1;

	VkPipelineRasterizationStateCreateInfo rasterization = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
	rasterization.polygonMode = VK_POLYGON_MODE_FILL;
	rasterization.cullMode = VK_CULL_MODE_NONE;
	rasterization.lineWidth = 1.f;
	// Pushes the faces back so that their edges are not hidden by them
	rasterization.depthBiasEnable = topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	rasterization.depthBiasConstantFactor = 1.f;
	rasterization.depthBiasSlopeFactor = 1.f;

	VkPipelineMultisampleStateCreateInfo multisample = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

	VkPipelineDepthStencilStateCreateInfo depthStencil = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
	depthStencil.depthTestEnable = VK_TRUE;
	depthStencil.depthWriteEnable = !bTransparent;
	depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

	VkPipelineColorBlendAttachmentState blendAttachments[2] = {};
	blendAttachments[0].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
		VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	blendAttachments[0].blendEnable = bTransparent;
	blendAttachments[0].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
	blendAttachments[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	// The background stays opaque when the scene is composed by ImGui
	blendAttachments[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	blendAttachments[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	blendAttachments[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT;

	VkPipelineColorBlendStateCreateInfo colorBlend = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
	colorBlend.attachmentCount = 2;
	colorBlend.pAttachments = blendAttachments;

	const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dynamicState = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
	dynamicState.dynamicStateCount = 2;
	dynamicState.pDynamicStates = dynamicStates;

	VkGraphicsPipelineCreateInfo pipelineInfo = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
	pipelineInfo.stageCount = 2;
	pipelineInfo.pStages = stages;
	pipelineInfo.pVertexInputState = &vertexInput;
	pipelineInfo.pInputAssemblyState = &inputAssembly;
	pipelineInfo.pViewportState = &viewport;
	pipelineInfo.pRasterizationState = &rasterization;
	pipelineInfo.pMultisampleState = &multisample;
	pipelineInfo.pDepthStencilState = &depthStencil;
	pipelineInfo.pColorBlendState = &colorBlend;
	pipelineInfo.pDynamicState = &dynamicState;
	pipelineInfo.layout = m_pipelineLayout;
	pipelineInfo.renderPass = m_renderPass;

	VkPipeline pipeline = VK_NULL_HANDLE;
	check(vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline));

	vkDestroyShaderModule(m_device, stages[0].module, nullptr);
	vkDestroyShaderModule(m_device, stages[1].module, nullptr);

	return pipeline;
}

uint32_t Renderer::findMemoryType(uint32_t iTypeBits, VkMemoryPropertyFlags properties) const
{
	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &memory);

	for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
		if ((iTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & properties) == properties) {
			return i;
		}
	}

	throw std::runtime_error("No suitable Vulkan memory type");
}

Renderer::Buffer Renderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties)
{
	Buffer buffer;

	VkBufferCreateInfo bufferInfo = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
	bufferInfo.size = size;
	bufferInfo.usage = usage;
	check(vkCreateBuffer(m_device, &bufferInfo, nullptr, &buffer.buffer));

	VkMemoryRequirements requirements;
	vkGetBufferMemoryRequirements(m_device, buffer.buffer, &requirements);

	VkMemoryAllocateInfo allocateInfo = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	allocateInfo.allocationSize = requirements.size;
	allocateInfo.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits, properties);
	check(vkAllocateMemory(m_device, &allocateInfo, nullptr, &buffer.memory));
	check(vkBindBufferMemory(m_device, buffer.buffer, buffer.memory, 0));

	return buffer;
}

Renderer::Buffer Renderer::createDeviceBuffer(const void* pData, VkDeviceSize size, VkBufferUsageFlags usage)
{
	Buffer staging = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

	void* pMapped = nullptr;
	check(vkMapMemory(m_device, staging.memory, 0, size, 0, &pMapped));
	std::memcpy(pMapped, pData, size);
	vkUnmapMemory(m_device, staging.memory);

	Buffer buffer = createBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

	VkCommandBuffer commandBuffer = beginCommands();
	const VkBufferCopy copy = { 0, 0, size };
	vkCmdCopyBuffer(commandBuffer, staging.buffer, buffer.buffer, 1, &copy);
	endCommands(commandBuffer);

	destroy(staging);

	return buffer;
}

Renderer::Image Renderer::createImage(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
	Image image;

	VkImageCreateInfo imageInfo = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
	imageInfo.imageType = VK_IMAGE_TYPE_2D;
	imageInfo.format = format;
	imageInfo.extent = { m_viewport.width, m_viewport.height, 1 };
	imageInfo.mipLevels = 1;
	imageInfo.arrayLayers = 1;
	imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	imageInfo.usage = usage;
	check(vkCreateImage(m_device, &imageInfo, nullptr, &image.image));

	VkMemoryRequirements requirements;
	vkGetImageMemoryRequirements(m_device, image.image, &requirements);

	VkMemoryAllocateInfo allocateInfo = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	allocateInfo.allocationSize = requirements.size;
	allocateInfo.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	check(vkAllocateMemory(m_device, &allocateInfo, nullptr, &image.memory));
	check(vkBindImageMemory(m_device, image.image, image.memory, 0));

	VkImageViewCreateInfo viewInfo = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
	viewInfo.image = image.image;
	viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	viewInfo.format = format;
	viewInfo.subresourceRange = { aspect, 0, 1, 0, 1 };
	check(vkCreateImageView(m_device, &viewInfo, nullptr, &image.view));

	return image;
}

void Renderer::destroy(Buffer& buffer)
{
	vkDestroyBuffer(m_device, buffer.buffer, nullptr);
	vkFreeMemory(m_device, buffer.memory, nullptr);
	buffer = Buffer();
}

void Renderer::destroy(Image& image)
{
	vkDestroyImageView(m_device, image.view, nullptr);
	vkDestroyImage(m_device, image.image, nullptr);
	vkFreeMemory(m_device, image.memory, nullptr);
	image = Image();
}

void Renderer::destroyViewport()
{
	if (m_texture != VK_NULL_HANDLE) {
		ImGui_ImplVulkan_RemoveTexture(m_texture);
		m_texture = VK_NULL_HANDLE;
	}

	vkDestroyFramebuffer(m_device, m_framebuffer, nullptr);
	m_framebuffer = VK_NULL_HANDLE;
	destroy(m_color);
	destroy(m_pickIDs);
	destroy(m_depth);
	m_bRendered = false;
}

VkCommandBuffer Renderer::beginCommands()
{
	VkCommandBufferAllocateInfo allocateInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
	allocateInfo.commandPool = m_commandPool;
	allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocateInfo.commandBufferCount = 1;
	VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
	check(vkAllocateCommandBuffers(m_device, &allocateInfo, &commandBuffer));

	VkCommandBufferBeginInfo beginInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	check(vkBeginCommandBuffer(commandBuffer, &beginInfo));

	return commandBuffer;
}

void Renderer::endCommands(VkCommandBuffer commandBuffer)
{
	check(vkEndCommandBuffer(commandBuffer));

	VkSubmitInfo submitInfo = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
	submitInfo.commandBufferCount = 1;
	submitInfo.pCommandBuffers = &commandBuffer;
	check(vkQueueSubmit(m_queue, 1, &submitInfo, VK_NULL_HANDLE));
	check(vkQueueWaitIdle(m_queue));

	vkFreeCommandBuffers(m_device, m_commandPool, 1, &commandBuffer);
}

void Renderer::upload(const Scene& scene)
{
	vkDeviceWaitIdle(m_device);

	destroy(m_vertexBuffer);
	destroy(m_indexBuffer);

	if (!scene.vertices.empty() && !scene.indices.empty()) {
		m_vertexBuffer = createDeviceBuffer(scene.vertices.data(), scene.vertices.size() * sizeof(Vertex),
			VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
		m_indexBuffer = createDeviceBuffer(scene.indices.data(), scene.indices.size() * sizeof(uint32_t),
			VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
	}
}

ImTextureID Renderer::resizeViewport(uint32_t iWidth, uint32_t iHeight)
{
	if (iWidth != m_viewport.width || iHeight != m_viewport.height) {
		vkDeviceWaitIdle(m_device);
		destroyViewport();

		m_viewport = { iWidth, iHeight };
		m_color = createImage(COLOR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
			VK_IMAGE_ASPECT_COLOR_BIT);
		m_pickIDs = createImage(PICK_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
			VK_IMAGE_ASPECT_COLOR_BIT);
		m_depth = createImage(DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

		const VkImageView views[] = { m_color.view, m_pickIDs.view, m_depth.view };
		VkFramebufferCreateInfo framebufferInfo = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
		framebufferInfo.renderPass = m_renderPass;
		framebufferInfo.attachmentCount = 3;
		framebufferInfo.pAttachments = views;
		framebufferInfo.width = iWidth;
		framebufferInfo.height = iHeight;
		framebufferInfo.layers = 1;
		check(vkCreateFramebuffer(m_device, &framebufferInfo, nullptr, &m_framebuffer));

		m_texture = ImGui_ImplVulkan_AddTexture(m_sampler, m_color.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	}

	return (ImTextureID)m_texture;
}

void Renderer::setView(const Camera& camera, const std::vector<_instance*>& vecSelected, bool bEdges)
{
	m_camera = camera;
	m_vecSelected = vecSelected;
	m_bEdges = bEdges;
}

uint32_t Renderer::pick(uint32_t iX, uint32_t iY)
{
	if (!m_bRendered || iX >= m_viewport.width || iY >= m_viewport.height) {
		return 0;
	}

	vkDeviceWaitIdle(m_device);

	VkCommandBuffer commandBuffer = beginCommands();
	VkBufferImageCopy copy = {};
	copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	copy.imageOffset = { (int32_t)iX, (int32_t)iY, 0 };
	copy.imageExtent = { 1, 1, 1 };
	vkCmdCopyImageToBuffer(commandBuffer, m_pickIDs.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_pickBuffer.buffer, 1, &copy);
	endCommands(commandBuffer);

	uint32_t iID = 0;
	void* pMapped = nullptr;
	check(vkMapMemory(m_device, m_pickBuffer.memory, 0, sizeof(iID), 0, &pMapped));
	std::memcpy(&iID, pMapped, sizeof(iID));
	vkUnmapMemory(m_device, m_pickBuffer.memory);

	return iID;
}

void Renderer::drawScene(VkCommandBuffer commandBuffer, const Scene& scene)
{
	VkClearValue clearValues[3] = {};
	clearValues[0].color = { { 0.93f, 0.94f, 0.96f, 1.f } };
	clearValues[2].depthStencil = { 1.f, 0 };

	VkRenderPassBeginInfo beginInfo = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
	beginInfo.renderPass = m_renderPass;
	beginInfo.framebuffer = m_framebuffer;
	beginInfo.renderArea.extent = m_viewport;
	beginInfo.clearValueCount = 3;
	beginInfo.pClearValues = clearValues;
	vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

	const VkViewport viewport = { 0.f, 0.f, (float)m_viewport.width, (float)m_viewport.height, 0.f, 1.f };
	const VkRect2D scissor = { { 0, 0 }, m_viewport };
	vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
	vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

	if (m_vertexBuffer.buffer != VK_NULL_HANDLE) {
		const VkDeviceSize offset = 0;
		vkCmdBindVertexBuffers(commandBuffer, 0, 1, &m_vertexBuffer.buffer, &offset);
		vkCmdBindIndexBuffer(commandBuffer, m_indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

		const glm::mat4 view = m_camera.view();
		const glm::mat4 viewProjection = m_camera.projection((float)m_viewport.width / (float)m_viewport.height) * view;

		// Transparent faces are drawn last
		for (bool bTransparentPass : { false, true }) {
			VkPipeline boundPipeline = VK_NULL_HANDLE;
			for (const auto& item : scene.items) {
				const bool bSelected = Scene::isSelected(item.instance, m_vecSelected);
				const bool bTransparent = item.primitive == Primitive::Triangles && item.diffuse.a < 1.f && !bSelected;
				if (bTransparent != bTransparentPass || !Scene::isVisible(item) ||
					(item.primitive == Primitive::Edges && !m_bEdges)) {
					continue;
				}

				VkPipeline pipeline = bTransparent ? m_transparentPipeline :
					item.primitive == Primitive::Triangles ? m_trianglesPipeline :
					item.primitive == Primitive::Points ? m_pointsPipeline : m_linesPipeline;
				if (pipeline != boundPipeline) {
					vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
					boundPipeline = pipeline;
				}

				const glm::mat3 normalMatrix = glm::mat3(view * item.transform);

				PushConstants constants = {};
				constants.mvp = viewProjection * item.transform;
				for (int i = 0; i < 3; i++) {
					constants.normalMatrix[i] = glm::vec4(normalMatrix[i], 0.f);
				}

				glm::vec4 diffuse = item.diffuse;
				glm::vec3 ambient = item.ambient;
				if (bSelected) {
					diffuse = glm::vec4(0.9f, 0.1f, 0.1f, 1.f);
					ambient = glm::vec3(diffuse);
				}
				constants.diffuse = glm::packUnorm4x8(diffuse);
				constants.ambient = glm::packUnorm4x8(glm::vec4(ambient, 1.f));
				constants.pickID = item.pickID;
				constants.flags = item.primitive == Primitive::Triangles ? 0 : 1;

				vkCmdPushConstants(commandBuffer, m_pipelineLayout,
					VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(constants), &constants);
				vkCmdDrawIndexed(commandBuffer, item.indexCount, 1, item.firstIndex, item.vertexOffset, 0);
			}
		}
	}

	vkCmdEndRenderPass(commandBuffer);

	m_bRendered = true;
}

void Renderer::newFrame()
{
	int iWidth = 0, iHeight = 0;
	glfwGetFramebufferSize(m_pWindow, &iWidth, &iHeight);
	if (iWidth > 0 && iHeight > 0 &&
		(m_bRebuildSwapChain || m_window.Width != iWidth || m_window.Height != iHeight)) {
		ImGui_ImplVulkan_SetMinImageCount(MIN_IMAGE_COUNT);
		ImGui_ImplVulkanH_CreateOrResizeWindow(m_instance, m_physicalDevice, m_device, &m_window, m_iQueueFamily,
			nullptr, iWidth, iHeight, MIN_IMAGE_COUNT);
		m_window.FrameIndex = 0;
		m_window.SemaphoreIndex = 0;
		m_bRebuildSwapChain = false;
	}

	ImGui_ImplVulkan_NewFrame();
}

// Frame submission as in Dear ImGui's example_glfw_vulkan
void Renderer::present(const Scene& scene, ImDrawData* pDrawData)
{
	if (pDrawData->DisplaySize.x <= 0.f || pDrawData->DisplaySize.y <= 0.f) {
		return;
	}

	VkSemaphore imageAcquired = m_window.FrameSemaphores[m_window.SemaphoreIndex].ImageAcquiredSemaphore;
	VkSemaphore renderComplete = m_window.FrameSemaphores[m_window.SemaphoreIndex].RenderCompleteSemaphore;
	VkResult result = vkAcquireNextImageKHR(m_device, m_window.Swapchain, UINT64_MAX, imageAcquired,
		VK_NULL_HANDLE, &m_window.FrameIndex);
	if (result == VK_ERROR_OUT_OF_DATE_KHR) {
		m_bRebuildSwapChain = true;
		return;
	}
	if (result == VK_SUBOPTIMAL_KHR) {
		m_bRebuildSwapChain = true;
	}
	else {
		check(result);
	}

	ImGui_ImplVulkanH_Frame& frame = m_window.Frames[m_window.FrameIndex];
	check(vkWaitForFences(m_device, 1, &frame.Fence, VK_TRUE, UINT64_MAX));
	check(vkResetFences(m_device, 1, &frame.Fence));
	check(vkResetCommandPool(m_device, frame.CommandPool, 0));

	VkCommandBufferBeginInfo beginInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	check(vkBeginCommandBuffer(frame.CommandBuffer, &beginInfo));

	if (m_framebuffer != VK_NULL_HANDLE) {
		drawScene(frame.CommandBuffer, scene);
	}

	VkRenderPassBeginInfo renderPassInfo = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
	renderPassInfo.renderPass = m_window.RenderPass;
	renderPassInfo.framebuffer = frame.Framebuffer;
	renderPassInfo.renderArea.extent = { (uint32_t)m_window.Width, (uint32_t)m_window.Height };
	renderPassInfo.clearValueCount = 1;
	renderPassInfo.pClearValues = &m_window.ClearValue;
	vkCmdBeginRenderPass(frame.CommandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
	ImGui_ImplVulkan_RenderDrawData(pDrawData, frame.CommandBuffer);
	vkCmdEndRenderPass(frame.CommandBuffer);
	check(vkEndCommandBuffer(frame.CommandBuffer));

	const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submitInfo = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
	submitInfo.waitSemaphoreCount = 1;
	submitInfo.pWaitSemaphores = &imageAcquired;
	submitInfo.pWaitDstStageMask = &waitStage;
	submitInfo.commandBufferCount = 1;
	submitInfo.pCommandBuffers = &frame.CommandBuffer;
	submitInfo.signalSemaphoreCount = 1;
	submitInfo.pSignalSemaphores = &renderComplete;
	check(vkQueueSubmit(m_queue, 1, &submitInfo, frame.Fence));

	VkPresentInfoKHR presentInfo = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = &renderComplete;
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = &m_window.Swapchain;
	presentInfo.pImageIndices = &m_window.FrameIndex;
	result = vkQueuePresentKHR(m_queue, &presentInfo);
	if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
		m_bRebuildSwapChain = true;
	}
	else {
		check(result);
	}

	m_window.SemaphoreIndex = (m_window.SemaphoreIndex + 1) % m_window.SemaphoreCount;
}
