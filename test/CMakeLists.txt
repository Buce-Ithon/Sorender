add_executable(test_1)
target_sources(test_1 PRIVATE test_1.cpp)
target_link_libraries(test_1 PRIVATE Sorender::Sorender)
add_test(NAME test_1 COMMAND $<TARGET_FILE:test_1>)
