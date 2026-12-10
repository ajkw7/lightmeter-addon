cmake_minimum_required(VERSION 3.10)
project(LightmeterAddon CXX C)
add_executable (LightmeterAddon "disp_panel.cpp" "disp_panel.h" "input_handler.cpp" "input_handler.h" "light_meter.cpp" "light_meter.h" "main_app.cpp" "top_frame.cpp" "top_frame.h")
add_executable (LightmeterCLI "lightmeter_cli.cpp" "light_meter.cpp" "light_meter.h")
set_property(TARGET LightmeterCLI PROPERTY CXX_STANDARD 11)
target_include_directories(LightmeterAddon PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/lvgl
    ${CMAKE_CURRENT_SOURCE_DIR}
)
set(LV_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE STRING "" FORCE)
add_subdirectory(lvgl)
target_link_libraries(LightmeterAddon PRIVATE lvgl)
if (MSVC)
  # lvgl's CMakeLists globs in all src/**/*.S files regardless of target
  # architecture/config; lv_blend_helium.S is ARM Helium assembly in GNU
  # syntax, which cl.exe can't assemble (it silently no-ops and leaves the
  # link step with a missing .obj). LV_USE_DRAW_SW_ASM is NONE for this
  # build (see lv_conf.h), so the file is unused - drop it from the target.
  get_target_property(_lvgl_sources lvgl SOURCES)
  list(FILTER _lvgl_sources EXCLUDE REGEX "lv_blend_helium\\.S$")
  set_target_properties(lvgl PROPERTIES SOURCES "${_lvgl_sources}")
  unset(_lvgl_sources)
endif()
if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET LightmeterAddon PROPERTY CXX_STANDARD 20)
endif()

if (MSVC)
  target_compile_options(LightmeterAddon PRIVATE $<$<CONFIG:Release>:/O2>)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(LightmeterAddon PRIVATE $<$<CONFIG:Release>:-O2>)
endif()

if (WIN32)
  # This is a GUI app (LVGL's Windows/GDI driver owns the visible window) -
  # build it as a Windows-subsystem app so a console window doesn't also
  # pop up, while still entering through the plain int main() above.
  set_target_properties(LightmeterAddon PROPERTIES WIN32_EXECUTABLE TRUE)
  if (MSVC)
    target_link_options(LightmeterAddon PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()
