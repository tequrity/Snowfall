# The Linux overlay snow engine (desktops without the Snowfall KWin effect): static library snowfalllinux.
# Optional pieces: LayerShellQt (native Wayland surfaces), xcb (X11 window properties and compositor check),
# wayland-client (asks the compositor for wlr-layer-shell before Qt starts). Without them the engine still builds.
find_package(LayerShellQt QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SNOWFALL_OVERLAY_XCB QUIET IMPORTED_TARGET xcb)
    pkg_check_modules(SNOWFALL_WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
endif()

add_library(snowfalllinux STATIC desktopmodel.cpp glrenderer.cpp surface.cpp x11surface.cpp layershellsurface.cpp engine.cpp)
target_include_directories(snowfalllinux PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${CMAKE_SOURCE_DIR}/src/effect)
target_link_libraries(snowfalllinux PUBLIC snowfallcore Qt6::Gui)

if(LayerShellQt_FOUND)
    target_link_libraries(snowfalllinux PRIVATE LayerShellQt::Interface)
    target_compile_definitions(snowfalllinux PRIVATE SNOWFALL_HAVE_LAYERSHELL)
    message(STATUS "Snowfall overlay: LayerShellQt found, native Wayland surfaces enabled")
else()
    message(STATUS "Snowfall overlay: LayerShellQt not found, only X11/XWayland surfaces")
endif()
if(SNOWFALL_OVERLAY_XCB_FOUND)
    target_link_libraries(snowfalllinux PRIVATE PkgConfig::SNOWFALL_OVERLAY_XCB)
    target_compile_definitions(snowfalllinux PRIVATE SNOWFALL_HAVE_XCB)
endif()
if(SNOWFALL_WAYLAND_CLIENT_FOUND)
    target_link_libraries(snowfalllinux PRIVATE PkgConfig::SNOWFALL_WAYLAND_CLIENT)
    target_compile_definitions(snowfalllinux PRIVATE SNOWFALL_HAVE_WAYLAND_CLIENT)
endif()

# Window sources: the real ones when src/linux/sources exists, else a stand-in that only knows the screens.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sources/CMakeLists.txt)
    if(NOT TARGET snowfallsources)
        add_subdirectory(sources)
    endif()
    target_link_libraries(snowfalllinux PUBLIC snowfallsources)
else()
    target_sources(snowfalllinux PRIVATE nullsource.cpp)
endif()
