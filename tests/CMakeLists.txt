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
snowfall_test(test_look)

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
        # Isolated config dir and a bus without KWin: the window must cope with KWin being absent (the KWin effect
        # engine is forced: without KWin the overlay engine would be chosen, tested below).
        set_tests_properties(test_settingswindow PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none;SNOWFALL_ENGINE=kwin-effect")
        # The same window when the overlay daemon draws the snow (none is running for this private runtime dir).
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/test-runtime-overlay)
        add_test(NAME test_settingswindow_overlay COMMAND test_settingswindow)
        set_tests_properties(test_settingswindow_overlay PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config-overlay;XDG_RUNTIME_DIR=${CMAKE_BINARY_DIR}/test-runtime-overlay;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent;SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none;SNOWFALL_ENGINE=overlay")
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

if(NOT WIN32)
    # Linux overlay engine: desktop rules (pure logic) and the engine choice.
    add_executable(test_linuxdesktopmodel test_linuxdesktopmodel.cpp)
    target_link_libraries(test_linuxdesktopmodel PRIVATE snowfalllinux Qt6::Test)
    add_test(NAME test_linuxdesktopmodel COMMAND test_linuxdesktopmodel)
    if(SNOWFALL_BUILD_APP)
        add_executable(test_enginechoice test_enginechoice.cpp)
        target_link_libraries(test_enginechoice PRIVATE snowfallui Qt6::Test)
        add_test(NAME test_enginechoice COMMAND test_enginechoice)
        set_tests_properties(test_enginechoice PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config-engine;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")
    endif()
endif()

# Linux window sources for the overlay engine: parsers and EWMH rules against recorded fixtures, the KWin script and
# the GNOME extension run against mocked shells. Live compositors: tests/sources/*.sh in the dev container.
if(NOT WIN32 AND TARGET snowfallsources)
    find_package(Qt6 REQUIRED COMPONENTS Qml)
    add_executable(test_windowsources sources/test_windowsources.cpp)
    target_link_libraries(test_windowsources PRIVATE snowfallsources Qt6::Qml Qt6::Test)
    target_compile_definitions(test_windowsources PRIVATE
        SNOWFALL_SOURCES_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/sources/fixtures"
        SNOWFALL_GNOME_EXTENSION_JS="${CMAKE_SOURCE_DIR}/gnome-extension/snowfall@tequrity.github.io/extension.js")
    add_test(NAME test_windowsources COMMAND test_windowsources)
    set_tests_properties(test_windowsources PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/test-data-sources;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")

    add_executable(dump-windows sources/dump-windows.cpp)
    target_link_libraries(dump-windows PRIVATE snowfallsources)
endif()

# Physics invariants over many seeded random desktops, and a soak run: a short variant of each in every run; the long
# ones (400 desktops, 30 simulated minutes) only in the "soak" configuration, so package builds that run plain ctest
# stay fast: ctest -C soak -L soak (./snowfall.sh test soak).
add_executable(test_physics physics/test_physics.cpp)
target_include_directories(test_physics PRIVATE physics)
target_link_libraries(test_physics PRIVATE snowfallcore Qt6::Test)
add_test(NAME test_physics COMMAND test_physics)
set_tests_properties(test_physics PROPERTIES TIMEOUT 300)
add_test(NAME test_physics_many CONFIGURATIONS soak COMMAND test_physics randomScenarios)
set_tests_properties(test_physics_many PROPERTIES ENVIRONMENT "SNOWFALL_PHYSICS_SEEDS=400" LABELS soak TIMEOUT 1800)

add_executable(test_soak physics/test_soak.cpp)
target_include_directories(test_soak PRIVATE physics)
target_link_libraries(test_soak PRIVATE snowfallcore Qt6::Test)
add_test(NAME test_soak COMMAND test_soak)
add_test(NAME test_soak_long CONFIGURATIONS soak COMMAND test_soak)
set_tests_properties(test_soak_long PROPERTIES ENVIRONMENT "SNOWFALL_SOAK_MINUTES=30" LABELS soak TIMEOUT 1800)

# Plugin metadata (widget, effect) and the Arch package agree with LICENSE and VERSION.
add_test(NAME metadata COMMAND sh ${CMAKE_SOURCE_DIR}/tests/check-metadata.sh ${CMAKE_SOURCE_DIR})
