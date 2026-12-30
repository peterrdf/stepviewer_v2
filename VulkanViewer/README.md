# VulkanViewer

A Vulkan based IFC and STEP viewer. It compiles the parsing, model structure and property sources in `../include`
unchanged, so models are loaded through the same ifcengine logic as the MFC viewers.
The UI uses GLFW and Dear ImGui.

## Features

- IFC (`.ifc`, `.ifczip`) and STEP (`.stp`, `.step`, `.stpz`) files, one or several at once
- Model tree with header, IFC spatial structure and STEP product structure, visibility check boxes and "Show only this"
- Properties and attributes windows
- Picking, highlighting, zoom to fit/selection, face edges

## Requirements

- CMake 3.24+, a C++17 compiler
- Vulkan SDK (including `glslc`), OpenGL development files (required to compile the shared sources)
- GLFW 3.3+ (downloaded by CMake if not installed); Dear ImGui is always downloaded
- A 64-bit ifcengine library

On Ubuntu:

```sh
sudo apt install cmake ninja-build g++ libvulkan-dev glslc libglfw3-dev libgl-dev libglu1-mesa-dev
```

## Build

Linux needs `libifcengine.so` from an [ifcengine package](https://rdf.bg/); it is not part of this repository.

```sh
cmake -S VulkanViewer -B build -G Ninja -DIFCENGINE_LIBRARY=/path/to/libifcengine.so
cmake --build build
ctest --test-dir build
```

Windows (Visual Studio 2022) uses `stepengine/lib/x64/ifcengine.lib` by default:

```bat
cmake -S VulkanViewer -B build -A x64
cmake --build build --config Release
```

## Usage

```sh
build/VulkanViewer building.ifc assembly.stp
build/VulkanViewer --dump building.ifc    # print trees and properties, no window
build/VulkanViewer --validation           # enable the Vulkan validation layer
```

Files can also be opened with `Ctrl+O` or dropped on the window.

| Input | Action |
|---|---|
| Left drag | Orbit |
| Right/middle drag, Shift+drag | Pan |
| Wheel | Zoom |
| Left click | Select |
| `A` / `F` | Zoom to fit / to selection |

## Limitations

- Textures and attribute editing from the MFC viewers are not supported.
- Coordinates of multiple files are shown as stored; files with different length units are not rescaled to match.
