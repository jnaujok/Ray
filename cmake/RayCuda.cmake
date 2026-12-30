# ---------------------------------------------------------------------------
# The NVIDIA GPU backend (RAY_CUDA, 2026-alpha-0.38.2): the OptiX path tracer
# (core/cuda/PathTracer.cu) compiled to PTX by nvcc and embedded in the
# program, and its host code (core/cuda/CudaBackend.cpp) in ray_render, which
# registers it with RayDevice. OptiX itself comes with the NVIDIA driver; its
# headers are NVIDIA's optix-dev repository, fetched at a pinned tag, never
# kept in this repository. RAY_OPTIX_INCLUDE points at a local copy instead.
#
# nvcc only preprocesses with the host compiler for PTX. CUDA 12.0 takes GCC
# up to 12: give RAY_CUDA_HOST_COMPILER (g++-12 on pico-dev) when the default
# compiler is newer.
# ---------------------------------------------------------------------------
find_package(CUDAToolkit REQUIRED)

set(RAY_OPTIX_INCLUDE "" CACHE PATH "OptiX SDK include directory (empty: fetch NVIDIA's optix-dev headers)")
set(RAY_OPTIX_TAG "v9.0.0" CACHE STRING "The optix-dev tag to fetch (OptiX 9.0 needs an R570 or later driver)")
set(RAY_CUDA_HOST_COMPILER "" CACHE STRING "Host compiler for nvcc (empty: nvcc's default)")
set(RAY_CUDA_PTX_ARCH "compute_75" CACHE STRING "The virtual architecture the PTX is made for (the driver compiles it for the GPU)")
# The release links the CUDA runtime statically (1.0.0-rc3), so its programs need only NVIDIA's
# driver, not the toolkit's libcudart; without a driver they render on the CPU as before.
option(RAY_CUDA_STATIC_RUNTIME "Link the CUDA runtime statically (CUDA::cudart_static)" OFF)
if(RAY_CUDA_STATIC_RUNTIME)
    set(RAY_CUDART CUDA::cudart_static)
else()
    set(RAY_CUDART CUDA::cudart)
endif()

if(NOT RAY_OPTIX_INCLUDE)
    FetchContent_Declare(optix
        GIT_REPOSITORY https://github.com/NVIDIA/optix-dev.git
        GIT_TAG        ${RAY_OPTIX_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_GetProperties(optix)
    if(NOT optix_POPULATED)
        FetchContent_Populate(optix)
    endif()
    set(RAY_OPTIX_INCLUDE "${optix_SOURCE_DIR}/include")
endif()
message(STATUS "GPU backend: CUDA ${CUDAToolkit_VERSION}, OptiX headers in ${RAY_OPTIX_INCLUDE}")

find_program(RAY_NVCC nvcc HINTS "${CUDAToolkit_BIN_DIR}" REQUIRED)
set(RAY_PTX "${CMAKE_BINARY_DIR}/PathTracer.ptx")
set(RAY_PTX_SOURCE "${CMAKE_BINARY_DIR}/PathTracerPtx.cpp")
set(RAY_NVCC_FLAGS -ptx -arch=${RAY_CUDA_PTX_ARCH} -std=c++17 -lineinfo
    -I${RAY_OPTIX_INCLUDE} -I${PROJECT_SOURCE_DIR}/core/shared -I${PROJECT_SOURCE_DIR}/core/cuda)
if(RAY_CUDA_HOST_COMPILER)
    list(APPEND RAY_NVCC_FLAGS -ccbin ${RAY_CUDA_HOST_COMPILER})
endif()
file(GLOB RAY_SHARED_HEADERS "${PROJECT_SOURCE_DIR}/core/shared/*.h")
add_custom_command(OUTPUT ${RAY_PTX}
    COMMAND ${RAY_NVCC} ${RAY_NVCC_FLAGS} ${PROJECT_SOURCE_DIR}/core/cuda/PathTracer.cu -o ${RAY_PTX}
    DEPENDS ${PROJECT_SOURCE_DIR}/core/cuda/PathTracer.cu ${PROJECT_SOURCE_DIR}/core/cuda/GpuTypes.h ${RAY_SHARED_HEADERS}
    COMMENT "nvcc: the GPU path tracer to PTX"
    VERBATIM)
add_custom_command(OUTPUT ${RAY_PTX_SOURCE}
    COMMAND ${CMAKE_COMMAND} -DPTX=${RAY_PTX} -DOUT=${RAY_PTX_SOURCE} -P ${PROJECT_SOURCE_DIR}/cmake/EmbedPtx.cmake
    DEPENDS ${RAY_PTX} ${PROJECT_SOURCE_DIR}/cmake/EmbedPtx.cmake
    COMMENT "Embedding the PTX"
    VERBATIM)

target_sources(ray_render PRIVATE core/cuda/CudaBackend.cpp ${RAY_PTX_SOURCE})
target_include_directories(ray_render PRIVATE core/cuda ${RAY_OPTIX_INCLUDE})
target_link_libraries(ray_render PUBLIC ${RAY_CUDART} ${CMAKE_DL_LIBS})
target_compile_definitions(ray_render PUBLIC RAY_HAVE_CUDA=1)
