#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Tests/LinearAllocatorTest.hpp"
#include "Engine/Tests/PoolAllocatorTest.hpp"
#include "Engine/Tests/RefTest.hpp"
#include "Engine/Tests/ScopeTest.hpp"
#include "Engine/Tests/StressTest.hpp"
#include "Engine/Tests/IntegrationTest.hpp"
#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>

namespace Engine {

    Application::Application(const Config& config)
        : m_Config(config), m_Width(config.width), m_Height(config.height) {

        Memory::Init();

        if (!InitializeWindow()) {
            throw std::runtime_error("Failed to initialize application window!");
        }
        m_InputSystem = std::make_unique<InputSystem>(m_Window);
        m_InputSystem->GetKeyboard().Update();

        m_Running = true;
    }


    bool Application::InitializeWindow() {
        if (!glfwInit()) {
            std::cerr << "Failed to initialize GLFW!" << std::endl;
            return false;
        }

        // Configure GLFW window
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

        // Create window
        m_Window = glfwCreateWindow(
            m_Width,
            m_Height,
            m_Config.title.c_str(),
            m_Config.fullscreen ? glfwGetPrimaryMonitor() : nullptr,
            nullptr
        );


        if (!m_Window) {
            std::cerr << "Failed to create GLFW window!" << std::endl;
            glfwTerminate();
            return false;
        }

        std::cout << "GLFW window created successfully at address: " << m_Window << std::endl;

        // Set context and vsync
        glfwMakeContextCurrent(m_Window);
        glfwSwapInterval(m_Config.vsync ? 1 : 0);

        // Enable sticky keys
        glfwSetInputMode(m_Window, GLFW_STICKY_KEYS, GLFW_TRUE);

        if (glfwRawMouseMotionSupported()) {
            glfwSetInputMode(m_Window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
        }

        // Set user pointer to this application instance
        glfwSetWindowUserPointer(m_Window, this);

        glfwSetKeyCallback(m_Window, [](GLFWwindow* window, int key, int scancode, int action, int mods) {
            if (action == GLFW_PRESS || action == GLFW_REPEAT) {
                const char* name = glfwGetKeyName(key, scancode);
                if (name) {
                    std::cout << "Key pressed: " << name << std::endl;
                } else {
                    std::cout << "Key pressed (non-printable): " << key << std::endl;
                }

                // Optional: forward input to your input system
                auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
                if (app) {
                    app->GetInputSystem().GetKeyboard().SetKeyState(key, action);
                }
            } else if (action == GLFW_RELEASE) {
                auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
                if (app) {
                    app->GetInputSystem().GetKeyboard().SetKeyState(key, action);
                }
            }
        });


        // Set callbacks
        glfwSetWindowSizeCallback(m_Window, [](GLFWwindow* window, int width, int height) {
            auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
            app->m_Width = width;
            app->m_Height = height;
            // Note: In a real engine, you'd notify the renderer about the resize
        });

        glfwSetCharCallback(m_Window, [](GLFWwindow* window, unsigned int codepoint) {
            auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
            if (!app) return;

            auto& keyboard = app->GetInputSystem().GetKeyboard();
            if (keyboard.IsTextInputEnabled()) {
                keyboard.AppendTextInput(static_cast<char>(codepoint));  // for ASCII only
            }
        });



        glfwSetWindowCloseCallback(m_Window, [](GLFWwindow* window) {
            auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
            app->Close();
        });

        return true;
    }

    void Application::ShutdownWindow() {
        if (m_Window) {
            glfwDestroyWindow(m_Window);
            m_Window = nullptr;
        }
        Memory::Shutdown();
        glfwTerminate();
    }

    void Application::Run() {
        Initialize();

        // Tests
        TestLinearAllocator();
        TestMemoryManagement();
        TestScope();
        TestPoolAllocator();
        TestRef();
        StressTestAllocators();


        while (m_Running && !glfwWindowShouldClose(m_Window)) {
            // Calculate delta time
            float currentFrame = static_cast<float>(glfwGetTime());
            float deltaTime = currentFrame - m_LastFrameTime;
            m_LastFrameTime = currentFrame;

            // Poll events
            glfwPollEvents();

            // Update and render
            Update(deltaTime);
            Render();

            // Swap buffers
            glfwSwapBuffers(m_Window);
        }

        Shutdown();
    }

    float Application::GetTime() const {
        return static_cast<float>(glfwGetTime());
    }
}
