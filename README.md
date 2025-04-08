# GameEngine

A modern C++ 2D/3D game engine built from scratch.

## Features
- Cross-platform support
- 2D and 3D rendering
- Entity Component System (ECS)
- Custom math library
- Asset management

## Dependencies
- CMake 3.15+
- C++17 compatible compiler
- OpenGL 4.3+
- GLFW 3.3+

## Building
```bash
mkdir build && cd build
cmake ..
cmake --build .
```

## Running Samples
```Bash
./samples/Sandbox/Sandbox
```
## License
MIT


## Basic Implementation

Let's create a minimal implementation to test our engine structure.

### 1. Core Application (include/Engine/Core/Application.hpp)

```cpp
#pragma once

namespace Engine {
    class Application {
    public:
        Application();
        virtual ~Application();

        void Run();

    private:
        bool m_Running = true;
    };
}
```
