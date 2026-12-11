cmake_minimum_required(VERSION 3.25)
project(Sorender 
        VERSION 1.0.0 
        LANGUAGES C CXX
        DESCRIPTION "Sorender Library :: so render ~"
)

include(cmake/ProjectOptions.cmake)

add_subdirectory(vendor)
add_subdirectory(Sorender)
add_subdirectory(SorenderObject)
add_subdirectory(SorenderParams)
add_subdirectory(SorenderUI)

include(CTest)
enable_testing()
add_subdirectory(test)
#add_subdirectory(example)