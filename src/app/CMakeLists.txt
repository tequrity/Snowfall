# Translations: translations/snowfall_<lang>.ts compiled to .qm and built into the program together with Qt's own
# translation for the language (standard buttons and dialogs). Update the .ts files: ./snowfall.sh translations
function(snowfall_add_translations target)
    qt_add_lrelease(${target} TS_FILES ${CMAKE_SOURCE_DIR}/translations/snowfall_uk.ts QM_FILES_OUTPUT_VARIABLE qm)
    set(qtqm "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}/qtbase_uk.qm")
    if(EXISTS "${qtqm}")
        configure_file("${qtqm}" "${CMAKE_CURRENT_BINARY_DIR}/qtbase_uk.qm" COPYONLY)
        list(APPEND qm "${CMAKE_CURRENT_BINARY_DIR}/qtbase_uk.qm")
    else()
        message(WARNING "qtbase_uk.qm not found in ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}: Qt's standard buttons stay English")
    endif()
    qt_add_resources(${target} snowfall_i18n PREFIX /i18n BASE ${CMAKE_CURRENT_BINARY_DIR} FILES ${qm})
endfunction()

# Release signature check (Ed25519 via the vendored Monocypher): small and Qt-Core-only, so the test helper of
# tests/package/sign-roundtrip.sh can use it without the UI.
add_library(snowfallsig STATIC releasesignature.cpp)
target_include_directories(snowfallsig PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(snowfallsig PUBLIC Qt6::Core PRIVATE monocypher)
if(SNOWFALL_UPDATE_E2E)
    target_compile_definitions(snowfallsig PUBLIC SNOWFALL_UPDATE_E2E)
endif()

if(WIN32)
    # OBJECT, not STATIC: Qt resources (help, icons) in a static library would never be registered.
    add_library(snowfallui OBJECT settingsfile.cpp language.cpp updater.cpp settingswindow.cpp controlchannel.cpp
        trayapp.cpp autostart.cpp help/help.qrc ${CMAKE_SOURCE_DIR}/packaging/windows/icons.qrc)
    target_include_directories(snowfallui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src/windows)
    target_link_libraries(snowfallui PUBLIC snowfallcore snowfallwin snowfallsig Qt6::Widgets Qt6::Network)
    snowfall_add_translations(snowfallui)

    configure_file(${CMAKE_SOURCE_DIR}/packaging/windows/snowfall.rc.in ${CMAKE_CURRENT_BINARY_DIR}/snowfall.rc @ONLY)
    # snowfall.exe: the tray app (no console window)
    add_executable(snowfall-app WIN32 main.cpp ${CMAKE_CURRENT_BINARY_DIR}/snowfall.rc)
    set_target_properties(snowfall-app PROPERTIES OUTPUT_NAME snowfall RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    target_link_libraries(snowfall-app PRIVATE snowfallui)
    # snowfall-cli.exe, shipped as snowfall.com: same program for terminals (cmd/PowerShell pick .com before .exe)
    add_executable(snowfall-cli main.cpp ${CMAKE_CURRENT_BINARY_DIR}/snowfall.rc)
    set_target_properties(snowfall-cli PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    target_compile_definitions(snowfall-cli PRIVATE SNOWFALL_CONSOLE)
    target_link_libraries(snowfall-cli PRIVATE snowfallui)
    return()
endif()

# Linux: the KWin effect over D-Bus on Plasma; elsewhere `snowfall daemon` draws the snow itself (src/linux).
add_library(snowfallui OBJECT effectcontrol.cpp userinstall.cpp settingsfile.cpp language.cpp updater.cpp settingswindow.cpp
    controlchannel.cpp trayapp.cpp autostart.cpp enginechoice.cpp help/help.qrc ${CMAKE_SOURCE_DIR}/packaging/windows/icons.qrc)
if(SNOWFALL_UPDATE_E2E)
    # The hidden `snowfall update-e2e` command and the signing helper of tests/update-e2e.
    target_sources(snowfallui PRIVATE updatee2e.cpp)
    add_executable(snowfall-e2e-sigtool ${CMAKE_SOURCE_DIR}/tests/update-e2e/sigtool.cpp)
    set_target_properties(snowfall-e2e-sigtool PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    target_link_libraries(snowfall-e2e-sigtool PRIVATE monocypher Qt6::Core)
endif()
target_include_directories(snowfallui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(snowfallui PUBLIC snowfallcore snowfalllinux snowfallsig Qt6::Widgets Qt6::DBus Qt6::Network KF6::ConfigCore)
snowfall_add_translations(snowfallui)

add_executable(snowfall-app main.cpp)
set_target_properties(snowfall-app PROPERTIES OUTPUT_NAME snowfall RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
target_link_libraries(snowfall-app PRIVATE snowfallui)
install(TARGETS snowfall-app RUNTIME DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES org.tequrity.snowfall.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES ${CMAKE_SOURCE_DIR}/packaging/org.tequrity.snowfall.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)
