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
set(D3_SHADERS mesh.vert shadow.vert fullscreen.vert opaque.frag glass.frag sky.frag skylut.frag post.frag exposure.comp ssao.frag rsm.vert rsm.frag gi.frag taa.frag strand.vert strand.frag lampshadow.vert masked.frag shadowmasked.vert refl.vert refl.frag bloomdown.frag bloomup.frag giblur.frag water.vert water.frag drop.vert drop.frag glass_back.vert glass_back.frag glass_far.frag glass_refract.frag probe.vert probe.frag probe_sky.frag)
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
# The same shader compiled again with a define: opaque.frag -> opaque_flux_frag.
function(d3_shader_variant SH NAME DEFINE)
  string(REPLACE "." "_${NAME}_" VAR ${SH})
  set(OUT ${D3_SPV_DIR}/${VAR}.h)
  add_custom_command(
    OUTPUT ${OUT}
    COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -D${DEFINE} -I${D3_SHADER_DIR} --vn ${VAR} -o ${OUT} ${D3_SHADER_DIR}/${SH}
    DEPENDS ${D3_SHADER_DIR}/${SH} ${D3_SHADER_INCLUDES}
    COMMENT "SPIR-V ${SH} (${DEFINE})"
    VERBATIM)
  set(D3_SPV_HEADERS ${D3_SPV_HEADERS} ${OUT} PARENT_SCOPE)
endfunction()
# Indirect light from a volume (IndirectVolume) instead of the uniform estimate.
foreach(SH opaque.frag strand.frag refl.frag probe.frag)
  d3_shader_variant(${SH} flux D3_FLUX)
endforeach()
# Water that mirrors the cube of the surroundings which the glass uses.
d3_shader_variant(water.frag cube D3_ROOM_MIRROR)
# Colours and weights in 16 bit float (RenderSettings::half, needs shaderFloat16).
foreach(SH opaque.frag taa.frag bloomdown.frag bloomup.frag)
  d3_shader_variant(${SH} half D3_HALF)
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
find_package(Threads REQUIRED)  # pipelines are compiled on one, the water of the showcase has another
target_link_libraries(d3graphics PUBLIC d3core ${D3_VULKAN_LIBS} Threads::Threads)
if(ANDROID)
  target_link_libraries(d3graphics PUBLIC log)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(d3graphics PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

# ---- Flux: indirect light from D3 Physics (optional) ---------------------------------
# Both repositories have a namespace d3, headers d3/core/*.h and targets d3core and d3physics. So its sources are
# compiled here into a library of their own with `d3` renamed, and one file (flux_bridge) speaks plain numbers.
set(D3_FLUX_DIR "" CACHE PATH "Folder of the D3Physics repository; empty: build without Flux")
if(D3_FLUX_DIR)
  if(NOT EXISTS ${D3_FLUX_DIR}/d3physics/include/d3/physics/d3/flux.h)
    message(FATAL_ERROR "D3_FLUX_DIR has no d3physics/include/d3/physics/d3/flux.h: ${D3_FLUX_DIR}")
  endif()
  find_package(Threads REQUIRED)
  file(GLOB D3_FLUX_SOURCES CONFIGURE_DEPENDS ${D3_FLUX_DIR}/d3physics/src/d3/*.cpp ${D3_FLUX_DIR}/d3core/src/*.cpp)
  # Only what a World of fixed shapes and Flux need
  list(FILTER D3_FLUX_SOURCES EXCLUDE REGEX "/(c_api|character|env_|fracture|governor|matter_|ocean|particles|ragdoll|simulation|soft|spray|vehicle|water)[^/]*$")
  add_library(d3flux_physics STATIC ${D3_FLUX_SOURCES} d3flux/flux_bridge.cpp)
  target_compile_definitions(d3flux_physics PRIVATE d3=d3fluxns)
  target_include_directories(d3flux_physics PRIVATE ${D3_FLUX_DIR}/d3physics/include ${D3_FLUX_DIR}/d3core/include)
  target_link_libraries(d3flux_physics PUBLIC Threads::Threads)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(d3flux_physics PRIVATE -ffp-contract=off -fno-fast-math)
  endif()
  add_library(d3flux STATIC d3flux/flux_volume.cpp)
  target_include_directories(d3flux PUBLIC d3flux)
  target_link_libraries(d3flux PUBLIC d3graphics PRIVATE d3flux_physics)
  target_compile_definitions(d3flux PUBLIC D3_HAVE_FLUX)
endif()

# ---- Showcase -----------------------------------------------------------------
# Models register themselves through static objects, so the showcase is an OBJECT
# library: every model object file is linked even though nothing references it.
file(GLOB D3_MODEL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/apps/showcase/models/*.cpp)
add_library(showcase_core OBJECT apps/showcase/showcase.cpp apps/showcase/speedtest.cpp apps/showcase/water_runner.cpp apps/showcase/room.cpp ${D3_MODEL_SOURCES})
target_include_directories(showcase_core PUBLIC apps/showcase)
target_link_libraries(showcase_core PUBLIC d3graphics d3physics imgui)
if(D3_FLUX_DIR)
  target_link_libraries(showcase_core PUBLIC d3flux)
endif()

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
  # Needs a Vulkan device (lavapipe will do) and the validation layer.
  add_executable(d3_runtime_tests tests/test_runtime.cpp)
  target_link_libraries(d3_runtime_tests PRIVATE d3graphics)
  if(D3_FLUX_DIR)
    target_link_libraries(d3_runtime_tests PRIVATE d3flux)
  endif()
  # Four parts for each way to render: together they make every comparison (see the head of the file).
  set(D3_RUNTIME_MODES phone ultra rt)
  if(D3_FLUX_DIR)
    list(APPEND D3_RUNTIME_MODES flux)
  endif()
  foreach(MODE ${D3_RUNTIME_MODES})
    foreach(PART 0 1 2 3)
      add_test(NAME runtime_${MODE}_${PART} COMMAND d3_runtime_tests ${MODE} ${PART} 4)
      set_tests_properties(runtime_${MODE}_${PART} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    endforeach()
  endforeach()
  if(D3_FLUX_DIR)
    add_executable(d3_flux_tests tests/test_flux.cpp)
    target_link_libraries(d3_flux_tests PRIVATE d3flux)
    add_test(NAME flux COMMAND d3_flux_tests)
  endif()
endif()
