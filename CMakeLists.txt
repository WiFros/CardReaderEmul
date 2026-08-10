cmake_minimum_required(VERSION 3.21)

project(
    OsdpReaderEmulator
    VERSION 0.3.0
    DESCRIPTION "Windows OSDP peripheral-device reader emulator"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(READER_EMULATOR_BUILD_GUI "Build the Qt desktop application" ON)
option(READER_EMULATOR_REQUIRE_QT "Fail configuration when Qt is unavailable" OFF)
option(READER_EMULATOR_ENABLE_LIBOSDP "Discover the pinned LibOSDP dependency" ON)
option(READER_EMULATOR_REQUIRE_LIBOSDP
    "Fail configuration when the pinned LibOSDP dependency is unavailable" OFF)

include(CTest)

set(READER_EMULATOR_HAVE_QT OFF)
if(READER_EMULATOR_BUILD_GUI)
    find_package(Qt6 6.4 QUIET COMPONENTS Core Widgets SerialPort)
    if(Qt6_FOUND)
        set(READER_EMULATOR_HAVE_QT ON)
        message(STATUS "Qt ${Qt6_VERSION} found; desktop dependencies available")
    elseif(READER_EMULATOR_REQUIRE_QT)
        message(FATAL_ERROR "Qt 6.4+ (Core, Widgets, SerialPort) is required")
    else()
        message(WARNING
            "Qt 6.4+ was not found. The protocol-independent foundation and "
            "tests will be built, but the desktop target will be skipped."
        )
    endif()
endif()

set(READER_EMULATOR_HAVE_LIBOSDP OFF)
if(READER_EMULATOR_ENABLE_LIBOSDP)
    find_package(LibOSDP 3.2.6 EXACT CONFIG QUIET)
    if(LibOSDP_FOUND)
        if(TARGET libosdp::osdp)
            set(READER_EMULATOR_LIBOSDP_TARGET libosdp::osdp)
        elseif(TARGET libosdp::osdpstatic)
            set(READER_EMULATOR_LIBOSDP_TARGET libosdp::osdpstatic)
        else()
            message(FATAL_ERROR
                "LibOSDP was found but exports neither libosdp::osdp nor "
                "libosdp::osdpstatic"
            )
        endif()
        set(READER_EMULATOR_HAVE_LIBOSDP ON)
        message(STATUS "LibOSDP ${LibOSDP_VERSION} found; PD adapter enabled")
    elseif(READER_EMULATOR_REQUIRE_LIBOSDP)
        message(FATAL_ERROR
            "LibOSDP 3.2.6 is required. Install the pinned dependency or "
            "disable READER_EMULATOR_REQUIRE_LIBOSDP."
        )
    else()
        message(STATUS
            "LibOSDP 3.2.6 not found. The protocol-independent targets will "
            "still build, but the PD adapter and its tests are skipped."
        )
    endif()
endif()

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
