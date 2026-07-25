# WSL Vulkan Basics

Runnable companion project for the ZiCode article
[《在 WSL 里把 Vulkan 跑起来》](https://www.zicode.com/blog/learning-vulkan-in-wsl/).

The repository contains two programs:

- `vk-probe`: creates a Vulkan instance and reports every physical device.
- `vk-triangle`: opens an X11 window and renders a real RGB triangle through a
  Vulkan swapchain.

## Dependencies

```bash
sudo apt update
sudo apt install -y \
  build-essential cmake ninja-build pkg-config \
  libvulkan-dev vulkan-tools vulkan-validationlayers \
  glslc glslang-tools spirv-tools libglfw3-dev
```

## Build

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

The build compiles both GLSL shaders with `glslc` and validates the generated
SPIR-V with `spirv-val`.

## Run with WSL Dzn

```bash
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/dzn_icd.json
./build/vk-probe
./build/vk-triangle
```

## Run with Lavapipe

```bash
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
./build/vk-probe
./build/vk-triangle
```

The Dzn route uses the GPU through Direct3D 12. Lavapipe renders on the CPU and
is intended as a functional fallback, not a performance baseline.

## Run with validation

```bash
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/dzn_icd.json
export VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation
./build/vk-triangle
```

The validated version should run without `Validation Error` or `VUID-*`
messages. Dzn may still print its implementation-level non-conformance warning.

## Capture a presented frame

Mesa's screenshot layer captures a real swapchain image:

```bash
mkdir -p captures
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/dzn_icd.json
export VK_INSTANCE_LAYERS=VK_LAYER_MESA_screenshot
export VK_LAYER_MESA_SCREENSHOT_CONFIG="frames=3,output_dir=$PWD/captures"
./build/vk-triangle
```

After the third presented frame, `captures/3.png` contains the actual rendered
triangle.

## License

MIT
