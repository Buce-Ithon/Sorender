# [BRANCH] :: Exported from the Box2D "main" branch (v3.3.0, commit 4f5245d). The library itself is
#             self-contained: src/*.c, src/*.h, src/*.inl and include/box2d/*.h. The samples, tests and
#             benchmarks in the upstream repository are not exported.
# [TO_USE] :: add_subdirectory(box2d-3.3.0), then link box2d::box2d

## <lib> : box2d (C17)
add_library(box2d STATIC
    src/aabb.c
    src/arena_allocator.c
    src/bitset.c
    src/body.c
    src/broad_phase.c
    src/chain_builder.c
    src/constraint_graph.c
    src/contact_solver_w4.c
    src/contact_solver_w8.c
    src/contact_solver.c
    src/contact.c
    src/core.c
    src/distance_joint.c
    src/distance.c
    src/dynamic_tree.c
    src/geometry.c
    src/hull.c
    src/id_pool.c
    src/island.c
    src/joint.c
    src/manifold.c
    src/math_functions.c
    src/motion_lock_joint.c
    src/motor_joint.c
    src/mover_joint.c
    src/mover.c
    src/physics_world.c
    src/pogo_joint.c
    src/prismatic_joint.c
    src/recording.c
    src/replay.c
    src/revolute_joint.c
    src/scheduler.c
    src/sensor.c
    src/shape.c
    src/simd.c
    src/snapshot.c
    src/solver_set.c
    src/solver.c
    src/table.c
    src/task.c
    src/timer.c
    src/types.c
    src/weld_joint.c
    src/wheel_joint.c
)

# alias : let box2d::box2d target is available
add_library(box2d::box2d ALIAS box2d)

target_include_directories(box2d
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

set_target_properties(box2d PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS YES
)

# 与上游一致：关闭浮点收缩，保证不同平台的结果一致
if (NOT MSVC)
    target_compile_options(box2d PRIVATE -ffp-contract=off)
endif()

# 上游的 src/CMakeLists.txt 中，Unix 平台需要链接数学库
if (UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    target_link_libraries(box2d PUBLIC m)
endif()
