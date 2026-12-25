configure_file(metadata.json.in ${CMAKE_CURRENT_BINARY_DIR}/metadata.json @ONLY)

# The effect itself, versioned: a new file name per version lets KWin pick up new code without a re-login.
add_library(snowfall-effect MODULE impl.cpp snowfalleffect.cpp renderer.cpp)
set_target_properties(snowfall-effect PROPERTIES
    OUTPUT_NAME "snowfall-effect-${SNOWFALL_VERSION}"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins/kwin/effects/snowfall)
# Bind the library's own symbols to itself so two versions loaded in one KWin never mix.
target_link_options(snowfall-effect PRIVATE "-Wl,-Bsymbolic")
target_link_libraries(snowfall-effect PRIVATE snowfallcore KWin::kwin Qt6::DBus)
install(TARGETS snowfall-effect LIBRARY DESTINATION ${KDE_INSTALL_QTPLUGINDIR}/kwin/effects/snowfall)

# The tiny loader KWin loads (kwin/effects/plugins/snowfall.so).
kcoreaddons_add_plugin(snowfall INSTALL_NAMESPACE "kwin/effects/plugins" SOURCES loader.cpp)
set_target_properties(snowfall PROPERTIES PREFIX "")
target_include_directories(snowfall PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(snowfall PRIVATE KWin::kwin ${CMAKE_DL_LIBS})
# Build tree layout matches the install layout so a nested KWin can load it via QT_PLUGIN_PATH=build/plugins.
set_target_properties(snowfall PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins/kwin/effects/plugins)
