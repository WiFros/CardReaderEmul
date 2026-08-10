add_executable(foundation_tests
    foundation_tests.cpp
)

target_link_libraries(foundation_tests PRIVATE reader_emulator_foundation)
target_compile_features(foundation_tests PRIVATE cxx_std_20)

add_test(NAME foundation_tests COMMAND foundation_tests)

if(READER_EMULATOR_HAVE_LIBOSDP)
    add_executable(libosdp_adapter_tests
        libosdp_adapter_tests.cpp
    )

    target_link_libraries(libosdp_adapter_tests PRIVATE reader_emulator_osdp)
    target_compile_features(libosdp_adapter_tests PRIVATE cxx_std_20)

    add_test(NAME libosdp_adapter_tests COMMAND libosdp_adapter_tests)

    add_executable(libosdp_online_integration_tests
        libosdp_online_integration_tests.cpp
    )

    target_link_libraries(libosdp_online_integration_tests
        PRIVATE
            reader_emulator_osdp
            ${READER_EMULATOR_LIBOSDP_TARGET}
    )
    target_compile_features(libosdp_online_integration_tests PRIVATE cxx_std_20)
    if(MSVC AND TARGET libosdp::osdpstatic)
        # See the matching LibOSDP 3.2.6 static-export workaround in src/.
        target_compile_definitions(
            libosdp_online_integration_tests PRIVATE BUILDING_API
        )
    endif()

    add_test(
        NAME libosdp_online_integration_tests
        COMMAND libosdp_online_integration_tests
    )
endif()

if(TARGET osdp-reader-emulator)
    add_test(
        NAME qt_gui_smoke_test
        COMMAND $<TARGET_FILE:osdp-reader-emulator> --smoke-test
    )
    set_tests_properties(qt_gui_smoke_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 5
    )
endif()
