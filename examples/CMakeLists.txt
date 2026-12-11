# 示例程序。资源路径通过编译宏传入，直接指向源码目录，修改后可以热重载。

add_executable(example_postprocess)
target_sources(example_postprocess PRIVATE postprocess/main.cpp)
target_link_libraries(example_postprocess PRIVATE Sorender::Sorender)
target_compile_definitions(example_postprocess PRIVATE
    "SORENDER_EXAMPLE_ASSETS=\"${CMAKE_CURRENT_SOURCE_DIR}/postprocess/assets\"")
# 冒烟测试：渲染 120 帧后正常退出（任何 GL 错误都会使程序返回非零）
add_test(NAME example_postprocess COMMAND $<TARGET_FILE:example_postprocess> --frames 120)

add_executable(example_paper)
target_sources(example_paper PRIVATE paper/main.cpp)
target_link_libraries(example_paper PRIVATE Sorender::Sorender SorenderParams::SorenderParams SorenderUI::SorenderUI)
target_compile_definitions(example_paper PRIVATE
    "SORENDER_EXAMPLE_ASSETS=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\"")
add_test(NAME example_paper COMMAND $<TARGET_FILE:example_paper> --frames 120)

add_executable(example_flutedglass)
target_sources(example_flutedglass PRIVATE flutedglass/main.cpp)
target_link_libraries(example_flutedglass PRIVATE Sorender::Sorender SorenderParams::SorenderParams SorenderUI::SorenderUI)
target_compile_definitions(example_flutedglass PRIVATE
    "SORENDER_EXAMPLE_ASSETS=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\"")
add_test(NAME example_flutedglass COMMAND $<TARGET_FILE:example_flutedglass> --frames 120)

add_executable(example_grid)
target_sources(example_grid PRIVATE grid/main.cpp)
target_link_libraries(example_grid PRIVATE Sorender::Sorender SorenderParams::SorenderParams SorenderUI::SorenderUI)
add_test(NAME example_grid COMMAND $<TARGET_FILE:example_grid> --frames 60)

add_executable(example_shape)
target_sources(example_shape PRIVATE shape/main.cpp)
target_link_libraries(example_shape PRIVATE Sorender::Sorender SorenderParams::SorenderParams SorenderObject::SorenderObject SorenderUI::SorenderUI)
add_test(NAME example_shape COMMAND $<TARGET_FILE:example_shape> --frames 60)
