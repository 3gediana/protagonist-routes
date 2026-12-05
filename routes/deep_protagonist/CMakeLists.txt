cmake_minimum_required(VERSION 3.25)
project(deep_protagonist
    VERSION 0.0.1
    DESCRIPTION "Single super-agent trained with PPO in a real 3D world"
    LANGUAGES CXX
)

# ============================================================================
# Global settings
# ============================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/W4>
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>
        $<$<COMPILE_LANGUAGE:CXX>:/EHsc>
    )
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Viewer needs raylib + X11/GL dev libraries, which headless training
# servers typically lack. The trainer/dump only ever used raylib for the
# Color struct in Daylight.hpp, so with the viewer OFF they compile
# raylib-free (DP_HEADLESS_NO_RAYLIB) and no X11 deps are required.
option(DP_BUILD_VIEWER "Build the raylib 3D viewer executable" ON)
# On servers whose system CUDA toolkit is too old for the prebuilt libtorch
# (e.g. nvcc 11.x while torch requires 12.x), caffe2's cuda.cmake aborts in
# find_package(Torch) even when the consumer compiles no .cu files at all.
# libtorch however ships its own CUDA userland runtime in lib/. Predefining
# the torch::cudart target trips cuda.cmake's include guard so toolkit
# detection is skipped entirely; linking uses the bundled cudart, which is
# exactly what torch_cuda was built against.
option(DP_USE_BUNDLED_CUDART "Skip CUDA toolkit detection, use libtorch's bundled cudart" OFF)

if(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
endif()

# ============================================================================
# libtorch
# ============================================================================
set(LIBTORCH_DIR "${CMAKE_SOURCE_DIR}/third_party/libtorch")
if(NOT EXISTS "${LIBTORCH_DIR}/share/cmake/Torch/TorchConfig.cmake")
    message(FATAL_ERROR
        "libtorch not found at ${LIBTORCH_DIR}.\n"
        "Run scripts/download_libtorch.ps1 first (downloads ~2.65GB).")
endif()
if(DP_USE_BUNDLED_CUDART)
    file(GLOB DP_BUNDLED_CUDART "${LIBTORCH_DIR}/lib/libcudart-*.so*")
    if(NOT DP_BUNDLED_CUDART)
        message(FATAL_ERROR "DP_USE_BUNDLED_CUDART=ON but no bundled libcudart found in ${LIBTORCH_DIR}/lib")
    endif()
    list(GET DP_BUNDLED_CUDART 0 DP_BUNDLED_CUDART)
    message(STATUS "Using bundled cudart: ${DP_BUNDLED_CUDART}")
    add_library(torch::cudart SHARED IMPORTED GLOBAL)
    set_target_properties(torch::cudart PROPERTIES
        IMPORTED_LOCATION "${DP_BUNDLED_CUDART}"
    )
endif()

list(APPEND CMAKE_PREFIX_PATH "${LIBTORCH_DIR}")
find_package(Torch REQUIRED)
message(STATUS "Found Torch: ${TORCH_LIBRARIES}")
# libtorch documents that consumers must honor TORCH_CXX_FLAGS (mostly
# the _GLIBCXX_USE_CXX11_ABI setting). MSVC builds ignore this.
if(NOT MSVC AND DEFINED TORCH_CXX_FLAGS)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${TORCH_CXX_FLAGS}")
endif()

if(MSVC)
    file(GLOB TORCH_DLLS "${LIBTORCH_DIR}/lib/*.dll")
endif()

# ============================================================================
# Third-party (FetchContent) - tomlplusplus + spdlog
# ============================================================================
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG        v3.4.0
    GIT_SHALLOW    TRUE
)
set(SPDLOG_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG        v1.14.1
    GIT_SHALLOW    TRUE
)
# raylib for 3D rendering. Disable audio (we don't need it) and examples/games.
if(DP_BUILD_VIEWER)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    set(SUPPORT_MODULE_RAUDIO OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG        5.0
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(tomlplusplus spdlog raylib)
else()
    FetchContent_MakeAvailable(tomlplusplus spdlog)
endif()

# ============================================================================
# Shared core sources (used by both viewer and trainer)
# ============================================================================
set(DP_CORE_SOURCES
    src/world/Heightmap.cpp
    src/world/BiomeMap.cpp
    src/world/RiverSystem.cpp
    src/world/CaveSystem.cpp
    src/world/World.cpp
    src/world/Physics.cpp
    src/world/FoodSystem.cpp
    src/world/Decorations.cpp
    src/world/Daylight.cpp
    src/world/PlantSystem.cpp
    src/world/AnimalSystem.cpp
    src/world/ResourceSystem.cpp
    src/world/BuildingSystem.cpp
    src/world/FireSystem.cpp
    src/world/WeatherSystem.cpp
    src/world/FarmingSystem.cpp
    src/agent/CapsuleAgent.cpp
    src/agent/EpisodeManager.cpp
    src/agent/Inventory.cpp
    src/agent/Observation.cpp
    src/agent/Perception.cpp
    src/agent/ProgressTracker.cpp
    src/agent/RewardSystem.cpp
    src/agent/Shelter.cpp
    src/agent/SpatialMemory.cpp
    src/agent/TameSystem.cpp
    src/agent/VitalSystem.cpp
    src/agent/Wardrobe.cpp
    src/env/Environment.cpp
    src/env/VecEnv.cpp
    src/policy/PPO.cpp
)

# ============================================================================
# Main executable (raylib viewer + self-tests)
# ============================================================================
if(DP_BUILD_VIEWER)
add_executable(deep_protagonist
    src/main.cpp
    ${DP_CORE_SOURCES}
    src/render/WorldRenderer.cpp
    src/render/FlyCamera.cpp
)
target_include_directories(deep_protagonist PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
# Inject absolute asset path so WorldRenderer can find Quaternius GLB
# files regardless of where the .exe is run from.
target_compile_definitions(deep_protagonist PRIVATE
    DP_ASSET_DIR="${CMAKE_SOURCE_DIR}/third_party/assets"
)
target_link_libraries(deep_protagonist PRIVATE
    ${TORCH_LIBRARIES}
    tomlplusplus::tomlplusplus
    spdlog::spdlog
    raylib
)
target_compile_features(deep_protagonist PRIVATE cxx_std_20)
if(UNIX AND NOT APPLE)
    target_link_libraries(deep_protagonist PRIVATE Threads::Threads)
endif()

# raylib on Windows brings in winmm/gdi32 etc - already handled by raylib's CMake

# On Windows: copy libtorch DLLs next to the .exe so it can run
if(MSVC)
    add_custom_command(TARGET deep_protagonist POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${TORCH_DLLS}
        $<TARGET_FILE_DIR:deep_protagonist>)
endif()
endif() # DP_BUILD_VIEWER

# ============================================================================
# Headless trainer executable (no raylib, drives Environment directly)
# ============================================================================
add_executable(deep_protagonist_train
    src/main_train.cpp
    ${DP_CORE_SOURCES}
)
target_include_directories(deep_protagonist_train PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(deep_protagonist_train PRIVATE
    ${TORCH_LIBRARIES}
    tomlplusplus::tomlplusplus
    spdlog::spdlog
)
if(DP_BUILD_VIEWER)
    # headers only - we never call InitWindow() so no graphics
    # context is created at runtime; needed because Daylight.hpp
    # exposes Color in its public API.
    target_link_libraries(deep_protagonist_train PRIVATE raylib)
else()
    target_compile_definitions(deep_protagonist_train PRIVATE DP_HEADLESS_NO_RAYLIB=1)
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(deep_protagonist_train PRIVATE Threads::Threads)
endif()
target_compile_features(deep_protagonist_train PRIVATE cxx_std_20)

# Same DLL drop next to the trainer .exe so it can find libtorch dlls.
if(MSVC)
    add_custom_command(TARGET deep_protagonist_train POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${TORCH_DLLS}
        $<TARGET_FILE_DIR:deep_protagonist_train>)
endif()

# ============================================================================
# Replay scene dumper (VIEWER SUPPORT - headless, emits world.json + frames.json)
# ============================================================================
add_executable(deep_protagonist_dump
    tools/scene_dump.cpp
    ${DP_CORE_SOURCES}
)
target_include_directories(deep_protagonist_dump PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(deep_protagonist_dump PRIVATE
    ${TORCH_LIBRARIES}
    tomlplusplus::tomlplusplus
    spdlog::spdlog
)
if(DP_BUILD_VIEWER)
    target_link_libraries(deep_protagonist_dump PRIVATE raylib)
else()
    target_compile_definitions(deep_protagonist_dump PRIVATE DP_HEADLESS_NO_RAYLIB=1)
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(deep_protagonist_dump PRIVATE Threads::Threads)
endif()
target_compile_features(deep_protagonist_dump PRIVATE cxx_std_20)
if(MSVC)
    add_custom_command(TARGET deep_protagonist_dump POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${TORCH_DLLS}
        $<TARGET_FILE_DIR:deep_protagonist_dump>)
endif()

# ============================================================================
# Summary
# ============================================================================
message(STATUS "")
message(STATUS "deep_protagonist ${PROJECT_VERSION}")
message(STATUS "  C++ standard      : ${CMAKE_CXX_STANDARD}")
message(STATUS "  libtorch          : ${LIBTORCH_DIR}")
message(STATUS "  Build type        : ${CMAKE_BUILD_TYPE}")
message(STATUS "")
