## <lib> : stb (header-only libraries compiled once through src/)
add_library(stb STATIC src/stb_impl.cpp)
# alias : let stb::stb target is available
add_library(stb::stb ALIAS stb)
target_include_directories(stb PUBLIC include)
