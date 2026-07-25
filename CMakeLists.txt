cmake_minimum_required(VERSION 3.20)
project(wsl_vulkan_basics LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Vulkan REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLFW REQUIRED IMPORTED_TARGET glfw3)
find_program(
	GLSLC_EXECUTABLE
	NAMES glslc
	HINTS ENV VULKAN_SDK
	PATH_SUFFIXES bin
	REQUIRED
)
find_program(
	SPIRV_VAL_EXECUTABLE
	NAMES spirv-val
	HINTS ENV VULKAN_SDK
	PATH_SUFFIXES bin
	REQUIRED
)

add_executable(vk-probe src/device_probe.cpp)
target_link_libraries(vk-probe PRIVATE Vulkan::Vulkan)
target_compile_options(vk-probe PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
	add_test(NAME device-probe COMMAND vk-probe)
endif()

set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(SHADER_OUTPUTS)
foreach(SHADER triangle.vert triangle.frag)
	set(SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}")
	set(SHADER_OUTPUT "${SHADER_OUTPUT_DIR}/${SHADER}.spv")
	add_custom_command(
		OUTPUT "${SHADER_OUTPUT}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${SHADER_OUTPUT_DIR}"
		COMMAND "${GLSLC_EXECUTABLE}" "${SHADER_SOURCE}" -o "${SHADER_OUTPUT}"
		COMMAND "${SPIRV_VAL_EXECUTABLE}" "${SHADER_OUTPUT}"
		DEPENDS "${SHADER_SOURCE}"
		VERBATIM
	)
	list(APPEND SHADER_OUTPUTS "${SHADER_OUTPUT}")
endforeach()

add_custom_target(vk-triangle-shaders ALL DEPENDS ${SHADER_OUTPUTS})

add_executable(vk-triangle src/triangle.cpp)
add_dependencies(vk-triangle vk-triangle-shaders)
target_link_libraries(vk-triangle PRIVATE Vulkan::Vulkan PkgConfig::GLFW)
target_compile_definitions(
	vk-triangle
	PRIVATE VK_TRIANGLE_SHADER_DIR="${SHADER_OUTPUT_DIR}"
)
target_compile_options(vk-triangle PRIVATE -Wall -Wextra -Wpedantic)
