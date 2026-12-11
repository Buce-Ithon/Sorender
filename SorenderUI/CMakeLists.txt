# 控制面板库：基于 ImGui（docking + 多视口）的参数面板。依赖 SorenderParams 与 vendor 中的 ImGui 后端
add_library(SorenderUI STATIC)
add_library(SorenderUI::SorenderUI ALIAS SorenderUI)

target_sources(SorenderUI
    PRIVATE
        src/UIWindow.cpp
        src/Widgets.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/SorenderUI/UIWindow.h
            include/SorenderUI/Widgets.h
)

target_compile_features(SorenderUI PUBLIC cxx_std_20)
target_link_libraries(SorenderUI PUBLIC SorenderParams::SorenderParams vendor)
