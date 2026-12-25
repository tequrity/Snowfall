# Where the windows are on Linux desktops the KWin effect does not draw: see docs/dev/window-sources.md.
# Used by the overlay engine (src/linux); added either from there or from the top-level CMakeLists, whichever is first.
find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus Network)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SNOWFALL_XCB QUIET IMPORTED_TARGET xcb)
    pkg_check_modules(SNOWFALL_XCB_RANDR QUIET IMPORTED_TARGET xcb-randr)
endif()

add_library(snowfallsources STATIC
    cachedsource.cpp shelljson.cpp detect.cpp nonesource.cpp supervisor.cpp
    swayparse.cpp swaysource.cpp
    hyprparse.cpp hyprsource.cpp
    kwinsource.cpp gnomesource.cpp
    x11model.cpp x11source.cpp)
target_include_directories(snowfallsources PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(snowfallsources PUBLIC snowfallcore Qt6::Core Qt6::Gui Qt6::DBus Qt6::Network)

if(SNOWFALL_XCB_FOUND)
    target_link_libraries(snowfallsources PRIVATE PkgConfig::SNOWFALL_XCB)
    target_compile_definitions(snowfallsources PRIVATE SNOWFALL_HAVE_XCB=1)
    if(SNOWFALL_XCB_RANDR_FOUND)
        target_link_libraries(snowfallsources PRIVATE PkgConfig::SNOWFALL_XCB_RANDR)
        target_compile_definitions(snowfallsources PRIVATE SNOWFALL_HAVE_XCB_RANDR=1)
    else()
        message(STATUS "Snowfall: xcb-randr not found, the X11 window source treats the whole X screen as one monitor")
    endif()
else()
    target_compile_definitions(snowfallsources PRIVATE SNOWFALL_HAVE_XCB=0)
    message(STATUS "Snowfall: xcb not found, the X11 window source is not built")
endif()

# Built in: the KWin script and the GNOME Shell extension (an AppImage installs nothing system-wide).
set(SNOWFALL_GNOME_EXT_UUID "snowfall@tequrity.github.io")
set(SNOWFALL_GNOME_EXT_DIR "${PROJECT_SOURCE_DIR}/gnome-extension/${SNOWFALL_GNOME_EXT_UUID}")
set_source_files_properties(kwin-windows.js PROPERTIES QT_RESOURCE_ALIAS kwin-windows.js)
set_source_files_properties("${SNOWFALL_GNOME_EXT_DIR}/metadata.json" PROPERTIES
    QT_RESOURCE_ALIAS "gnome-extension/${SNOWFALL_GNOME_EXT_UUID}/metadata.json")
set_source_files_properties("${SNOWFALL_GNOME_EXT_DIR}/extension.js" PROPERTIES
    QT_RESOURCE_ALIAS "gnome-extension/${SNOWFALL_GNOME_EXT_UUID}/extension.js")
qt_add_resources(snowfallsources snowfallsources_helpers
    PREFIX /snowfall
    FILES kwin-windows.js "${SNOWFALL_GNOME_EXT_DIR}/metadata.json" "${SNOWFALL_GNOME_EXT_DIR}/extension.js")

if(COMMAND kde_install_dirs OR DEFINED KDE_INSTALL_DATADIR)
    install(FILES kwin-windows.js DESTINATION ${KDE_INSTALL_DATADIR}/snowfall)
else()
    include(GNUInstallDirs)
    install(FILES kwin-windows.js DESTINATION ${CMAKE_INSTALL_DATADIR}/snowfall)
endif()
include(GNUInstallDirs)
install(DIRECTORY "${SNOWFALL_GNOME_EXT_DIR}" DESTINATION ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions)
