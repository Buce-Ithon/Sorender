add_library(SorenderParams STATIC)
add_library(SorenderParams::SorenderParams ALIAS SorenderParams)

target_sources(SorenderParams
    PRIVATE
        src/ParameterSet.cpp
        src/Preset.cpp
        src/ShaderBinding.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/SorenderParams/Inspect.h
            include/SorenderParams/ParameterSet.h
            include/SorenderParams/Preset.h
            include/SorenderParams/ShaderBinding.h
)

target_compile_features(SorenderParams PUBLIC cxx_std_20)
target_link_libraries(SorenderParams PUBLIC Sorender::Sorender)
