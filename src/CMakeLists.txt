add_library(reader_emulator_foundation STATIC
    credential/credential.cpp
    logging/packet_logger.cpp
    serial/bounded_byte_queue.cpp
    serial/packet_write_queue.cpp
    serial/serial_settings_validation.cpp
)

target_include_directories(reader_emulator_foundation
    PUBLIC
        ${PROJECT_SOURCE_DIR}/src
)

target_compile_features(reader_emulator_foundation PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(reader_emulator_foundation PRIVATE /W4 /permissive-)
else()
    target_compile_options(reader_emulator_foundation PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(READER_EMULATOR_HAVE_LIBOSDP)
    add_library(reader_emulator_osdp STATIC
        osdp/libosdp_peripheral.cpp
        osdp/libosdp_peripheral.hpp
    )

    target_include_directories(reader_emulator_osdp
        PUBLIC
            ${PROJECT_SOURCE_DIR}/src
    )

    target_link_libraries(reader_emulator_osdp
        PUBLIC
            reader_emulator_foundation
        PRIVATE
            ${READER_EMULATOR_LIBOSDP_TARGET}
    )

    target_compile_features(reader_emulator_osdp PUBLIC cxx_std_20)

    if(MSVC)
        target_compile_options(reader_emulator_osdp PRIVATE /W4 /permissive-)
        if(TARGET libosdp::osdpstatic)
            # LibOSDP 3.2.6's Windows export header does not honor the
            # OSDP_STATIC_DEFINE attached to its static target. Prevent its
            # declarations from becoming dllimport references in this adapter.
            target_compile_definitions(reader_emulator_osdp PRIVATE BUILDING_API)
        endif()
    else()
        target_compile_options(reader_emulator_osdp PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(READER_EMULATOR_HAVE_QT AND READER_EMULATOR_HAVE_LIBOSDP)
    add_executable(osdp-reader-emulator WIN32
        app/main.cpp
        emulator/protocol_worker.cpp
        emulator/protocol_worker.hpp
        serial/qt_serial_port_transport.cpp
        serial/qt_serial_port_transport.hpp
        ui/main_window.cpp
        ui/main_window_serial.cpp
        ui/main_window.hpp
    )

    set_target_properties(osdp-reader-emulator PROPERTIES
        AUTOMOC ON
        AUTOUIC ON
        AUTORCC ON
    )

    target_link_libraries(osdp-reader-emulator
        PRIVATE
            reader_emulator_osdp
            Qt6::Core
            Qt6::Widgets
            Qt6::SerialPort
    )

    target_compile_features(osdp-reader-emulator PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(osdp-reader-emulator PRIVATE /W4 /permissive-)
    else()
        target_compile_options(osdp-reader-emulator PRIVATE -Wall -Wextra -Wpedantic)
    endif()
elseif(READER_EMULATOR_HAVE_QT)
    message(WARNING
        "Qt was found, but the desktop target also requires LibOSDP 3.2.6."
    )
endif()
