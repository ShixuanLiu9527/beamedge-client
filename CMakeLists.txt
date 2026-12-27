cmake_minimum_required(VERSION 3.16)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" BEAMEDGE_VERSION LIMIT_COUNT 1)
string(STRIP "${BEAMEDGE_VERSION}" BEAMEDGE_VERSION)
if(NOT BEAMEDGE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "Invalid project version in VERSION: '${BEAMEDGE_VERSION}'")
endif()
project(beamedge_client VERSION ${BEAMEDGE_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network Test Svg Multimedia)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_THREADS OFF CACHE BOOL "" FORCE)
set(ENABLE_OPENMP OFF CACHE BOOL "" FORCE)
set(DISABLE_FORTRAN ON CACHE BOOL "" FORCE)
add_subdirectory(3rdparty/fftw3 EXCLUDE_FROM_ALL)

add_library(beamedge_client_core STATIC
    core/frame_protocol.cpp
    core/fibonacci.cpp
    core/waveform_buffer.cpp
    core/app_config.cpp
    core/file_logger.cpp
    core/file_hash.cpp
    core/parameter_limits.cpp
    core/audio_calibration.cpp
    core/inference_utils.cpp
    core/update_checker.cpp
    core/server_release_client.h
    core/server_release_client.cpp
    net/control_client.cpp
    net/updater_control_client.h
    net/updater_control_client.cpp
    net/update_client.h
    net/update_client.cpp
    core/file_hash.h
    record/ebf_format.cpp
    record/ebf_reader.cpp
    record/ebf_csv.cpp
    record/scan_format.cpp
    record/scan_reader.cpp
    record/scan_csv.cpp
    record/scan_recording_writer.cpp
    record/recording_naming.cpp
    record/recording_writer.cpp
)
if(MSVC)
    target_include_directories(beamedge_client_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
else()
    # Keep the source root out of angle-bracket include paths: on Windows the
    # root VERSION file would otherwise shadow the standard <version> header.
    target_compile_options(beamedge_client_core PUBLIC
        "-iquote${CMAKE_CURRENT_SOURCE_DIR}")
endif()
target_link_libraries(beamedge_client_core PUBLIC Qt6::Core Qt6::Network)
if(NOT MSVC)
    target_compile_options(beamedge_client_core PRIVATE -Wall -Wextra)
endif()

add_executable(beamedge_client
    app/main.cpp
    ui/main_window.cpp
    ui/audio_playback.h
    ui/audio_playback.cpp
    ui/app_icon.cpp
    ui/i18n.cpp
    ui/dialogs/about_dialog.cpp
    ui/dialogs/server_management_dialog.h
    ui/dialogs/server_management_dialog.cpp
    ui/dialogs/settings_dialog.cpp
    ui/dialogs/time_range_dialog.cpp
    ui/widgets/array_geometry_widget.cpp
    ui/widgets/array_geometry_widget.h
    ui/widgets/waveform_widget.cpp
    ui/widgets/spectrum_widget.cpp
    ui/widgets/hemisphere_widget.cpp
    ui/widgets/inference_bar_widget.cpp
    ui/widgets/panel_card.cpp
    ui/widgets/toggle_switch.cpp
    ui/widgets/watermark.cpp
    ui/theme.cpp
    ui/icons.qrc
)
target_include_directories(beamedge_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/fftw3/api
    ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(beamedge_client PRIVATE beamedge_client_core Qt6::Widgets Qt6::Svg Qt6::Multimedia fftw3)
if(WIN32)
    set(APP_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/ui/icons/app_icon.ico")
    configure_file(app/windows/beamedge_client.rc.in ${CMAKE_CURRENT_BINARY_DIR}/beamedge_client.rc @ONLY)
    target_sources(beamedge_client PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/beamedge_client.rc)
    set_target_properties(beamedge_client PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
if(NOT MSVC)
    target_compile_options(beamedge_client PRIVATE -Wall -Wextra)
endif()

configure_file(docs/client_config.json ${CMAKE_CURRENT_BINARY_DIR}/client_config.json COPYONLY)
configure_file(app/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/app_version.h @ONLY)

include(CTest)
if(BUILD_TESTING)
    add_executable(beamedge_client_tests tests/client_tests.cpp)
    target_link_libraries(beamedge_client_tests PRIVATE beamedge_client_core Qt6::Test)
    if(NOT MSVC)
        target_compile_options(beamedge_client_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME beamedge_client_tests COMMAND beamedge_client_tests)
endif()
