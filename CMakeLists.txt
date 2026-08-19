cmake_minimum_required(VERSION 3.21)

project(FATmodbusPool VERSION 1.1.3 LANGUAGES C CXX)

# Displayed application version (file properties, About dialog).
set(APP_VERSION "1.01.03")
set(APP_VERSION_RC "1,1,3,0") # numeric form for the VERSIONINFO resource

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    enable_language(RC) # application icon resource (src/media/app.rc)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

# ---------------------------------------------------------------------------
# Qt (static build expected, e.g. D:/qt-static/install-size)
# ---------------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# ---------------------------------------------------------------------------
# libmodbus (vendored, built statically from source)
# ---------------------------------------------------------------------------
set(LIBMODBUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libmodbus")
set(LIBMODBUS_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libmodbus-config")

set(LIBMODBUS_VERSION_MAJOR 3)
set(LIBMODBUS_VERSION_MINOR 1)
set(LIBMODBUS_VERSION_MICRO 12)
set(LIBMODBUS_VERSION "${LIBMODBUS_VERSION_MAJOR}.${LIBMODBUS_VERSION_MINOR}.${LIBMODBUS_VERSION_MICRO}")

# Generate modbus-version.h from the template shipped with libmodbus.
configure_file(
    "${LIBMODBUS_DIR}/src/modbus-version.h.in"
    "${LIBMODBUS_CONFIG_DIR}/modbus-version.h"
    @ONLY)

add_library(modbus STATIC
    "${LIBMODBUS_DIR}/src/modbus.c"
    "${LIBMODBUS_DIR}/src/modbus-data.c"
    "${LIBMODBUS_DIR}/src/modbus-rtu.c"
    "${LIBMODBUS_DIR}/src/modbus-tcp.c")

target_include_directories(modbus PUBLIC
    "${LIBMODBUS_DIR}/src"
    "${LIBMODBUS_CONFIG_DIR}")

# libmodbus expects config.h to be reachable; provide it via the config dir.
target_compile_definitions(modbus PRIVATE HAVE_CONFIG_H)

if(WIN32)
    target_link_libraries(modbus PUBLIC ws2_32)
    target_compile_definitions(modbus PRIVATE _WIN32_WINNT=0x0601 WINVER=0x0601)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
set(APP_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/model/RegisterEntry.h
    src/model/RegisterTableModel.cpp
    src/model/RegisterTableModel.h
    src/modbus/ModbusClient.cpp
    src/modbus/ModbusClient.h
    src/modbus/PollingWorker.cpp
    src/modbus/PollingWorker.h
    src/config/ConfigSerializer.cpp
    src/config/ConfigSerializer.h
    src/ui/AddRegisterDialog.cpp
    src/ui/AddRegisterDialog.h
    src/ui/ComboBoxDelegate.cpp
    src/ui/ComboBoxDelegate.h
    src/ui/CheckBoxDelegate.cpp
    src/ui/CheckBoxDelegate.h
    src/media/media.qrc)

if(WIN32)
    # Icon + VERSIONINFO (file description, version, copyright).
    configure_file(src/media/app.rc.in "${CMAKE_BINARY_DIR}/app.rc" @ONLY)
    list(APPEND APP_SOURCES "${CMAKE_BINARY_DIR}/app.rc")
endif()

qt_add_executable(FATmodbusPool WIN32 ${APP_SOURCES})

target_include_directories(FATmodbusPool PRIVATE src)
target_compile_definitions(FATmodbusPool PRIVATE APP_VERSION_STR="${APP_VERSION}")

target_link_libraries(FATmodbusPool PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    modbus)

# Enterprise-friendly: put the executable in build/bin
set_target_properties(FATmodbusPool PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Strip debug symbols from release binaries (42 MB -> ~19 MB).
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND MINGW)
    target_link_options(FATmodbusPool PRIVATE -s)

    # Compress the release executable with UPX (~19 MB -> ~7 MB).
    find_program(UPX_EXECUTABLE upx PATHS "C:/Qt/Tools/upx")
    if(UPX_EXECUTABLE)
        add_custom_command(TARGET FATmodbusPool POST_BUILD
            COMMAND "${UPX_EXECUTABLE}" --best -q "$<TARGET_FILE:FATmodbusPool>"
            COMMENT "Compressing FATmodbusPool.exe with UPX")
    else()
        message(WARNING "UPX not found: release executable will not be compressed")
    endif()
endif()

# Console diagnostic tool for Modbus RTU (not part of the GUI app).
add_executable(rtu_test tools/rtu_test.c)
target_link_libraries(rtu_test PRIVATE modbus)
