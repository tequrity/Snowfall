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

if(SNOWFALL_BUILD_APP)
    add_executable(test_settingswindow test_settingswindow.cpp)
    target_link_libraries(test_settingswindow PRIVATE snowfallui Qt6::Test)
    add_test(NAME test_settingswindow COMMAND test_settingswindow)
    # Isolated config dir and a bus without KWin: the window must cope with KWin being absent.
    set_tests_properties(test_settingswindow PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")
endif()

if(SNOWFALL_BUILD_APP)
    find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
    add_executable(test_effectcontrol test_effectcontrol.cpp)
    target_link_libraries(test_effectcontrol PRIVATE snowfallui Qt6::Test)
    add_test(NAME test_effectcontrol COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:test_effectcontrol>)
    set_tests_properties(test_effectcontrol PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/test-config-dbus")
endif()
