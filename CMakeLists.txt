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
    "reciprocity.cpp"
    "reciprocity.h"
    "sensor.h"
    "stop_tables.h"
    "top_frame.cpp"
    "top_frame.h"
)
target_include_directories(lightmeter_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_property(TARGET lightmeter_core PROPERTY CXX_STANDARD 17)

add_executable(LightmeterCLI "lightmeter_cli.cpp" "light_meter.cpp" "light_meter.h"
    "reciprocity.cpp" "reciprocity.h" "stop_tables.h")
set_property(TARGET LightmeterCLI PROPERTY CXX_STANDARD 11)

if (WIN32)
    # sim_sensor makes readings up, so it stays out of lightmeter_core.
    add_executable(LightmeterAddon "main_app.cpp" "sim_sensor.cpp" "sim_sensor.h")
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
    add_executable(LightmeterTests "tests/lightmeter_tests.cpp" "sim_sensor.cpp" "sim_sensor.h")
    target_link_libraries(LightmeterTests PRIVATE lightmeter_core)
    set_property(TARGET LightmeterTests PROPERTY CXX_STANDARD 17)
    if (MSVC)
        target_compile_options(LightmeterTests PRIVATE /W4)
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(LightmeterTests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME LightmeterTests COMMAND LightmeterTests)
    # 1/8192 s: too short for a fixed four decimals.
    add_test(NAME LightmeterCLIShortShutter COMMAND LightmeterCLI --ev 19 --aperture 8 --json)
    set_tests_properties(LightmeterCLIShortShutter PROPERTIES
        PASS_REGULAR_EXPRESSION "\"shutter_seconds\":0\\.000122")
    # +1 at EV 12, f/8 (1/64 s): 1/32 s for more light, 1/128 s for less.
    add_test(NAME LightmeterCLICompensationMore COMMAND LightmeterCLI --ev 12 --aperture 8 --compensation 1 --json)
    set_tests_properties(LightmeterCLICompensationMore PROPERTIES
        PASS_REGULAR_EXPRESSION "\"shutter_seconds\":0\\.03125}")
    add_test(NAME LightmeterCLICompensationLess COMMAND LightmeterCLI --ev 12 --aperture 8 --compensation 1 --compensation-means less --json)
    set_tests_properties(LightmeterCLICompensationLess PROPERTIES
        PASS_REGULAR_EXPRESSION "\"shutter_seconds\":0\\.0078125}")
    # The nearest marked stop: of the shutter, of the aperture, and past the end of the scale.
    add_test(NAME LightmeterCLIMarkedShutter COMMAND LightmeterCLI --ev 12 --aperture 8)
    set_tests_properties(LightmeterCLIMarkedShutter PROPERTIES
        PASS_REGULAR_EXPRESSION "Shutter: 1/64 s.*Nearest marked shutter: 1/60s \\(\\+0\\.09 stops\\)")
    add_test(NAME LightmeterCLIMarkedAperture COMMAND LightmeterCLI --ev 11 --shutter 1/60s --json)
    set_tests_properties(LightmeterCLIMarkedAperture PROPERTIES
        PASS_REGULAR_EXPRESSION "\"nearest_marked_aperture\":\"5\\.6\",\"marked_error_stops\":0\\.122")
    add_test(NAME LightmeterCLIMarkedOffScale COMMAND LightmeterCLI --ev 20 --aperture 8)
    set_tests_properties(LightmeterCLIMarkedOffScale PROPERTIES
        PASS_REGULAR_EXPRESSION "Nearest marked shutter: 1/8000s \\(\\+1\\.03 stops\\)")
    # Reciprocity. EV 0 at f/4 is 16 s: 16^1.31 = 37.8 s.
    add_test(NAME LightmeterCLIFilm COMMAND LightmeterCLI --ev 0 --aperture 4 --film hp5)
    set_tests_properties(LightmeterCLIFilm PROPERTIES
        PASS_REGULAR_EXPRESSION "Metered time:   16 s.*Corrected time: 38 s \\(\\+1\\.24 stops\\)")
    add_test(NAME LightmeterCLIFilmShort COMMAND LightmeterCLI --ev 12 --aperture 8 --film hp5)
    set_tests_properties(LightmeterCLIFilmShort PROPERTIES
        PASS_REGULAR_EXPRESSION "Corrected time: 1/64 s \\(no correction needed\\)")
    # Between 1/2 s and 1 s there is no 1/N: 0.75 s, and 0.5 s corrected to 0.81 s.
    add_test(NAME LightmeterCLIShutterNoFraction COMMAND LightmeterCLI --ev 5 --shutter 0.75)
    set_tests_properties(LightmeterCLIShutterNoFraction PROPERTIES
        PASS_REGULAR_EXPRESSION "Shutter: 0\\.75 s \\(")
    add_test(NAME LightmeterCLIFilmNoFraction COMMAND LightmeterCLI --ev 5 --shutter 0.5 --film trix)
    set_tests_properties(LightmeterCLIFilmNoFraction PROPERTIES
        PASS_REGULAR_EXPRESSION "Metered time:   1/2 s.*Corrected time: 0\\.81 s \\(\\+0\\.70 stops\\)")
    add_test(NAME LightmeterCLICustomExponent COMMAND LightmeterCLI --ev 0 --aperture 4 --reciprocity-exponent 1.5 --json)
    set_tests_properties(LightmeterCLICustomExponent PROPERTIES
        PASS_REGULAR_EXPRESSION "\"shutter_seconds\":16,\"reciprocity_exponent\":1\\.5,\"corrected_shutter_seconds\":64,\"reciprocity_stops\":2\\.0000}")
    add_test(NAME LightmeterCLIFilmPastData COMMAND LightmeterCLI --ev 0 --shutter 4m --film trix --json)
    set_tests_properties(LightmeterCLIFilmPastData PROPERTIES
        PASS_REGULAR_EXPRESSION "\"film\":\"trix\",\"corrected_shutter_seconds\":null,\"reciprocity_stops\":null}")
    # Without a film the output ends where it always did.
    add_test(NAME LightmeterCLINoFilm COMMAND LightmeterCLI --ev 0 --aperture 4 --json)
    set_tests_properties(LightmeterCLINoFilm PROPERTIES
        PASS_REGULAR_EXPRESSION "\"shutter_seconds\":16}")
    add_test(NAME LightmeterCLIUnknownFilm COMMAND LightmeterCLI --ev 0 --film nope)
    set_tests_properties(LightmeterCLIUnknownFilm PROPERTIES PASS_REGULAR_EXPRESSION "Error: unknown film: nope")
    add_test(NAME LightmeterCLIBadExponent COMMAND LightmeterCLI --ev 0 --reciprocity-exponent 0.9)
    set_tests_properties(LightmeterCLIBadExponent PROPERTIES PASS_REGULAR_EXPRESSION "Error: .* must be from 1 to 3")
    add_test(NAME LightmeterCLIFilmAndExponent COMMAND LightmeterCLI --ev 0 --film hp5 --reciprocity-exponent 1.3)
    set_tests_properties(LightmeterCLIFilmAndExponent PROPERTIES PASS_REGULAR_EXPRESSION "Error: provide only one of")
endif()
