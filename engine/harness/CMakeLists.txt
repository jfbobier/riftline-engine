# SPDX-License-Identifier: MIT
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/utf-8 /bigobj /Zc:__cplusplus)
set(source_archive "${CMAKE_CURRENT_SOURCE_DIR}/simulator-src.zip")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source_archive}")
file(SHA256 "${source_archive}" hash)
string(SUBSTRING "${hash}" 0 12 version)
set(sim "${CMAKE_CURRENT_BINARY_DIR}/sim-${version}")
if(NOT EXISTS "${sim}/ready")
  file(ARCHIVE_EXTRACT INPUT "${source_archive}" DESTINATION "${sim}")
  file(WRITE "${sim}/ready" "${hash}")
endif()
add_library(rift-simulator SHARED EXCLUDE_FROM_ALL "${sim}/src/runtime.cpp" "${sim}/src/flicker_detector.cpp")
set_target_properties(rift-simulator PROPERTIES OUTPUT_NAME sim CXX_STANDARD 17)
target_compile_definitions(rift-simulator PRIVATE SIMXR_VERSION_MAJOR=1 SIMXR_VERSION_MINOR=7
  SIMXR_VERSION_PATCH=1 SIMXR_BUILD_ID="692a66d-riftline" WIN32_LEAN_AND_MEAN NOMINMAX
  _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
target_include_directories(rift-simulator PRIVATE "${sim}/include" "${sim}/include/vulkan" "${sim}/src")
target_link_libraries(rift-simulator PRIVATE d3d11 d3d12 dxgi d3dcompiler dwmapi msimg32 uxtheme user32 gdi32
  opengl32 shell32 advapi32 ole32)
add_executable(xr-probe EXCLUDE_FROM_ALL probe.cpp ../brand/riftline.rc)
target_include_directories(xr-probe PRIVATE ../brand)
target_link_libraries(xr-probe PRIVATE Riftline::Engine)
set_target_properties(xr-probe rift-simulator PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
add_custom_target(xr-harness
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../../openxr_loader.dll" "${CMAKE_CURRENT_SOURCE_DIR}/bin/openxr_loader.dll"
  DEPENDS rift-simulator xr-probe)
