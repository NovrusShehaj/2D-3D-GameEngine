#pragma once

#include <memory>
#include <string>
#include "Engine/Input/InputSystem.hpp"  // Include the InputSystem header

// Forward declarations to avoid including GLFW headers here
struct GLFWwindow;

namespace Engine {

    struct Config {
        std::string title;
        uint32_t width;
        uint32_t height;
        bool vsync;
        bool fullscreen;

        Config()
            : title("Game Engine"),
              width(1280),
              height(720),
              vsync(true),
              fullscreen(false) {}
    };

    class Application {
    public:
        Application(const Config& config);
        virtual ~Application() = default;

        // Delete copy constructor and assignment operator
        Application(const Application&) = delete;
        Application& operator=(const Application&) = delete;

        void Run();

        // To be implemented by derived applications
        virtual void Initialize() {}
        virtual void Update(float deltaTime) {}
        virtual void Render() {}
        virtual void Shutdown() {}

        GLFWwindow* GetWindow() const { return m_Window; }
        float GetTime() const;

        // Window dimensions
        uint32_t GetWidth() const { return m_Width; }
        uint32_t GetHeight() const { return m_Height; }

        // Input system access
        InputSystem& GetInputSystem() { return *m_InputSystem; }

    protected:
        Config m_Config;
        uint32_t m_Width, m_Height;
        void Close() { m_Running = false; }

    private:
        bool InitializeWindow();
        void ShutdownWindow();

        GLFWwindow* m_Window = nullptr;
        bool m_Running = false;
        float m_LastFrameTime = 0.0f;
        std::unique_ptr<InputSystem> m_InputSystem;  // Input system instance
    };

    // To be defined by client applications
    std::unique_ptr<Application> CreateApplication();
}
