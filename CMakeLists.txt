cmake_minimum_required(VERSION 3.10)
project(LightmeterAddon CXX C)

add_library(lightmeter_core STATIC
    "disp_panel.cpp"
    "disp_panel.h"
    "gfx_fb.cpp"
    "gfx_fb.h"
    "input_handler.cpp"
    "input_handler.h"
    "light_meter.cpp"
    "light_meter.h"
    "top_frame.cpp"
    "top_frame.h"
)
target_include_directories(lightmeter_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_property(TARGET lightmeter_core PROPERTY CXX_STANDARD 17)

add_executable(LightmeterCLI "lightmeter_cli.cpp" "light_meter.cpp" "light_meter.h")
set_property(TARGET LightmeterCLI PROPERTY CXX_STANDARD 11)

if (WIN32)
    add_executable(LightmeterAddon "main_app.cpp")
    target_link_libraries(LightmeterAddon PRIVATE lightmeter_core user32 gdi32)
    if (CMAKE_VERSION VERSION_GREATER 3.12)
        set_property(TARGET LightmeterAddon PROPERTY CXX_STANDARD 17)
    endif()
    set_target_properties(LightmeterAddon PROPERTIES WIN32_EXECUTABLE TRUE)
    if (MSVC)
        target_link_options(LightmeterAddon PRIVATE /ENTRY:mainCRTStartup)
    endif()
endif()

foreach(_target IN ITEMS lightmeter_core LightmeterCLI)
    if (MSVC)
        target_compile_options(${_target} PRIVATE /W4 $<$<CONFIG:Release>:/O2>)
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${_target} PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O2>)
    endif()
endforeach()

if (WIN32)
    if (MSVC)
        target_compile_options(LightmeterAddon PRIVATE /W4 $<$<CONFIG:Release>:/O2>)
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(LightmeterAddon PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O2>)
    endif()
endif()

include(CTest)
if (BUILD_TESTING)
    add_executable(LightmeterTests "tests/lightmeter_tests.cpp")
    target_link_libraries(LightmeterTests PRIVATE lightmeter_core)
    set_property(TARGET LightmeterTests PROPERTY CXX_STANDARD 17)
    if (MSVC)
        target_compile_options(LightmeterTests PRIVATE /W4)
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(LightmeterTests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME LightmeterTests COMMAND LightmeterTests)
endif()
