#include "Engine/Core/Application.hpp"
#include <GL/gl.h>
#include <iostream>

class Sandbox : public Engine::Application {
public:
    Sandbox(const Engine::Config& config)
        : Engine::Application(config) {}

    void Initialize() override {
        std::cout << "Sandbox initialized!\n";
    }

    void Update(float deltaTime) override {
        auto& input = GetInputSystem();

        // Keyboard input

        if (input.GetKeyboard().IsKeyJustPressed(GLFW_KEY_SPACE)) {
            std::cout << "Space pressed!\n";
        }

        for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; ++key) {
            if (input.GetKeyboard().IsKeyJustPressed(key)) {
                std::cout << "Just Pressed Key Code: " << key << std::endl;
            }
        }

        // Mouse input
        if (input.GetMouse().IsButtonPressed(GLFW_MOUSE_BUTTON_LEFT)) {
            auto mousePos = input.GetMouse().GetPosition();
            std::cout << "Mouse position: " << mousePos.x << ", " << mousePos.y << "\n";
        }

        // Gamepad input
        if (input.GetConnectedGamepadCount() > 0) {
            auto& gamepad = input.GetGamepad();
            float leftStickX = gamepad.GetAxis(GLFW_GAMEPAD_AXIS_LEFT_X);
            if (std::abs(leftStickX) > 0.1f) {
                // Handle left stick movement
            }
        }

        // Print FPS every second
        static float timeAccumulator = 0.0f;
        static int frameCount = 0;

        timeAccumulator += deltaTime;
        frameCount++;

        if (timeAccumulator >= 1.0f) {
            std::cout << "FPS: " << frameCount << "\n";
            timeAccumulator = 0.0f;
            frameCount = 0;
        }
    }

    void Render() override {
        // Clear screen
        glClearColor(0.2f, 0.3f, 0.4f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
};

std::unique_ptr<Engine::Application> CreateApplication() {
    Engine::Config config;
    config.title = "Sandbox Application";
    return std::make_unique<Sandbox>(config);
}

int main() {
    auto app = CreateApplication();
    app->Run();
    return 0;
}
