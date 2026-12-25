function(snowfall_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE snowfallcore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

snowfall_test(test_drift)
snowfall_test(test_wind)
snowfall_test(test_shake)
snowfall_test(test_settings)
snowfall_test(test_simulation)

# The Windows desktop rules are pure logic: tested on every OS.
if(WIN32)
    add_executable(test_desktopmodel test_desktopmodel.cpp) # desktopmodel.cpp is already in snowfallwin
    target_link_libraries(test_desktopmodel PRIVATE snowfallwin)
else()
    add_executable(test_desktopmodel test_desktopmodel.cpp ${CMAKE_SOURCE_DIR}/src/windows/desktopmodel.cpp)
endif()
target_include_directories(test_desktopmodel PRIVATE ${CMAKE_SOURCE_DIR}/src/windows)
target_link_libraries(test_desktopmodel PRIVATE snowfallcore Qt6::Test)
add_test(NAME test_desktopmodel COMMAND test_desktopmodel)

# CLI <-> running process channel (used on Windows; QLocalSocket works the same everywhere).
add_executable(test_controlchannel test_controlchannel.cpp ${CMAKE_SOURCE_DIR}/src/app/controlchannel.cpp)
target_include_directories(test_controlchannel PRIVATE ${CMAKE_SOURCE_DIR}/src/app ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(test_controlchannel PRIVATE Qt6::Network Qt6::Test)
add_test(NAME test_controlchannel COMMAND test_controlchannel)

if(SNOWFALL_BUILD_APP)
    add_executable(test_settingswindow test_settingswindow.cpp)
    target_link_libraries(test_settingswindow PRIVATE snowfallui Qt6::Test)
    add_test(NAME test_settingswindow COMMAND test_settingswindow)
    if(WIN32)
        # Isolated settings file; no tray process is running for the test's channel name.
        set_tests_properties(test_settingswindow PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;APPDATA=${CMAKE_BINARY_DIR}/test-config;USERNAME=snowfall-test;SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none")
    else()
        # Isolated config dir and a bus without KWin: the window must cope with KWin being absent.
        set_tests_properties(test_settingswindow PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none")
    endif()
endif()

if(SNOWFALL_BUILD_APP)
    # Updates against a local HTTP server, with an isolated settings file and a fixed os-release (Debian 13).
    # Release signatures come from throwaway keys made by the test itself (Monocypher, and openssl when present).
    add_executable(test_updater test_updater.cpp)
    target_link_libraries(test_updater PRIVATE snowfallui monocypher Qt6::Test)
    target_compile_definitions(test_updater PRIVATE SNOWFALL_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
    add_test(NAME test_updater COMMAND test_updater)
    if(WIN32)
        set_tests_properties(test_updater PROPERTIES ENVIRONMENT "APPDATA=${CMAKE_BINARY_DIR}/test-config-updater;USERNAME=snowfall-test;SNOWFALL_OS_RELEASE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/os-release/debian13")
    else()
        set_tests_properties(test_updater PROPERTIES ENVIRONMENT
            "XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config-updater;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;SNOWFALL_OS_RELEASE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/os-release/debian13;APPIMAGE=")
    endif()

    # snowfall.sh's sign_release_sums (openssl) against the program's verifier, with a throwaway key.
    add_executable(sigverify sigverify.cpp)
    target_link_libraries(sigverify PRIVATE snowfallsig)
    find_program(OPENSSL_EXE openssl)
    find_program(BASH_EXE bash)
    if(OPENSSL_EXE AND BASH_EXE AND NOT WIN32)
        add_test(NAME sign_roundtrip COMMAND ${BASH_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/package/sign-roundtrip.sh
            $<TARGET_FILE:sigverify> ${CMAKE_CURRENT_BINARY_DIR}/sign-roundtrip)
    endif()
endif()

if(SNOWFALL_BUILD_APP AND NOT WIN32)
    find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
    add_executable(test_effectcontrol test_effectcontrol.cpp)
    target_link_libraries(test_effectcontrol PRIVATE snowfallui Qt6::Test)
    add_test(NAME test_effectcontrol COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:test_effectcontrol>)
    set_tests_properties(test_effectcontrol PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config-dbus")
endif()
