# 对象库：图形对象的数据、几何操作、合并组、选择、参数绑定与文本保存。
# 不依赖 GL 与 ImGui，可以在没有窗口的环境中测试
add_library(SorenderObject STATIC)
add_library(SorenderObject::SorenderObject ALIAS SorenderObject)

target_sources(SorenderObject
    PRIVATE
        src/Scene.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/SorenderObject/Bounds.h
            include/SorenderObject/Object.h
            include/SorenderObject/ObjectRegistry.h
            include/SorenderObject/PlayerObject.h
            include/SorenderObject/RectObject.h
            include/SorenderObject/Scene.h
            include/SorenderObject/Selection.h
)

target_compile_features(SorenderObject PUBLIC cxx_std_20)
target_link_libraries(SorenderObject PUBLIC SorenderParams::SorenderParams)
