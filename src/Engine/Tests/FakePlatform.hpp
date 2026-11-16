#pragma once
#include <GLFW/glfw3.h>
#include <array>
#include <functional>
namespace Fake {
struct Pad {
    bool present = false, supported = true, fetch = true;
    GLFWgamepadstate state{};
};
extern std::array<Pad, 16> pads;
extern bool failInit, failWindow, monitor, focused;
extern int liveWindows, initCount, terminateCount, destroyCount, attachedAtDestroy, viewports,
    swaps, waitCalls;
extern int fbWidth, fbHeight;
extern double time, step, lastWaitTimeout;
extern std::function<void()> poll;
extern std::function<void(double)> wait;
void Reset();
void Key(GLFWwindow *, int, int);
void Character(GLFWwindow *, unsigned int);
void Focus(GLFWwindow *, int);
void Resize(GLFWwindow *, int, int, int, int);
void Hotplug(int, int);
} // namespace Fake
