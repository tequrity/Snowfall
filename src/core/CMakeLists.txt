add_library(snowfallcore STATIC settings.cpp wind.cpp drift.cpp shake.cpp simulation.cpp)
target_include_directories(snowfallcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(snowfallcore PUBLIC Qt6::Core KF6::ConfigCore)
