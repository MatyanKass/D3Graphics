cmake_minimum_required(VERSION 3.22)
project(D3Graphics LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(D3_BUILD_DESKTOP "Build the desktop showcase" ON)
option(D3_BUILD_TESTS "Build tests" ON)

# ---- Vulkan ----------------------------------------------------------------
if(ANDROID)
  set(D3_VULKAN_LIBS vulkan)
else()
  find_package(Vulkan REQUIRED)
  set(D3_VULKAN_LIBS Vulkan::Vulkan)
endif()

# ---- Shaders: GLSL -> SPIR-V -> C headers ------------------------------------
find_program(GLSLANG_VALIDATOR NAMES glslangValidator HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin")
if(NOT GLSLANG_VALIDATOR)
  message(FATAL_ERROR "glslangValidator not found (Vulkan SDK, or apt install glslang-tools)")
endif()
set(D3_SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(D3_SPV_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/spv)
file(MAKE_DIRECTORY ${D3_SPV_DIR})
file(GLOB D3_SHADER_INCLUDES ${D3_SHADER_DIR}/*.glsl)
set(D3_SHADERS mesh.vert shadow.vert fullscreen.vert opaque.frag glass.frag sky.frag skylut.frag post.frag exposure.comp ssao.frag rsm.vert rsm.frag gi.frag taa.frag strand.vert strand.frag lampshadow.vert masked.frag shadowmasked.vert refl.vert refl.frag bloomdown.frag bloomup.frag giblur.frag water.vert water.frag drop.vert drop.frag)
set(D3_SPV_HEADERS)
foreach(SH ${D3_SHADERS})
  string(REPLACE "." "_" VAR ${SH})
  set(OUT ${D3_SPV_DIR}/${VAR}.h)
  add_custom_command(
    OUTPUT ${OUT}
    COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -I${D3_SHADER_DIR} --vn ${VAR} -o ${OUT} ${D3_SHADER_DIR}/${SH}
    DEPENDS ${D3_SHADER_DIR}/${SH} ${D3_SHADER_INCLUDES}
    COMMENT "SPIR-V ${SH}"
    VERBATIM)
  list(APPEND D3_SPV_HEADERS ${OUT})
endforeach()
# Ray tracing shaders (optional at runtime): SPIR-V 1.4, needs VK_KHR_spirv_1_4 on a 1.1 device.
set(D3_RT_SHADERS rt_shadow.rgen rt_trans.rgen rt.rmiss rt_shadow.rmiss rt.rchit rt_shadow_query.comp rt_trans_query.comp)
foreach(SH ${D3_RT_SHADERS})
  string(REPLACE "." "_" VAR ${SH})
  set(OUT ${D3_SPV_DIR}/${VAR}.h)
  add_custom_command(
    OUTPUT ${OUT}
    COMMAND ${GLSLANG_VALIDATOR} -V --target-env spirv1.4 -I${D3_SHADER_DIR} --vn ${VAR} -o ${OUT} ${D3_SHADER_DIR}/${SH}
    DEPENDS ${D3_SHADER_DIR}/${SH} ${D3_SHADER_INCLUDES}
    COMMENT "SPIR-V 1.4 ${SH}"
    VERBATIM)
  list(APPEND D3_SPV_HEADERS ${OUT})
endforeach()
add_custom_target(d3_shaders DEPENDS ${D3_SPV_HEADERS})

# ---- Third party --------------------------------------------------------------
add_library(imgui STATIC
  third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp
  third_party/imgui/imgui_widgets.cpp third_party/imgui/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui PUBLIC third_party/imgui)
target_link_libraries(imgui PUBLIC ${D3_VULKAN_LIBS})

# ---- Engine -------------------------------------------------------------------
add_library(d3core INTERFACE)
target_include_directories(d3core INTERFACE d3core/include)

add_library(d3physics STATIC d3physics/src/water.cpp)
target_include_directories(d3physics PUBLIC d3physics/include)
target_link_libraries(d3physics PUBLIC d3core)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(d3physics PRIVATE -Wall -Wextra)
endif()

add_library(d3graphics STATIC
  d3graphics/src/vk_context.cpp d3graphics/src/renderer.cpp d3graphics/src/scene.cpp
  d3graphics/src/swapchain.cpp d3graphics/src/vma_impl.cpp)
add_dependencies(d3graphics d3_shaders)
target_include_directories(d3graphics PUBLIC d3graphics/include third_party/vma PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(d3graphics PUBLIC d3core ${D3_VULKAN_LIBS})
if(ANDROID)
  target_link_libraries(d3graphics PUBLIC log)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(d3graphics PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

# ---- d3graphics2d: 2D light transport (CPU reference + Vulkan compute) ---------------
add_library(d3graphics2d STATIC d3graphics2d/src/optics.cpp)
target_include_directories(d3graphics2d PUBLIC d3graphics2d/include PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(d3graphics2d PUBLIC d3core)
if(MSVC)
  target_compile_options(d3graphics2d PRIVATE /W4 /wd4324)
endif()

# ---- Showcase -----------------------------------------------------------------
# Models register themselves through static objects, so the showcase is an OBJECT
# library: every model object file is linked even though nothing references it.
file(GLOB D3_MODEL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/apps/showcase/models/*.cpp)
add_library(showcase_core OBJECT apps/showcase/showcase.cpp apps/showcase/room.cpp ${D3_MODEL_SOURCES})
target_include_directories(showcase_core PUBLIC apps/showcase)
target_link_libraries(showcase_core PUBLIC d3graphics d3physics imgui)

if(ANDROID)
  add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
  target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)
  add_library(d3showcase SHARED apps/showcase/android/app/src/main/cpp/android_main.cpp)
  target_link_libraries(d3showcase PRIVATE showcase_core native_app_glue android log)
  set_target_properties(d3showcase PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
elseif(D3_BUILD_DESKTOP)
  add_executable(d3_showcase apps/showcase/desktop/main.cpp)
  target_include_directories(d3_showcase PRIVATE third_party/stb)
  target_link_libraries(d3_showcase PRIVATE showcase_core)
  find_package(glfw3 QUIET)
  if(glfw3_FOUND)
    target_link_libraries(d3_showcase PRIVATE glfw)
  else()
    target_compile_definitions(d3_showcase PRIVATE D3_HEADLESS_ONLY)
  endif()
endif()

if(D3_BUILD_TESTS AND NOT ANDROID)
  enable_testing()
  add_executable(d3_tests tests/test_core.cpp)
  target_link_libraries(d3_tests PRIVATE d3core)
  add_test(NAME core COMMAND d3_tests)
  add_executable(d3_water_tests tests/test_water.cpp)
  target_link_libraries(d3_water_tests PRIVATE d3physics)
  add_test(NAME water COMMAND d3_water_tests)
  add_executable(test_g2d tests/test_g2d_optics.cpp)
  target_link_libraries(test_g2d PRIVATE d3graphics2d)
  add_test(NAME g2d COMMAND test_g2d)
endif()
