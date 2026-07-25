#include <vulkan/vulkan.h>

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(VkResult result, const char* operation) {
	if (result != VK_SUCCESS) {
		throw std::runtime_error(
			std::string(operation) + " failed: " + std::to_string(result)
		);
	}
}

const char* device_type_name(VkPhysicalDeviceType type) {
	switch (type) {
	case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
		return "integrated GPU";
	case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
		return "discrete GPU";
	case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
		return "virtual GPU";
	case VK_PHYSICAL_DEVICE_TYPE_CPU:
		return "CPU";
	default:
		return "other";
	}
}

}  // namespace

int main() {
	VkApplicationInfo app_info{};
	app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	app_info.pApplicationName = "wsl-vulkan-probe";
	app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
	app_info.pEngineName = "none";
	app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
	app_info.apiVersion = VK_API_VERSION_1_1;

	VkInstanceCreateInfo create_info{};
	create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	create_info.pApplicationInfo = &app_info;

	VkInstance instance = VK_NULL_HANDLE;
	check(vkCreateInstance(&create_info, nullptr, &instance), "vkCreateInstance");

	uint32_t count = 0;
	check(
		vkEnumeratePhysicalDevices(instance, &count, nullptr),
		"count physical devices"
	);
	std::vector<VkPhysicalDevice> devices(count);
	check(
		vkEnumeratePhysicalDevices(instance, &count, devices.data()),
		"enumerate physical devices"
	);

	std::cout << "physical_devices=" << count << '\n';
	for (uint32_t index = 0; index < count; ++index) {
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(devices[index], &properties);
		std::cout
			<< '[' << index << "] " << properties.deviceName
			<< " | type=" << device_type_name(properties.deviceType)
			<< " | Vulkan "
			<< VK_VERSION_MAJOR(properties.apiVersion) << '.'
			<< VK_VERSION_MINOR(properties.apiVersion) << '.'
			<< VK_VERSION_PATCH(properties.apiVersion)
			<< '\n';
	}

	vkDestroyInstance(instance, nullptr);
	return EXIT_SUCCESS;
}
