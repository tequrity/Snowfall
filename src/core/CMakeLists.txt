add_library(snowfallcore STATIC settings.cpp wind.cpp drift.cpp shake.cpp simulation.cpp look.cpp)
target_include_directories(snowfallcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(snowfallcore PUBLIC Qt6::Core)
if(NOT WIN32)
    # kconfigstore.h: snowfallrc, shared by the KWin effect and the app
    target_link_libraries(snowfallcore PUBLIC KF6::ConfigCore)
endif()
