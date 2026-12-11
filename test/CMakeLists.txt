add_executable(test_1)
target_sources(test_1 PRIVATE test_1.cpp)
target_link_libraries(test_1 PRIVATE Sorender::Sorender)
add_test(NAME test_1 COMMAND $<TARGET_FILE:test_1>)

# 暂无断言的示例程序（ImGui 演示与空的 app 占位），暂不参与构建与测试
# add_executable(test_1)
# target_sources(test_1 PRIVATE test_1.cpp)
# target_link_libraries(test_1 PRIVATE vendor)
# add_test(NAME test_1 COMMAND $<TARGET_FILE:test_1>)
#
add_executable(test_2)
target_sources(test_2 PRIVATE test_2.cpp)
target_link_libraries(test_2 PRIVATE Sorender::Sorender)
add_test(NAME test_2 COMMAND $<TARGET_FILE:test_2>)

add_executable(test_3)
target_sources(test_3 PRIVATE test_3.cpp)
target_link_libraries(test_3 PRIVATE Sorender::Sorender)
add_test(NAME test_3 COMMAND $<TARGET_FILE:test_3>)

add_executable(test_4)
target_sources(test_4 PRIVATE test_4.cpp)
target_link_libraries(test_4 PRIVATE Sorender::Sorender)
add_test(NAME test_4 COMMAND $<TARGET_FILE:test_4>)

add_executable(test_5)
target_sources(test_5 PRIVATE test_5.cpp)
target_link_libraries(test_5 PRIVATE Sorender::Sorender)
add_test(NAME test_5 COMMAND $<TARGET_FILE:test_5>)

add_executable(test_6)
target_sources(test_6 PRIVATE test_6.cpp)
target_link_libraries(test_6 PRIVATE Sorender::Sorender)
add_test(NAME test_6 COMMAND $<TARGET_FILE:test_6>)

add_executable(test_7)
target_sources(test_7 PRIVATE test_7.cpp)
target_link_libraries(test_7 PRIVATE Sorender::Sorender)
add_test(NAME test_7 COMMAND $<TARGET_FILE:test_7>)

add_executable(test_8)
target_sources(test_8 PRIVATE test_8.cpp)
target_link_libraries(test_8 PRIVATE Sorender::Sorender)
add_test(NAME test_8 COMMAND $<TARGET_FILE:test_8>)

add_executable(test_9)
target_sources(test_9 PRIVATE test_9.cpp)
target_link_libraries(test_9 PRIVATE Sorender::Sorender)
add_test(NAME test_9 COMMAND $<TARGET_FILE:test_9>)

add_executable(test_10)
target_sources(test_10 PRIVATE test_10.cpp)
target_link_libraries(test_10 PRIVATE Sorender::Sorender)
add_test(NAME test_10 COMMAND $<TARGET_FILE:test_10>)

add_executable(test_11)
target_sources(test_11 PRIVATE test_11.cpp)
target_link_libraries(test_11 PRIVATE Sorender::Sorender)
add_test(NAME test_11 COMMAND $<TARGET_FILE:test_11>)

add_executable(test_12)
target_sources(test_12 PRIVATE test_12.cpp)
target_link_libraries(test_12 PRIVATE Sorender::Sorender)
add_test(NAME test_12 COMMAND $<TARGET_FILE:test_12>)

add_executable(test_13)
target_sources(test_13 PRIVATE test_13.cpp)
target_link_libraries(test_13 PRIVATE SorenderParams::SorenderParams)
add_test(NAME test_13 COMMAND $<TARGET_FILE:test_13>)

add_executable(test_14)
target_sources(test_14 PRIVATE test_14.cpp)
target_link_libraries(test_14 PRIVATE SorenderParams::SorenderParams Sorender::Sorender)
add_test(NAME test_14 COMMAND $<TARGET_FILE:test_14>)

add_executable(test_15)
target_sources(test_15 PRIVATE test_15.cpp)
target_link_libraries(test_15 PRIVATE SorenderParams::SorenderParams)
add_test(NAME test_15 COMMAND $<TARGET_FILE:test_15>)

add_executable(test_16)
target_sources(test_16 PRIVATE test_16.cpp)
target_link_libraries(test_16 PRIVATE SorenderUI::SorenderUI Sorender::Sorender SorenderParams::SorenderParams)
add_test(NAME test_16 COMMAND $<TARGET_FILE:test_16>)

add_executable(test_17)
target_sources(test_17 PRIVATE test_17.cpp)
target_link_libraries(test_17 PRIVATE Sorender::Sorender)
add_test(NAME test_17 COMMAND $<TARGET_FILE:test_17>)

add_executable(test_18)
target_sources(test_18 PRIVATE test_18.cpp)
target_link_libraries(test_18 PRIVATE SorenderObject::SorenderObject)
add_test(NAME test_18 COMMAND $<TARGET_FILE:test_18>)

add_executable(test_19)
target_sources(test_19 PRIVATE test_19.cpp)
target_link_libraries(test_19 PRIVATE box2d::box2d)
add_test(NAME test_19 COMMAND $<TARGET_FILE:test_19>)

add_executable(test_20)
target_sources(test_20 PRIVATE test_20.cpp)
target_link_libraries(test_20 PRIVATE Sorender::Sorender)
add_test(NAME test_20 COMMAND $<TARGET_FILE:test_20>)
