#define VOLK_IMPLEMENTATION
#include "volk.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <vector>

// Conventions used in the code
#define VK_CHECK(x)                                              \
	do {                                                         \
		if ((x) != VK_SUCCESS) {                                 \
			SDL_Log("Vulkan error (line %d): %s", __LINE__, #x); \
			return 1;                                            \
		}                                                        \
	} while (0)

int main() {
	// Creating the window
	SDL_Init(SDL_INIT_VIDEO);
	SDL_Window *window = SDL_CreateWindow("Vulkan", 800, 600, SDL_WINDOW_VULKAN);

	// Creating an instance
	VK_CHECK(volkInitialize());

	uint32_t             extCount = 0;
	const char *const   *exts     = SDL_Vulkan_GetInstanceExtensions(&extCount);
	VkInstanceCreateInfo instanceInfo{
	    .sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
	    .enabledExtensionCount   = extCount,
	    .ppEnabledExtensionNames = exts};
	VkInstance instance;
	VK_CHECK(vkCreateInstance(&instanceInfo, nullptr, &instance));
	volkLoadInstance(instance);

	// Creating the window surface
	VkSurfaceKHR surface;
	if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface))
		return 1;

	// Selecting a GPU and a queue family
	uint32_t gpuCount = 0;
	vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
	std::vector<VkPhysicalDevice> gpus(gpuCount);
	vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());

	VkPhysicalDevice gpu         = VK_NULL_HANDLE;
	uint32_t         queueFamily = 0;
	for (auto g : gpus) {
		uint32_t n = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(g, &n, nullptr);
		std::vector<VkQueueFamilyProperties> props(n);
		vkGetPhysicalDeviceQueueFamilyProperties(g, &n, props.data());
		for (uint32_t i = 0; i < n && !gpu; i++) {
			VkBool32 present = VK_FALSE;
			vkGetPhysicalDeviceSurfaceSupportKHR(g, i, surface, &present);
			if ((props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
				gpu         = g;
				queueFamily = i;
			}
		}
		if (gpu)
			break;
	}
	if (!gpu)
		return 1;

	// Creating the logical device
	float                   priority = 1.0f;
	VkDeviceQueueCreateInfo queueInfo{
	    .sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
	    .queueFamilyIndex = queueFamily,
	    .queueCount       = 1,
	    .pQueuePriorities = &priority};
	const char        *deviceExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
	VkDeviceCreateInfo deviceInfo{
	    .sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
	    .queueCreateInfoCount    = 1,
	    .pQueueCreateInfos       = &queueInfo,
	    .enabledExtensionCount   = 1,
	    .ppEnabledExtensionNames = deviceExts};
	VkDevice device;
	VK_CHECK(vkCreateDevice(gpu, &deviceInfo, nullptr, &device));
	volkLoadDevice(device);

	VkQueue queue;
	vkGetDeviceQueue(device, queueFamily, 0, &queue);

	// Querying what the surface supports
	VkSurfaceCapabilitiesKHR caps;
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);

	uint32_t fmtCount = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &fmtCount, nullptr);
	std::vector<VkSurfaceFormatKHR> formats(fmtCount);
	vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &fmtCount, formats.data());
	// Surface format
	VkSurfaceFormatKHR format = formats[0];
	for (auto &f : formats) {
		if (f.format == VK_FORMAT_B8G8R8A8_SRGB && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
			format = f;
	}

	// Swap extent
	VkExtent2D extent = caps.currentExtent;
	if (extent.width == UINT32_MAX) {
		int w, h;
		SDL_GetWindowSizeInPixels(window, &w, &h);
		extent = {(uint32_t) w, (uint32_t) h};
	}

	// Creating the swap chain
	uint32_t                 imageCount = std::min(caps.minImageCount + 1, caps.maxImageCount ? caps.maxImageCount : UINT32_MAX);
	VkSwapchainCreateInfoKHR swapchainInfo{
	    .sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
	    .surface          = surface,
	    .minImageCount    = imageCount,
	    .imageFormat      = format.format,
	    .imageColorSpace  = format.colorSpace,
	    .imageExtent      = extent,
	    .imageArrayLayers = 1,
	    .imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
	    .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
	    .preTransform     = caps.currentTransform,
	    .compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
	    .presentMode      = VK_PRESENT_MODE_FIFO_KHR,
	    .clipped          = VK_TRUE};
	VkSwapchainKHR swapchain;
	VK_CHECK(vkCreateSwapchainKHR(device, &swapchainInfo, nullptr, &swapchain));

	// Retrieving the images
	vkGetSwapchainImagesKHR(device, swapchain, &imageCount, nullptr);
	std::vector<VkImage> images(imageCount);
	vkGetSwapchainImagesKHR(device, swapchain, &imageCount, images.data());

	// Creating the render pass
	VkAttachmentDescription attachment{
	    .format      = format.format,
	    .samples     = VK_SAMPLE_COUNT_1_BIT,
	    .loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
	    .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
	    .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR};
	VkAttachmentReference colorRef{
	    .attachment = 0,
	    .layout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkSubpassDescription subpass{
	    .pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS,
	    .colorAttachmentCount = 1,
	    .pColorAttachments    = &colorRef};
	VkSubpassDependency dependency{
	    .srcSubpass    = VK_SUBPASS_EXTERNAL,
	    .dstSubpass    = 0,
	    .srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
	    .dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
	    .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
	VkRenderPassCreateInfo renderPassInfo{
	    .sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
	    .attachmentCount = 1,
	    .pAttachments    = &attachment,
	    .subpassCount    = 1,
	    .pSubpasses      = &subpass,
	    .dependencyCount = 1,
	    .pDependencies   = &dependency};
	VkRenderPass renderPass;
	VK_CHECK(vkCreateRenderPass(device, &renderPassInfo, nullptr, &renderPass));

	// Image views and framebuffers
	std::vector<VkFramebuffer> framebuffers(imageCount);
	for (uint32_t i = 0; i < imageCount; i++) {
		VkImageViewCreateInfo viewInfo{
		    .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		    .image            = images[i],
		    .viewType         = VK_IMAGE_VIEW_TYPE_2D,
		    .format           = format.format,
		    .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
		VkImageView view;
		VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &view));

		VkFramebufferCreateInfo framebufferInfo{
		    .sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		    .renderPass      = renderPass,
		    .attachmentCount = 1,
		    .pAttachments    = &view,
		    .width           = extent.width,
		    .height          = extent.height,
		    .layers          = 1};
		VK_CHECK(vkCreateFramebuffer(device, &framebufferInfo, nullptr, &framebuffers[i]));
	}

	// Loading the shader
	std::ifstream file(SHADER_FILE_PATH, std::ios::ate | std::ios::binary);
	if (!file)
		return 1;
	std::vector<char> code((size_t) file.tellg());
	file.seekg(0);
	file.read(code.data(), code.size());

	// Creating the shader module
	VkShaderModuleCreateInfo shaderInfo{
	    .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
	    .codeSize = code.size(),
	    .pCode    = (const uint32_t *) code.data()};
	VkShaderModule shader;
	VK_CHECK(vkCreateShaderModule(device, &shaderInfo, nullptr, &shader));

	// Shader stages
	VkPipelineShaderStageCreateInfo stages[] = {
	    {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = shader, .pName = "vertMain"},
	    {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = shader, .pName = "fragMain"}};

	// Fixed-function state
	VkViewport viewport{0, 0, (float) extent.width, (float) extent.height, 0, 1};
	VkRect2D   scissor{{0, 0}, extent};

	VkPipelineVertexInputStateCreateInfo   vertexInput{.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	VkPipelineInputAssemblyStateCreateInfo inputAssembly{.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
	VkPipelineViewportStateCreateInfo      viewportState{.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &viewport, .scissorCount = 1, .pScissors = &scissor};
	VkPipelineRasterizationStateCreateInfo rasterizer{.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL, .lineWidth = 1.0f};
	VkPipelineMultisampleStateCreateInfo   multisampling{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};

	VkPipelineColorBlendAttachmentState blendAttachment{
	    .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
	VkPipelineColorBlendStateCreateInfo colorBlending{
	    .sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
	    .attachmentCount = 1,
	    .pAttachments    = &blendAttachment};

	// Pipeline layout
	VkPipelineLayoutCreateInfo layoutInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	VkPipelineLayout           pipelineLayout;
	VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout));

	// Putting it together
	VkGraphicsPipelineCreateInfo pipelineInfo{
	    .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
	    .stageCount          = 2,
	    .pStages             = stages,
	    .pVertexInputState   = &vertexInput,
	    .pInputAssemblyState = &inputAssembly,
	    .pViewportState      = &viewportState,
	    .pRasterizationState = &rasterizer,
	    .pMultisampleState   = &multisampling,
	    .pColorBlendState    = &colorBlending,
	    .layout              = pipelineLayout,
	    .renderPass          = renderPass};
	VkPipeline pipeline;
	VK_CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline));

	// Command buffer
	VkCommandPoolCreateInfo poolInfo{
	    .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
	    .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
	    .queueFamilyIndex = queueFamily};
	VkCommandPool commandPool;
	VK_CHECK(vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool));

	VkCommandBufferAllocateInfo allocInfo{
	    .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
	    .commandPool        = commandPool,
	    .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
	    .commandBufferCount = 1};
	VkCommandBuffer cmd;
	VK_CHECK(vkAllocateCommandBuffers(device, &allocInfo, &cmd));

	// Synchronization objects
	VkSemaphoreCreateInfo semaphoreInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	VkFenceCreateInfo     fenceInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
	VkSemaphore           imageAvailable, renderFinished;
	VkFence               inFlight;
	VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &imageAvailable));
	VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderFinished));
	VK_CHECK(vkCreateFence(device, &fenceInfo, nullptr, &inFlight));

	// Drawing frames
	for (bool running = true; running;) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {
			if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
				running = false;
		}

		// Waiting and acquiring an image
		vkWaitForFences(device, 1, &inFlight, VK_TRUE, UINT64_MAX);
		vkResetFences(device, 1, &inFlight);

		uint32_t imageIndex;
		vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, imageAvailable, VK_NULL_HANDLE, &imageIndex);

		// Recording the command buffer
		VkClearValue             clear = {{{0.0f, 0.0f, 0.0f, 1.0f}}};
		VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
		VkRenderPassBeginInfo    passBegin{
		    .sType           = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		    .renderPass      = renderPass,
		    .framebuffer     = framebuffers[imageIndex],
		    .renderArea      = {{0, 0}, extent},
		    .clearValueCount = 1,
		    .pClearValues    = &clear};
		vkResetCommandBuffer(cmd, 0);
		vkBeginCommandBuffer(cmd, &beginInfo);
		vkCmdBeginRenderPass(cmd, &passBegin, VK_SUBPASS_CONTENTS_INLINE);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
		vkCmdDraw(cmd, 3, 1, 0, 0);
		vkCmdEndRenderPass(cmd);
		vkEndCommandBuffer(cmd);

		// Submitting
		VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		VkSubmitInfo         submitInfo{
		    .sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		    .waitSemaphoreCount   = 1,
		    .pWaitSemaphores      = &imageAvailable,
		    .pWaitDstStageMask    = &waitStage,
		    .commandBufferCount   = 1,
		    .pCommandBuffers      = &cmd,
		    .signalSemaphoreCount = 1,
		    .pSignalSemaphores    = &renderFinished};
		vkQueueSubmit(queue, 1, &submitInfo, inFlight);

		// Presenting
		VkPresentInfoKHR presentInfo{
		    .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		    .waitSemaphoreCount = 1,
		    .pWaitSemaphores    = &renderFinished,
		    .swapchainCount     = 1,
		    .pSwapchains        = &swapchain,
		    .pImageIndices      = &imageIndex};
		vkQueuePresentKHR(queue, &presentInfo);
	}

	// Finishing up
	vkDeviceWaitIdle(device);
	return 0;
}
