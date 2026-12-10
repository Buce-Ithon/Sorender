# [REMARK] :: This library only support for a probject wich SDL3 is existed/installed and properly configured
# as a SDL3::SDL3 target (git submodule a SDL3 sourcecode is recommended, but if you would like try to use
# find_package or FetchContent, it likely also works).
# [TO_USE] :: You could use add_subdirectory(<CURRENT_LIB_DIR_NAME>) to integrate this library into your own project.
# [BRANCH] :: Exported from the ImGui "docking" branch (1.93.1). Provides ImGuiConfigFlags_DockingEnable and
#             ImGuiConfigFlags_ViewportsEnable (multi-viewport support in the SDL3 and OpenGL3 backends).

## <lib> : imgui core
add_library(imgui_core STATIC
    src/core/imgui.cpp
    src/core/imgui_draw.cpp
    src/core/imgui_tables.cpp
    src/core/imgui_widgets.cpp
    src/core/imgui_demo.cpp)
# alias : let imgui::core target is available
add_library(imgui::core ALIAS imgui_core) 
target_include_directories(imgui_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/imgui/core>)
target_compile_features(imgui_core PUBLIC cxx_std_11)

## <lib> : imgui backend sdl3
add_library(imgui_backend_sdl3 STATIC
    src/backend/imgui_impl_sdl3.cpp)
# alias : let imgui::backend_sdl3 target is available
add_library(imgui::backend_sdl3 ALIAS imgui_backend_sdl3) 
if(NOT TARGET SDL3::SDL3)
    message(FATAL_ERROR "imgui::backend_sdl3 needs SDL3::SDL3 defined fist")
endif()
# [REQUIRED] existed SDL3::SDL3 (often is SDL3 sourcecode installed or cloned by git submodule) is required
target_link_libraries(imgui_backend_sdl3 PUBLIC imgui::core SDL3::SDL3) 
target_include_directories(imgui_backend_sdl3 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/imgui/backend>)

## <lib> : imgui backend opengl3
add_library(imgui_backend_opengl3 STATIC
    src/backend/imgui_impl_opengl3.cpp)
# alias : let imgui::backend_opengl3 target is available
add_library(imgui::backend_opengl3 ALIAS imgui_backend_opengl3) 
target_link_libraries(imgui_backend_opengl3 PUBLIC imgui::core)
target_include_directories(imgui_backend_opengl3 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/imgui/backend>)
