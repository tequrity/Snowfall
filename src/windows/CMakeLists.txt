# The Windows snow engine: overlays, desktop reading, Direct3D renderer (the tray UI lives with the app).
add_library(snowfallwin STATIC desktopmodel.cpp desktopwatcher.cpp d3drenderer.cpp engine.cpp)
target_include_directories(snowfallwin PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src/effect)
target_link_libraries(snowfallwin PUBLIC snowfallcore Qt6::Core PRIVATE d3d11 dxgi dcomp d3dcompiler dwmapi user32)
