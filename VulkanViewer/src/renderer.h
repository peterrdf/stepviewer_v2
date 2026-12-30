#pragma once

#include "scene.h"

#include <vulkan/vulkan.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

struct Camera
{
	glm::vec3 target = glm::vec3(0.f);
	float distance = 4.f;
	float yaw = -0.8f;
	float pitch = 0.5f;
	float sceneRadius = 2.f;

	glm::mat4 view() const;
	glm::mat4 projection(float fAspect) const;
	void fit(const Box& box);
	void orbit(float fDeltaX, float fDeltaY);
	void pan(float fDeltaX, float fDeltaY, float fViewportHeight);
	void zoom(float fSteps);
};

// Renders the scene into an off-screen image shown by ImGui; object IDs are kept for picking
class Renderer
{
public:

	void init(GLFWwindow* pWindow, bool bValidation);
	void shutdown();

	void upload(const Scene& scene);

	// Returns the texture with the rendered scene
	ImTextureID resizeViewport(uint32_t iWidth, uint32_t iHeight);
	void setView(const Camera& camera, const std::vector<_instance*>& vecSelected, bool bEdges);
	uint32_t pick(uint32_t iX, uint32_t iY);

	void newFrame();
	void present(const Scene& scene, ImDrawData* pDrawData);

private:

	struct Buffer
	{
		VkBuffer buffer = VK_NULL_HANDLE;
		VkDeviceMemory memory = VK_NULL_HANDLE;
	};

	struct Image
	{
		VkImage image = VK_NULL_HANDLE;
		VkDeviceMemory memory = VK_NULL_HANDLE;
		VkImageView view = VK_NULL_HANDLE;
	};

	void createInstance(bool bValidation);
	void createDevice();
	void createRenderPass();
	void createPipelines();
	VkPipeline createPipeline(VkPrimitiveTopology topology, bool bTransparent);
	uint32_t findMemoryType(uint32_t iTypeBits, VkMemoryPropertyFlags properties) const;
	Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties);
	Buffer createDeviceBuffer(const void* pData, VkDeviceSize size, VkBufferUsageFlags usage);
	Image createImage(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);
	void destroy(Buffer& buffer);
	void destroy(Image& image);
	void destroyViewport();
	VkCommandBuffer beginCommands();
	void endCommands(VkCommandBuffer commandBuffer);
	void drawScene(VkCommandBuffer commandBuffer, const Scene& scene);

	GLFWwindow* m_pWindow = nullptr;
	VkInstance m_instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT m_messenger = VK_NULL_HANDLE;
	VkSurfaceKHR m_surface = VK_NULL_HANDLE;
	VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
	VkDevice m_device = VK_NULL_HANDLE;
	uint32_t m_iQueueFamily = 0;
	VkQueue m_queue = VK_NULL_HANDLE;
	VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
	VkCommandPool m_commandPool = VK_NULL_HANDLE;
	ImGui_ImplVulkanH_Window m_window;
	bool m_bRebuildSwapChain = false;

	VkRenderPass m_renderPass = VK_NULL_HANDLE;
	VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
	VkPipeline m_trianglesPipeline = VK_NULL_HANDLE;
	VkPipeline m_transparentPipeline = VK_NULL_HANDLE;
	VkPipeline m_linesPipeline = VK_NULL_HANDLE;
	VkPipeline m_pointsPipeline = VK_NULL_HANDLE;
	VkSampler m_sampler = VK_NULL_HANDLE;

	VkExtent2D m_viewport = { 0, 0 };
	Image m_color;
	Image m_pickIDs;
	Image m_depth;
	VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
	VkDescriptorSet m_texture = VK_NULL_HANDLE;
	bool m_bRendered = false;

	Buffer m_vertexBuffer;
	Buffer m_indexBuffer;
	Buffer m_pickBuffer;

	Camera m_camera;
	std::vector<_instance*> m_vecSelected;
	bool m_bEdges = true;
};
