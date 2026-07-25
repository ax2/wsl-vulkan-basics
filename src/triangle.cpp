#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kWidth = 960;
constexpr uint32_t kHeight = 600;
constexpr std::array<const char*, 1> kDeviceExtensions{
	VK_KHR_SWAPCHAIN_EXTENSION_NAME,
};

void check(VkResult result, const char* operation) {
	if (result != VK_SUCCESS) {
		throw std::runtime_error(
			std::string(operation) + " failed: " + std::to_string(result)
		);
	}
}

std::vector<char> read_file(const std::string& path) {
	std::ifstream stream(path, std::ios::ate | std::ios::binary);
	if (!stream) {
		throw std::runtime_error("cannot open shader: " + path);
	}
	const auto size = static_cast<size_t>(stream.tellg());
	std::vector<char> buffer(size);
	stream.seekg(0);
	stream.read(buffer.data(), static_cast<std::streamsize>(size));
	return buffer;
}

struct QueueFamilies {
	std::optional<uint32_t> graphics;
	std::optional<uint32_t> present;

	[[nodiscard]] bool complete() const {
		return graphics.has_value() && present.has_value();
	}
};

struct SwapchainSupport {
	VkSurfaceCapabilitiesKHR capabilities{};
	std::vector<VkSurfaceFormatKHR> formats;
	std::vector<VkPresentModeKHR> present_modes;
};

class TriangleApp {
public:
	void run() {
		init_window();
		init_vulkan();
		main_loop();
		cleanup();
	}

private:
	GLFWwindow* window_ = nullptr;
	VkInstance instance_ = VK_NULL_HANDLE;
	VkSurfaceKHR surface_ = VK_NULL_HANDLE;
	VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
	VkDevice device_ = VK_NULL_HANDLE;
	VkQueue graphics_queue_ = VK_NULL_HANDLE;
	VkQueue present_queue_ = VK_NULL_HANDLE;
	VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
	VkFormat swapchain_format_ = VK_FORMAT_UNDEFINED;
	VkExtent2D swapchain_extent_{};
	std::vector<VkImage> swapchain_images_;
	std::vector<VkImageView> image_views_;
	VkRenderPass render_pass_ = VK_NULL_HANDLE;
	VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
	VkPipeline pipeline_ = VK_NULL_HANDLE;
	std::vector<VkFramebuffer> framebuffers_;
	VkCommandPool command_pool_ = VK_NULL_HANDLE;
	std::vector<VkCommandBuffer> command_buffers_;
	VkSemaphore image_available_ = VK_NULL_HANDLE;
	std::vector<VkSemaphore> render_finished_;
	VkFence in_flight_ = VK_NULL_HANDLE;

	void init_window() {
	#if GLFW_VERSION_MAJOR > 3 || \
		(GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
		glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
	#endif
		if (glfwInit() != GLFW_TRUE) {
			const char* description = nullptr;
			const int code = glfwGetError(&description);
			throw std::runtime_error(
				"glfwInit failed (" + std::to_string(code) + "): " +
				(description == nullptr ? "unknown error" : description)
			);
		}
		if (glfwVulkanSupported() != GLFW_TRUE) {
			throw std::runtime_error("GLFW reports Vulkan is unavailable");
		}
		glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
		glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
		window_ = glfwCreateWindow(
			static_cast<int>(kWidth),
			static_cast<int>(kHeight),
			"ZiCode WSL Vulkan Triangle",
			nullptr,
			nullptr
		);
		if (window_ == nullptr) {
			throw std::runtime_error("glfwCreateWindow failed");
		}
	}

	void init_vulkan() {
		create_instance();
		check(
			glfwCreateWindowSurface(instance_, window_, nullptr, &surface_),
			"glfwCreateWindowSurface"
		);
		pick_physical_device();
		create_logical_device();
		create_swapchain();
		create_image_views();
		create_render_pass();
		create_pipeline();
		create_framebuffers();
		create_command_pool();
		create_command_buffers();
		create_sync_objects();
	}

	void create_instance() {
		VkApplicationInfo app_info{};
		app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
		app_info.pApplicationName = "ZiCode WSL Vulkan Triangle";
		app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
		app_info.pEngineName = "none";
		app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
		app_info.apiVersion = VK_API_VERSION_1_1;

		uint32_t extension_count = 0;
		const char** extensions =
			glfwGetRequiredInstanceExtensions(&extension_count);
		if (extensions == nullptr) {
			throw std::runtime_error(
				"GLFW did not return Vulkan instance extensions"
			);
		}

		VkInstanceCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
		create_info.pApplicationInfo = &app_info;
		create_info.enabledExtensionCount = extension_count;
		create_info.ppEnabledExtensionNames = extensions;
		check(vkCreateInstance(&create_info, nullptr, &instance_), "vkCreateInstance");
	}

	QueueFamilies find_queue_families(VkPhysicalDevice candidate) const {
		uint32_t count = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, nullptr);
		std::vector<VkQueueFamilyProperties> properties(count);
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, properties.data());

		QueueFamilies result;
		for (uint32_t index = 0; index < count; ++index) {
			if ((properties[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0U) {
				result.graphics = index;
			}
			VkBool32 supports_present = VK_FALSE;
			check(
				vkGetPhysicalDeviceSurfaceSupportKHR(
					candidate,
					index,
					surface_,
					&supports_present
				),
				"vkGetPhysicalDeviceSurfaceSupportKHR"
			);
			if (supports_present == VK_TRUE) {
				result.present = index;
			}
			if (result.complete()) {
				break;
			}
		}
		return result;
	}

	bool supports_required_extensions(VkPhysicalDevice candidate) const {
		uint32_t count = 0;
		check(
			vkEnumerateDeviceExtensionProperties(candidate, nullptr, &count, nullptr),
			"count device extensions"
		);
		std::vector<VkExtensionProperties> available(count);
		check(
			vkEnumerateDeviceExtensionProperties(
				candidate,
				nullptr,
				&count,
				available.data()
			),
			"enumerate device extensions"
		);
		std::set<std::string> required(
			kDeviceExtensions.begin(),
			kDeviceExtensions.end()
		);
		for (const auto& extension : available) {
			required.erase(extension.extensionName);
		}
		return required.empty();
	}

	SwapchainSupport query_swapchain_support(VkPhysicalDevice candidate) const {
		SwapchainSupport support;
		check(
			vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
				candidate,
				surface_,
				&support.capabilities
			),
			"vkGetPhysicalDeviceSurfaceCapabilitiesKHR"
		);

		uint32_t format_count = 0;
		check(
			vkGetPhysicalDeviceSurfaceFormatsKHR(
				candidate,
				surface_,
				&format_count,
				nullptr
			),
			"count surface formats"
		);
		support.formats.resize(format_count);
		if (format_count > 0) {
			check(
				vkGetPhysicalDeviceSurfaceFormatsKHR(
					candidate,
					surface_,
					&format_count,
					support.formats.data()
				),
				"enumerate surface formats"
			);
		}

		uint32_t mode_count = 0;
		check(
			vkGetPhysicalDeviceSurfacePresentModesKHR(
				candidate,
				surface_,
				&mode_count,
				nullptr
			),
			"count present modes"
		);
		support.present_modes.resize(mode_count);
		if (mode_count > 0) {
			check(
				vkGetPhysicalDeviceSurfacePresentModesKHR(
					candidate,
					surface_,
					&mode_count,
					support.present_modes.data()
				),
				"enumerate present modes"
			);
		}
		return support;
	}

	bool device_is_suitable(VkPhysicalDevice candidate) const {
		const QueueFamilies families = find_queue_families(candidate);
		if (!families.complete() || !supports_required_extensions(candidate)) {
			return false;
		}
		const SwapchainSupport support = query_swapchain_support(candidate);
		return !support.formats.empty() && !support.present_modes.empty();
	}

	void pick_physical_device() {
		uint32_t count = 0;
		check(
			vkEnumeratePhysicalDevices(instance_, &count, nullptr),
			"count physical devices"
		);
		std::vector<VkPhysicalDevice> devices(count);
		check(
			vkEnumeratePhysicalDevices(instance_, &count, devices.data()),
			"enumerate physical devices"
		);
		for (VkPhysicalDevice candidate : devices) {
			if (device_is_suitable(candidate)) {
				physical_device_ = candidate;
				break;
			}
		}
		if (physical_device_ == VK_NULL_HANDLE) {
			throw std::runtime_error("no suitable Vulkan device");
		}
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(physical_device_, &properties);
		std::cout << "Selected device: " << properties.deviceName << '\n';
	}

	void create_logical_device() {
		const QueueFamilies families = find_queue_families(physical_device_);
		const std::set<uint32_t> unique_families{
			families.graphics.value(),
			families.present.value(),
		};
		constexpr float priority = 1.0F;
		std::vector<VkDeviceQueueCreateInfo> queue_infos;
		for (uint32_t family : unique_families) {
			VkDeviceQueueCreateInfo queue_info{};
			queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
			queue_info.queueFamilyIndex = family;
			queue_info.queueCount = 1;
			queue_info.pQueuePriorities = &priority;
			queue_infos.push_back(queue_info);
		}

		VkPhysicalDeviceFeatures features{};
		VkDeviceCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
		create_info.queueCreateInfoCount =
			static_cast<uint32_t>(queue_infos.size());
		create_info.pQueueCreateInfos = queue_infos.data();
		create_info.pEnabledFeatures = &features;
		create_info.enabledExtensionCount =
			static_cast<uint32_t>(kDeviceExtensions.size());
		create_info.ppEnabledExtensionNames = kDeviceExtensions.data();

		check(
			vkCreateDevice(physical_device_, &create_info, nullptr, &device_),
			"vkCreateDevice"
		);
		vkGetDeviceQueue(device_, families.graphics.value(), 0, &graphics_queue_);
		vkGetDeviceQueue(device_, families.present.value(), 0, &present_queue_);
	}

	static VkSurfaceFormatKHR choose_surface_format(
		const std::vector<VkSurfaceFormatKHR>& formats
	) {
		for (const auto& format : formats) {
			if (
				format.format == VK_FORMAT_B8G8R8A8_SRGB &&
				format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
			) {
				return format;
			}
		}
		return formats.front();
	}

	VkExtent2D choose_extent(const VkSurfaceCapabilitiesKHR& capabilities) const {
		if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
			return capabilities.currentExtent;
		}
		int width = 0;
		int height = 0;
		glfwGetFramebufferSize(window_, &width, &height);
		return {
			std::clamp(
				static_cast<uint32_t>(width),
				capabilities.minImageExtent.width,
				capabilities.maxImageExtent.width
			),
			std::clamp(
				static_cast<uint32_t>(height),
				capabilities.minImageExtent.height,
				capabilities.maxImageExtent.height
			),
		};
	}

	void create_swapchain() {
		const SwapchainSupport support = query_swapchain_support(physical_device_);
		const VkSurfaceFormatKHR surface_format =
			choose_surface_format(support.formats);
		const VkExtent2D extent = choose_extent(support.capabilities);
		uint32_t image_count = support.capabilities.minImageCount + 1;
		if (
			support.capabilities.maxImageCount > 0 &&
			image_count > support.capabilities.maxImageCount
		) {
			image_count = support.capabilities.maxImageCount;
		}

		VkSwapchainCreateInfoKHR create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
		create_info.surface = surface_;
		create_info.minImageCount = image_count;
		create_info.imageFormat = surface_format.format;
		create_info.imageColorSpace = surface_format.colorSpace;
		create_info.imageExtent = extent;
		create_info.imageArrayLayers = 1;
		create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

		const QueueFamilies families = find_queue_families(physical_device_);
		const std::array<uint32_t, 2> indices{
			families.graphics.value(),
			families.present.value(),
		};
		if (indices[0] != indices[1]) {
			create_info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
			create_info.queueFamilyIndexCount =
				static_cast<uint32_t>(indices.size());
			create_info.pQueueFamilyIndices = indices.data();
		} else {
			create_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		}
		create_info.preTransform = support.capabilities.currentTransform;
		create_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		create_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
		create_info.clipped = VK_TRUE;

		check(
			vkCreateSwapchainKHR(device_, &create_info, nullptr, &swapchain_),
			"vkCreateSwapchainKHR"
		);
		check(
			vkGetSwapchainImagesKHR(device_, swapchain_, &image_count, nullptr),
			"count swapchain images"
		);
		swapchain_images_.resize(image_count);
		check(
			vkGetSwapchainImagesKHR(
				device_,
				swapchain_,
				&image_count,
				swapchain_images_.data()
			),
			"get swapchain images"
		);
		swapchain_format_ = surface_format.format;
		swapchain_extent_ = extent;
	}

	void create_image_views() {
		image_views_.reserve(swapchain_images_.size());
		for (VkImage image : swapchain_images_) {
			VkImageViewCreateInfo create_info{};
			create_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
			create_info.image = image;
			create_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
			create_info.format = swapchain_format_;
			create_info.components = {
				VK_COMPONENT_SWIZZLE_IDENTITY,
				VK_COMPONENT_SWIZZLE_IDENTITY,
				VK_COMPONENT_SWIZZLE_IDENTITY,
				VK_COMPONENT_SWIZZLE_IDENTITY,
			};
			create_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			create_info.subresourceRange.baseMipLevel = 0;
			create_info.subresourceRange.levelCount = 1;
			create_info.subresourceRange.baseArrayLayer = 0;
			create_info.subresourceRange.layerCount = 1;
			VkImageView view = VK_NULL_HANDLE;
			check(
				vkCreateImageView(device_, &create_info, nullptr, &view),
				"vkCreateImageView"
			);
			image_views_.push_back(view);
		}
	}

	void create_render_pass() {
		VkAttachmentDescription color_attachment{};
		color_attachment.format = swapchain_format_;
		color_attachment.samples = VK_SAMPLE_COUNT_1_BIT;
		color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
		color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		color_attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		color_attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		color_attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		color_attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

		VkAttachmentReference color_reference{};
		color_reference.attachment = 0;
		color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

		VkSubpassDescription subpass{};
		subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &color_reference;

		VkSubpassDependency dependency{};
		dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
		dependency.dstSubpass = 0;
		dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

		VkRenderPassCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
		create_info.attachmentCount = 1;
		create_info.pAttachments = &color_attachment;
		create_info.subpassCount = 1;
		create_info.pSubpasses = &subpass;
		create_info.dependencyCount = 1;
		create_info.pDependencies = &dependency;
		check(
			vkCreateRenderPass(device_, &create_info, nullptr, &render_pass_),
			"vkCreateRenderPass"
		);
	}

	VkShaderModule create_shader_module(const std::vector<char>& code) const {
		if (code.size() % sizeof(uint32_t) != 0) {
			throw std::runtime_error("SPIR-V byte count is not aligned");
		}
		VkShaderModuleCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		create_info.codeSize = code.size();
		create_info.pCode = reinterpret_cast<const uint32_t*>(code.data());
		VkShaderModule module = VK_NULL_HANDLE;
		check(
			vkCreateShaderModule(device_, &create_info, nullptr, &module),
			"vkCreateShaderModule"
		);
		return module;
	}

	void create_pipeline() {
		const auto vertex_code =
			read_file(std::string(VK_TRIANGLE_SHADER_DIR) + "/triangle.vert.spv");
		const auto fragment_code =
			read_file(std::string(VK_TRIANGLE_SHADER_DIR) + "/triangle.frag.spv");
		const VkShaderModule vertex_module = create_shader_module(vertex_code);
		const VkShaderModule fragment_module = create_shader_module(fragment_code);

		VkPipelineShaderStageCreateInfo vertex_stage{};
		vertex_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		vertex_stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
		vertex_stage.module = vertex_module;
		vertex_stage.pName = "main";

		VkPipelineShaderStageCreateInfo fragment_stage{};
		fragment_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		fragment_stage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		fragment_stage.module = fragment_module;
		fragment_stage.pName = "main";
		const std::array stages{vertex_stage, fragment_stage};

		VkPipelineVertexInputStateCreateInfo vertex_input{};
		vertex_input.sType =
			VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

		VkPipelineInputAssemblyStateCreateInfo input_assembly{};
		input_assembly.sType =
			VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
		input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

		VkViewport viewport{};
		viewport.width = static_cast<float>(swapchain_extent_.width);
		viewport.height = static_cast<float>(swapchain_extent_.height);
		viewport.minDepth = 0.0F;
		viewport.maxDepth = 1.0F;

		VkRect2D scissor{};
		scissor.extent = swapchain_extent_;

		VkPipelineViewportStateCreateInfo viewport_state{};
		viewport_state.sType =
			VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
		viewport_state.viewportCount = 1;
		viewport_state.pViewports = &viewport;
		viewport_state.scissorCount = 1;
		viewport_state.pScissors = &scissor;

		VkPipelineRasterizationStateCreateInfo rasterizer{};
		rasterizer.sType =
			VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
		rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
		rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
		rasterizer.frontFace = VK_FRONT_FACE_CLOCKWISE;
		rasterizer.lineWidth = 1.0F;

		VkPipelineMultisampleStateCreateInfo multisampling{};
		multisampling.sType =
			VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
		multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

		VkPipelineColorBlendAttachmentState blend_attachment{};
		blend_attachment.colorWriteMask =
			VK_COLOR_COMPONENT_R_BIT |
			VK_COLOR_COMPONENT_G_BIT |
			VK_COLOR_COMPONENT_B_BIT |
			VK_COLOR_COMPONENT_A_BIT;

		VkPipelineColorBlendStateCreateInfo color_blending{};
		color_blending.sType =
			VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
		color_blending.attachmentCount = 1;
		color_blending.pAttachments = &blend_attachment;

		VkPipelineLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		check(
			vkCreatePipelineLayout(
				device_,
				&layout_info,
				nullptr,
				&pipeline_layout_
			),
			"vkCreatePipelineLayout"
		);

		VkGraphicsPipelineCreateInfo pipeline_info{};
		pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
		pipeline_info.stageCount = static_cast<uint32_t>(stages.size());
		pipeline_info.pStages = stages.data();
		pipeline_info.pVertexInputState = &vertex_input;
		pipeline_info.pInputAssemblyState = &input_assembly;
		pipeline_info.pViewportState = &viewport_state;
		pipeline_info.pRasterizationState = &rasterizer;
		pipeline_info.pMultisampleState = &multisampling;
		pipeline_info.pColorBlendState = &color_blending;
		pipeline_info.layout = pipeline_layout_;
		pipeline_info.renderPass = render_pass_;
		pipeline_info.subpass = 0;
		check(
			vkCreateGraphicsPipelines(
				device_,
				VK_NULL_HANDLE,
				1,
				&pipeline_info,
				nullptr,
				&pipeline_
			),
			"vkCreateGraphicsPipelines"
		);

		vkDestroyShaderModule(device_, fragment_module, nullptr);
		vkDestroyShaderModule(device_, vertex_module, nullptr);
	}

	void create_framebuffers() {
		framebuffers_.reserve(image_views_.size());
		for (VkImageView view : image_views_) {
			VkFramebufferCreateInfo create_info{};
			create_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
			create_info.renderPass = render_pass_;
			create_info.attachmentCount = 1;
			create_info.pAttachments = &view;
			create_info.width = swapchain_extent_.width;
			create_info.height = swapchain_extent_.height;
			create_info.layers = 1;
			VkFramebuffer framebuffer = VK_NULL_HANDLE;
			check(
				vkCreateFramebuffer(device_, &create_info, nullptr, &framebuffer),
				"vkCreateFramebuffer"
			);
			framebuffers_.push_back(framebuffer);
		}
	}

	void create_command_pool() {
		const QueueFamilies families = find_queue_families(physical_device_);
		VkCommandPoolCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		create_info.queueFamilyIndex = families.graphics.value();
		check(
			vkCreateCommandPool(device_, &create_info, nullptr, &command_pool_),
			"vkCreateCommandPool"
		);
	}

	void create_command_buffers() {
		command_buffers_.resize(framebuffers_.size());
		VkCommandBufferAllocateInfo allocate_info{};
		allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocate_info.commandPool = command_pool_;
		allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocate_info.commandBufferCount =
			static_cast<uint32_t>(command_buffers_.size());
		check(
			vkAllocateCommandBuffers(
				device_,
				&allocate_info,
				command_buffers_.data()
			),
			"vkAllocateCommandBuffers"
		);

		for (size_t index = 0; index < command_buffers_.size(); ++index) {
			VkCommandBufferBeginInfo begin_info{};
			begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
			check(
				vkBeginCommandBuffer(command_buffers_[index], &begin_info),
				"vkBeginCommandBuffer"
			);

			VkClearValue clear_color{{0.025F, 0.04F, 0.075F, 1.0F}};
			VkRenderPassBeginInfo render_info{};
			render_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			render_info.renderPass = render_pass_;
			render_info.framebuffer = framebuffers_[index];
			render_info.renderArea.extent = swapchain_extent_;
			render_info.clearValueCount = 1;
			render_info.pClearValues = &clear_color;

			vkCmdBeginRenderPass(
				command_buffers_[index],
				&render_info,
				VK_SUBPASS_CONTENTS_INLINE
			);
			vkCmdBindPipeline(
				command_buffers_[index],
				VK_PIPELINE_BIND_POINT_GRAPHICS,
				pipeline_
			);
			vkCmdDraw(command_buffers_[index], 3, 1, 0, 0);
			vkCmdEndRenderPass(command_buffers_[index]);
			check(
				vkEndCommandBuffer(command_buffers_[index]),
				"vkEndCommandBuffer"
			);
		}
	}

	void create_sync_objects() {
		VkSemaphoreCreateInfo semaphore_info{};
		semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		VkFenceCreateInfo fence_info{};
		fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		check(
			vkCreateSemaphore(
				device_,
				&semaphore_info,
				nullptr,
				&image_available_
			),
			"create image-available semaphore"
		);
		render_finished_.resize(swapchain_images_.size());
		for (VkSemaphore& semaphore : render_finished_) {
			check(
				vkCreateSemaphore(device_, &semaphore_info, nullptr, &semaphore),
				"create render-finished semaphore"
			);
		}
		check(
			vkCreateFence(device_, &fence_info, nullptr, &in_flight_),
			"vkCreateFence"
		);
	}

	void draw_frame() {
		check(
			vkWaitForFences(
				device_,
				1,
				&in_flight_,
				VK_TRUE,
				std::numeric_limits<uint64_t>::max()
			),
			"vkWaitForFences"
		);

		uint32_t image_index = 0;
		const VkResult acquired = vkAcquireNextImageKHR(
			device_,
			swapchain_,
			std::numeric_limits<uint64_t>::max(),
			image_available_,
			VK_NULL_HANDLE,
			&image_index
		);
		if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
			check(acquired, "vkAcquireNextImageKHR");
		}
		check(vkResetFences(device_, 1, &in_flight_), "vkResetFences");

		constexpr VkPipelineStageFlags wait_stage =
			VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.waitSemaphoreCount = 1;
		submit_info.pWaitSemaphores = &image_available_;
		submit_info.pWaitDstStageMask = &wait_stage;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &command_buffers_[image_index];
		submit_info.signalSemaphoreCount = 1;
		submit_info.pSignalSemaphores = &render_finished_[image_index];
		check(
			vkQueueSubmit(graphics_queue_, 1, &submit_info, in_flight_),
			"vkQueueSubmit"
		);

		VkPresentInfoKHR present_info{};
		present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
		present_info.waitSemaphoreCount = 1;
		present_info.pWaitSemaphores = &render_finished_[image_index];
		present_info.swapchainCount = 1;
		present_info.pSwapchains = &swapchain_;
		present_info.pImageIndices = &image_index;
		const VkResult presented = vkQueuePresentKHR(present_queue_, &present_info);
		if (presented != VK_SUCCESS && presented != VK_SUBOPTIMAL_KHR) {
			check(presented, "vkQueuePresentKHR");
		}
	}

	void main_loop() {
		while (glfwWindowShouldClose(window_) == GLFW_FALSE) {
			glfwPollEvents();
			draw_frame();
		}
		check(vkDeviceWaitIdle(device_), "vkDeviceWaitIdle");
	}

	void cleanup() {
		vkDestroyFence(device_, in_flight_, nullptr);
		for (VkSemaphore semaphore : render_finished_) {
			vkDestroySemaphore(device_, semaphore, nullptr);
		}
		vkDestroySemaphore(device_, image_available_, nullptr);
		vkDestroyCommandPool(device_, command_pool_, nullptr);
		for (VkFramebuffer framebuffer : framebuffers_) {
			vkDestroyFramebuffer(device_, framebuffer, nullptr);
		}
		vkDestroyPipeline(device_, pipeline_, nullptr);
		vkDestroyPipelineLayout(device_, pipeline_layout_, nullptr);
		vkDestroyRenderPass(device_, render_pass_, nullptr);
		for (VkImageView view : image_views_) {
			vkDestroyImageView(device_, view, nullptr);
		}
		vkDestroySwapchainKHR(device_, swapchain_, nullptr);
		vkDestroyDevice(device_, nullptr);
		vkDestroySurfaceKHR(instance_, surface_, nullptr);
		vkDestroyInstance(instance_, nullptr);
		glfwDestroyWindow(window_);
		glfwTerminate();
	}
};

}  // namespace

int main() {
	try {
		TriangleApp app;
		app.run();
		return EXIT_SUCCESS;
	} catch (const std::exception& error) {
		std::cerr << "fatal: " << error.what() << '\n';
		return EXIT_FAILURE;
	}
}
