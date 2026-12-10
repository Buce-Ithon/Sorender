# Introduction

Project **Sorender**, from signal "so render ~", is a simple reusable OpenGL&SDL3 render library for my own projects.

> This is a refactor project for [learn-opengl-sdl3-c-cpp](https://github.com/Buce-Ithon/learn-opengl-sdl3-c-cpp/).

# Build commands

Debug: 
```bash
cmake --preset ninja-debug         #mingw-debug, msvc
cmake --build --preset ninja-debug #mingw-debug, msvc-debug
```

Release: 
```bash
cmake --preset ninja-release         #mingw-release, msvc
cmake --build --preset ninja-release #mingw-release, msvc-release
```

Also, you could define/use config/build presets in `CMakeUserPresets.json`.