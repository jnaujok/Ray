cmake_minimum_required(VERSION 3.18)
# std::filesystem needs macOS 10.15 or later (an Intel build would otherwise
# aim lower and fail); set before project() so it applies everywhere.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS to run on")
endif()
project(Ray VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Never fuse a multiply and an add into one rounding (2026-alpha-0.37.1).
# GCC does by default wherever the target has FMA (GitHub's GCC runners
# build for one that does), which changes results in their last bits, so a
# build's images and the SIMD lanes' answers would depend on the machine.
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()

option(RAY_BUILD_TESTS "Build the regression tests" ON)
option(RAY_BUILD_EDITOR "Build the cross-platform wxWidgets scene editor (ray-editor)" OFF)
option(RAY_USE_CCACHE  "Compile through ccache when it is installed" ON)
option(RAY_BUILD_LIBRARY "Build RayCore, the core as a shared library with a C interface (for Unreal Engine)" ON)
option(RAY_CUDA "Build the NVIDIA GPU backend (CUDA and OptiX; --device cuda)" OFF)
option(RAY_OIDN "Build with Intel Open Image Denoise (downloads its release binaries), for the camera's denoise method \"oidn\"" OFF)

# ccache keeps compiled objects between builds, so rebuilding a tree (or a
# second build directory) after a small change takes seconds.
if(RAY_USE_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(RAY_CCACHE_PROGRAM ccache)
    if(RAY_CCACHE_PROGRAM)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${RAY_CCACHE_PROGRAM}")
        message(STATUS "Compiling through ccache: ${RAY_CCACHE_PROGRAM}")
    endif()
endif()

# ---------------------------------------------------------------------------
# IASLib: strings, files, threads, sockets, JSON (scene files) and SJSON (the
# compact binary JSON the master and engines talk in). Only the pieces the ray
# tracer needs are switched on, so no database or TLS libraries are required.
# SJSON can use liblz4 and libzstd when it finds them; they are kept out so
# every build, and every build's network packets, are the same.
# ---------------------------------------------------------------------------
set(USE_THREADS          ON  CACHE BOOL "" FORCE)
set(USE_NETWORK          ON  CACHE BOOL "" FORCE)
set(USE_DATABASE         OFF CACHE BOOL "" FORCE)
set(USE_SQLITE           OFF CACHE BOOL "" FORCE)
set(USE_JSON             ON  CACHE BOOL "" FORCE)
set(USE_SJSON            ON  CACHE BOOL "" FORCE)
set(LZ4_INCLUDE_DIR      "" CACHE PATH "" FORCE)
set(LZ4_LIBRARY          "" CACHE FILEPATH "" FORCE)
set(ZSTD_INCLUDE_DIR     "" CACHE PATH "" FORCE)
set(ZSTD_LIBRARY         "" CACHE FILEPATH "" FORCE)
set(USE_MEMORY_DEBUGGING OFF CACHE BOOL "" FORCE)
set(IASLIB_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
set(CMAKE_DISABLE_FIND_PACKAGE_OpenSSL ON CACHE BOOL "" FORCE)

include(FetchContent)
# SJSON came after the v3.0.0 tag, so this pins the commit that added it
# (and, since 0.29.11.2, TList node managers and the one-thread
# CMemoryFixedHeap; since 0.29.12, faster number text and SJSON stream
# coding) until there is a release tag to use.
FetchContent_Declare(IASLib
    GIT_REPOSITORY https://github.com/jnaujok/IASLib.git
    GIT_TAG        8f9c89942e8f95ab48cd44d30115283b8fb6edc5)
FetchContent_MakeAvailable(IASLib)

# ---------------------------------------------------------------------------
# Ray's code in two parts, with a line between them:
#
#   scene_core   everything that reads and describes a scene, traces a ray
#                through it and finishes a picture: loaders, shapes, materials,
#                textures, lights, lenses, settings, photons, samplers, color
#                models, the flattened scene (SceneSnapshot) and the math in
#                core/shared. Any renderer can link it.
#   ray_render   what drives Ray's own render: tiles, tasks, the farm and its
#                wire, the choice of device, and the GPU backend (RAY_CUDA).
#
# scene_core uses nothing of ray_render's. Two things hold it to that: the
# scene tests (format_test, shared_test) link scene_core alone, and
# lint_core_line checks what its files include (RAY_RENDER_HEADERS below).
# ray_core is the two together, what every program links.
#
# Both are OBJECT libraries on purpose: scene object and material classes
# register themselves with static constructors (DYNAMIC_IMPLEMENTS), and a
# static library would let the linker drop them.
# ---------------------------------------------------------------------------
set(SCENE_CORE_SOURCES
    core/src/AdaptiveSampler.cpp
    core/src/SceneSnapshot.cpp
    core/src/AmbientMaterial.cpp
    core/src/GlowMaterial.cpp
    core/src/HairMaterial.cpp
    core/src/Box.cpp
    core/src/BumpMap.cpp
    core/src/BoxSampler.cpp
    core/src/Camera.cpp
    core/src/BarkTexture.cpp
    core/src/BricksTexture.cpp
    core/src/StrataTexture.cpp
    core/src/CausticsTexture.cpp
    core/src/CombineTexture.cpp
    core/src/ControlGroup.cpp
    core/src/CavityTexture.cpp
    core/src/CellsTexture.cpp
    core/src/CheckerTexture.cpp
    core/src/CenterSampler.cpp
    core/src/ClipColorModel.cpp
    core/src/Color.cpp
    core/src/Cone.cpp
    core/src/Csg.cpp
    core/src/Curves.cpp
    core/src/Fur.cpp
    core/src/FurMotion.cpp
    core/src/FurSkin.cpp
    core/src/Moving.cpp
    core/src/Animated.cpp
    core/src/Keyframes.cpp
    core/src/Passes.cpp
    core/src/Polarizer.cpp
    core/src/ColorModel.cpp
    core/src/CornerSampler.cpp
    core/src/Cylinder.cpp
    core/src/DeviceNames.cpp
    core/src/DiffuseMaterial.cpp
    core/src/FaceColorTexture.cpp
    core/src/GammaColorModel.cpp
    core/src/HdrColorModel.cpp
    core/src/ImageExport.cpp
    core/src/ImageFile.cpp
    core/src/ImageWriter.cpp
    core/src/ImageTexture.cpp
    core/src/FilmColorModel.cpp
    core/src/TubeColorModel.cpp
    core/src/SensorColorModel.cpp
    core/src/LayersTexture.cpp
    core/src/Lens.cpp
    core/src/LensFlare.cpp
    core/src/Light.cpp
    core/src/LightArray.cpp
    core/src/MarbleTexture.cpp
    core/src/Material.cpp
    core/src/Maps.cpp
    core/src/MaterialList.cpp
    core/src/Matrix.cpp
    core/src/Include.cpp
    core/src/Mesh.cpp
    core/src/Instance.cpp
    core/src/Subdivision.cpp
    core/src/Displacement.cpp
    core/src/ModelFile.cpp
    core/src/GltfFile.cpp
    core/src/Rig.cpp
    core/src/DracoDecoder.cpp
    core/src/BlendFile.cpp
    core/src/Decompress.cpp
    core/src/Denoise.cpp
    core/src/NoiseTexture.cpp
    core/src/Objects.cpp
    core/src/ObjectsArray.cpp
    core/src/PictureFinish.cpp
    core/src/PixelAccumulator.cpp
    core/src/PixelSampler.cpp
    core/src/JpegImage.cpp
    core/src/PngImage.cpp
    core/src/WebpImage.cpp
    core/src/Presets.cpp
    core/src/Photons.cpp
    core/src/Plane.cpp
    core/src/PtLight.cpp
    core/src/Rays.cpp
    core/src/RandomSampler.cpp
    core/src/RayCountMap.cpp
    core/src/RaySettings.cpp
    core/src/RectangleLight.cpp
    core/src/ReflectiveMaterial.cpp
    core/src/RegolithMaterial.cpp
    core/src/PrintedMaterial.cpp
    core/src/MetalMaterial.cpp
    core/src/ReinhardColorModel.cpp
    core/src/Scene.cpp
    core/src/SceneJson.cpp
    core/src/SolidTexture.cpp
    core/src/SubsurfaceMaterial.cpp
    core/src/SpecularMaterial.cpp
    core/src/Sphere.cpp
    core/src/SphereLight.cpp
    core/src/Spectrum.cpp
    core/src/Filters.cpp
    core/src/SpotLight.cpp
    core/src/DirectionalLight.cpp
    core/src/Environment.cpp
    core/src/Haze.cpp
    core/src/LocalShape.cpp
    core/src/Torus.cpp
    core/src/Expression.cpp
    core/src/FieldShape.cpp
    core/src/Implicit.cpp
    core/src/Blob.cpp
    core/src/Fractal.cpp
    core/src/Bezier.cpp
    core/src/BSpline.cpp
    core/src/Disc.cpp
    core/src/Annulus.cpp
    core/src/Parallel.cpp
    core/src/Paraboloid.cpp
    core/src/Hyperboloid.cpp
    core/src/Superquadric.cpp
    core/src/RoundedBox.cpp
    core/src/FontFile.cpp
    core/src/Outline.cpp
    core/src/Text.cpp
    core/src/Extruder.cpp
    core/src/Profile.cpp
    core/src/Lathe.cpp
    core/src/LayeredMaterial.cpp
    core/src/PbrMaterial.cpp
    core/src/LensElements.cpp
    core/src/Extrusion.cpp
    core/src/Sweep.cpp
    core/src/Cloth.cpp
    core/src/Neon.cpp
    core/src/Bloom.cpp
    core/src/SrgbColorModel.cpp
    core/src/StratifiedSampler.cpp
    core/src/Texture.cpp
    core/src/Transform.cpp
    core/src/TransparentMaterial.cpp
    core/src/Triangle.cpp
    core/src/Vector.cpp
    core/src/WoodTexture.cpp
    core/src/SimdLevel.cpp
)

set(RAY_RENDER_SOURCES
    core/src/RenderBackend.cpp
    core/src/ProcessPriority.cpp
    core/src/DnsSd.cpp
    core/src/Farm.cpp
    core/src/FarmKey.cpp
    core/src/SystemMemory.cpp
    core/src/SocketTaskMaster.cpp
    core/src/SocketTaskSlave.cpp
    core/src/TaskMaster.cpp
    core/src/TaskSlave.cpp
    core/src/ThreadTaskMaster.cpp
    core/src/TileTracer.cpp
    core/src/FrameRenderer.cpp
    core/src/WireProtocol.cpp
)

# Headers of ray_render, which no file of scene_core may include.
set(RAY_RENDER_HEADERS
    core/include/DnsSd.h
    core/include/Farm.h
    core/include/FarmKey.h
    core/include/FrameRenderer.h
    core/include/MsgTag.h
    core/include/ProcessPriority.h
    core/include/RayCoreApi.h
    core/include/RenderBackend.h
    core/include/SocketTaskMaster.h
    core/include/SocketTaskSlave.h
    core/include/SystemMemory.h
    core/include/TaskMaster.h
    core/include/TaskSlave.h
    core/include/ThreadTaskMaster.h
    core/include/TileTracer.h
    core/include/WireProtocol.h
    core/include/WorkQueue.h
)

# The lane kernels (2026-alpha-0.37.1): each source in core/src/simd/ built for
# its own instruction set, chosen at run time (SimdLevel.h), on x86-64 only.
# Contraction into fused multiply-adds is off in them, so each lane makes the
# scalar code's operations and every width gives the same images.
set(RAY_SIMD_X86 OFF)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|x64)$" AND NOT CMAKE_OSX_ARCHITECTURES MATCHES ";")
    set(RAY_SIMD_X86 ON)
    list(APPEND SCENE_CORE_SOURCES
        core/src/simd/LensKernel_sse2.cpp
        core/src/simd/LensKernel_avx2.cpp
        core/src/simd/LensKernel_avx512.cpp)
    if(MSVC)
        set_source_files_properties(core/src/simd/LensKernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2;/fp:precise")
        set_source_files_properties(core/src/simd/LensKernel_avx512.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX512;/fp:precise")
    else()
        set_source_files_properties(core/src/simd/LensKernel_sse2.cpp PROPERTIES COMPILE_OPTIONS "-msse2;-ffp-contract=off")
        set_source_files_properties(core/src/simd/LensKernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-ffp-contract=off")
        set_source_files_properties(core/src/simd/LensKernel_avx512.cpp PROPERTIES COMPILE_OPTIONS "-mavx512f;-ffp-contract=off")
    endif()
endif()

add_library(scene_core OBJECT ${SCENE_CORE_SOURCES})
target_include_directories(scene_core PUBLIC core/include core/shared)
target_include_directories(scene_core PRIVATE core/src/simd)
if(RAY_SIMD_X86)
    target_compile_definitions(scene_core PRIVATE RAY_SIMD_KERNELS_X86=1)
endif()
target_link_libraries(scene_core PUBLIC IASLib::IASLib)

add_library(ray_render OBJECT ${RAY_RENDER_SOURCES})
target_link_libraries(ray_render PUBLIC scene_core)
if(WIN32)
    # For Farm.cpp: the networks the machine is on.
    target_link_libraries(ray_render PUBLIC iphlpapi)
endif()

# The two together. An object library's objects go only to what links it
# directly, so they are handed on as sources.
add_library(ray_core INTERFACE)
target_link_libraries(ray_core INTERFACE scene_core ray_render)
target_sources(ray_core INTERFACE $<TARGET_OBJECTS:scene_core> $<TARGET_OBJECTS:ray_render>)
if(RAY_CUDA)
    include(cmake/RayCuda.cmake)
endif()

# ---------------------------------------------------------------------------
# Intel Open Image Denoise (RAY_OIDN): its official release, downloaded and
# pinned by SHA-256, for the camera's "denoise": { "method": "oidn" }. Without
# it that method falls back to Ray's own denoiser.
# ---------------------------------------------------------------------------
if(RAY_OIDN)
    set(RAY_OIDN_VERSION 2.5.1)
    if(WIN32)
        set(RAY_OIDN_ASSET x64.windows.zip)
        set(RAY_OIDN_SHA256 f11f91bc072a5e3a564515724cb72ab8fcfbc445c84a84c197ff9b16cc01396f)
    elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
        set(RAY_OIDN_ASSET arm64.macos.tar.gz)
        set(RAY_OIDN_SHA256 98e0aca8e7ab69e9f4f0191582a500fd8b0d9085d68662f18ab6469e934a6efd)
    elseif(APPLE)
        set(RAY_OIDN_ASSET x86_64.macos.tar.gz)
        set(RAY_OIDN_SHA256 a4341639005a33ce0d944bd7c771ce34de1465be7eb3189b7c3b5b0064429832)
    else()
        set(RAY_OIDN_ASSET x86_64.linux.tar.gz)
        set(RAY_OIDN_SHA256 743c3e2aff8c220d5d70fe6cb970fb3d36f2702d2693c61d1d148e404cf37cd6)
    endif()
    FetchContent_Declare(oidn
        URL      https://github.com/RenderKit/oidn/releases/download/v${RAY_OIDN_VERSION}/oidn-${RAY_OIDN_VERSION}.${RAY_OIDN_ASSET}
        URL_HASH SHA256=${RAY_OIDN_SHA256})
    FetchContent_GetProperties(oidn)
    if(NOT oidn_POPULATED)
        FetchContent_Populate(oidn)
    endif()
    find_package(OpenImageDenoise ${RAY_OIDN_VERSION} EXACT REQUIRED CONFIG PATHS "${oidn_SOURCE_DIR}" NO_DEFAULT_PATH
                 NO_CMAKE_FIND_ROOT_PATH)  # also when cross-compiling (osxcross)
    target_link_libraries(scene_core PUBLIC OpenImageDenoise)
    target_compile_definitions(scene_core PRIVATE RAY_HAVE_OIDN=1)
    # The release's libraries, for the programs and RayCore to load beside
    # them (OpenImageDenoise, its core and its CPU device).
    if(WIN32)
        file(GLOB RAY_OIDN_RUNTIME "${oidn_SOURCE_DIR}/bin/*.dll")
    else()
        file(GLOB RAY_OIDN_RUNTIME "${oidn_SOURCE_DIR}/lib/*${CMAKE_SHARED_LIBRARY_SUFFIX}*")
    endif()
    message(STATUS "Open Image Denoise ${RAY_OIDN_VERSION}: ${oidn_SOURCE_DIR}")
endif()
if(MSVC)
    target_compile_definitions(scene_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
    target_compile_options(scene_core PRIVATE /W3)
    target_compile_options(ray_render PRIVATE /W3)
else()
    target_compile_options(scene_core PRIVATE -Wall)
    target_compile_options(ray_render PRIVATE -Wall)
endif()

# ---------------------------------------------------------------------------
# RayCore: the core as a shared library (libRayCore.so, libRayCore.dylib,
# RayCore.dll), for programs that drive Ray themselves, such as Unreal
# Engine's Movie Render Queue pass. It is made from ray_core's objects,
# so the classes that register themselves are all in it, and exports only the
# C interface in core/include/RayCoreApi.h (IASLib goes inside it). The
# objects are compiled position-independent with hidden symbols for it, which
# changes no arithmetic: the programs' images stay byte for byte the same.
# ---------------------------------------------------------------------------
set(RAY_RELEASE "3.3.2")
if(RAY_BUILD_LIBRARY)
    set_target_properties(scene_core ray_render IASLib PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    add_library(RayCore SHARED $<TARGET_OBJECTS:scene_core> $<TARGET_OBJECTS:ray_render> core/src/RayCoreApi.cpp)
    target_include_directories(RayCore PUBLIC core/include core/shared)
    target_link_libraries(RayCore PRIVATE IASLib::IASLib)
    if(WIN32)
        target_link_libraries(RayCore PRIVATE iphlpapi)
    endif()
    if(RAY_OIDN)
        target_link_libraries(RayCore PRIVATE OpenImageDenoise)
    endif()
    if(RAY_CUDA)
        target_link_libraries(RayCore PRIVATE ${RAY_CUDART} ${CMAKE_DL_LIBS})
    endif()
    # Libraries it needs (Open Image Denoise's) are looked for beside it, as
    # the Unreal plugin keeps them.
    if(APPLE)
        set_target_properties(RayCore PROPERTIES INSTALL_RPATH "@loader_path" BUILD_WITH_INSTALL_RPATH OFF)
    elseif(UNIX)
        set_target_properties(RayCore PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
    endif()
    target_compile_definitions(RayCore PRIVATE RAYCORE_BUILDING RAY_RELEASE="${RAY_RELEASE}")
    set_target_properties(RayCore PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    if(MSVC)
        target_compile_definitions(RayCore PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    endif()
endif()

# ---------------------------------------------------------------------------
# Command-line programs (Windows, Linux, macOS)
# ---------------------------------------------------------------------------
add_executable(raythrower raythrower/main.cpp)
target_link_libraries(raythrower PRIVATE ray_core)

add_executable(rayengine
    rayengine/main.cpp
    rayengine/Machine.cpp
    rayengine/Service.cpp
    rayengine/WindowsService.cpp
    rayengine/Worker.cpp
)
target_link_libraries(rayengine PRIVATE ray_core)

# On Windows, Open Image Denoise's DLLs go beside the programs (elsewhere the
# programs find them by their run path).
if(WIN32 AND RAY_OIDN)
    add_custom_command(TARGET raythrower POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RAY_OIDN_RUNTIME} $<TARGET_FILE_DIR:raythrower>)
endif()


# ---------------------------------------------------------------------------
# Cross-platform scene editor (wxWidgets): its logic always, the program with
# RAY_BUILD_EDITOR
# ---------------------------------------------------------------------------
add_subdirectory(editor)

# ---------------------------------------------------------------------------
# Installing and packaging (.deb and .rpm with CPack)
# ---------------------------------------------------------------------------
include(cmake/RayPackaging.cmake)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(RAY_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
