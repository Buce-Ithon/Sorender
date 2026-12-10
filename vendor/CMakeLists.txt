add_subdirectory(SDL)
add_subdirectory(glad)
add_subdirectory(glm)
add_subdirectory(imgui-docking-0.0.1)
add_subdirectory(box2d-3.3.0)
add_subdirectory(stb)

add_library(vendor INTERFACE)
target_link_libraries(vendor INTERFACE SDL3::SDL3 glad glm::glm imgui::core imgui::backend_sdl3 imgui::backend_opengl3 stb::stb box2d::box2d)