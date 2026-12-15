# Building Black Engine on different operating systems

The native graphics application is currently Windows x64 only. Vulkan is an API,
not an operating system abstraction: the current backend creates a Win32 surface,
and the executable, diagnostics and several RHI backends use Windows APIs.
Removing the Windows Resource Compiler alone does not port the renderer.

## Linux / macOS: CPU research subset

Use CMake 3.25+ and a C++23-capable compiler. A non-Windows configuration selects
the CPU-only research subset automatically:

    cmake -S . -B build-cpu -DCMAKE_BUILD_TYPE=Release
    cmake --build build-cpu --parallel 2
    ctest --test-dir build-cpu --output-on-failure

This builds CPU geometry validation, mesh clustering, projected-error LOD,
directional shadow page planning and frame graph tests. It does not produce the
graphics application or a native Vulkan executable. On Windows the same subset
can be selected with -DBLACK_ENGINE_CPU_ONLY=ON. Non-Windows runtime support
remains unqualified; reports and patches are welcome.

## Windows native application

Use Visual Studio with Desktop development with C++, a Windows SDK, CMake 3.25+
and Vulkan headers. See README and the Windows workflow for the exact commands.
The Windows executable cannot run natively on Linux or macOS.

## Porting work

Separate window/input/timing and OS-specific diagnostics/file mapping, implement
Vulkan surface and loader support for the target OS, gate Direct3D and Win32
OpenGL backends, remove MSVC-only flags from non-MSVC targets, then validate
shader loading, swapchain, presentation and rendering on actual hardware.