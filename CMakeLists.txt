cmake_minimum_required(VERSION 3.21)
project(HelloTriangle LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

set(VULKAN_SDK_VERSION 1.4.363)

find_package(Vulkan)

if(NOT TARGET Vulkan::Headers)
    include(FetchContent)
    set(VULKAN_SDK_VERSION 1.4.363)
    FetchContent_Declare(Vulkan-Headers
        GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
        GIT_TAG        v${VULKAN_SDK_VERSION}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Vulkan-Headers)
endif()

# volk
find_package(volk CONFIG)

if(NOT TARGET volk::volk_headers)
    message(STATUS "volk not found on the system: fetching from GitHub")
    include(FetchContent)
    set(VOLK_HEADERS_ONLY   ON  CACHE BOOL "" FORCE)
    set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(volk
        GIT_REPOSITORY https://github.com/zeux/volk.git
        GIT_TAG        vulkan-sdk-${VULKAN_SDK_VERSION}.0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(volk)
endif()

# SDL3
find_package(SDL3 CONFIG)

if(NOT TARGET SDL3::SDL3)
    message(STATUS "SDL3 not found on the system: fetching from GitHub")
    include(FetchContent)
    set(SDL_SHARED       OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC       ON  CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-3.4.20
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(SDL3)
endif()

find_program(SLANGC_EXECUTABLE slangc
    HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin"
    REQUIRED)

set(SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shader_base.slang)
set(SHADER_SPV ${CMAKE_CURRENT_BINARY_DIR}/shader.spv)

add_custom_command(
    OUTPUT  ${SHADER_SPV}
    COMMAND ${SLANGC_EXECUTABLE} ${SHADER_SRC}
            -target spirv -profile spirv_1_4 -emit-spirv-directly
            -fvk-use-entrypoint-name
            -entry vertMain -entry fragMain
            -o ${SHADER_SPV}
    DEPENDS ${SHADER_SRC}
    COMMENT "Compiling shader_base.slang -> shader.spv"
    VERBATIM)
add_custom_target(shaders DEPENDS ${SHADER_SPV})

add_executable(Minimal_Triangle Minimal_Triangle.cpp)
add_dependencies(Minimal_Triangle shaders)

target_link_libraries(Minimal_Triangle PRIVATE
    volk::volk_headers
    Vulkan::Headers
    SDL3::SDL3)

target_compile_definitions(Minimal_Triangle PRIVATE
    "SHADER_FILE_PATH=\"${SHADER_SPV}\"")
