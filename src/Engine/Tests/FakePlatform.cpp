#include "FakePlatform.hpp"
#include <cstring>
#include <utility>
struct GLFWwindow {
    void *user = nullptr;
    int close = 0, cursor = GLFW_CURSOR_NORMAL;
    GLFWkeyfun key = nullptr;
    GLFWmousebuttonfun button = nullptr;
    GLFWcursorposfun pos = nullptr;
    GLFWscrollfun scroll = nullptr;
    GLFWcharfun character = nullptr;
    GLFWwindowfocusfun focus = nullptr;
    GLFWwindowsizefun size = nullptr;
    GLFWframebuffersizefun framebuffer = nullptr;
    GLFWwindowcontentscalefun contentScale = nullptr;
    GLFWwindowclosefun closing = nullptr;
};
namespace Fake {
std::array<Pad, 16> pads{};
bool failInit = false, failWindow = false, monitor = true, focused = true;
int liveWindows = 0, initCount = 0, terminateCount = 0, destroyCount = 0, attachedAtDestroy = 0,
    viewports = 0, swaps = 0, waitCalls = 0;
int fbWidth = 64, fbHeight = 64, winWidth = 64, winHeight = 64;
double time = 0, step = 0.016, lastWaitTimeout = 0;
std::function<void()> poll;
std::function<void(double)> wait;
GLFWjoystickfun joystick = nullptr;
void Reset() {
    pads = {};
    failInit = failWindow = false;
    monitor = focused = true;
    initCount = terminateCount = destroyCount = attachedAtDestroy = viewports = swaps = 0;
    waitCalls = 0;
    fbWidth = fbHeight = 64;
    winWidth = winHeight = 64;
    time = 0;
    step = 0.016;
    lastWaitTimeout = 0;
    poll = {};
    wait = {};
}
void Key(GLFWwindow *w, int key, int action) {
    if (w->key)
        w->key(w, key, 0, action, 0);
}
void Character(GLFWwindow *w, unsigned int cp) {
    if (w->character)
        w->character(w, cp);
}
void Focus(GLFWwindow *w, int f) {
    focused = f != 0;
    if (w->focus)
        w->focus(w, f);
}
void Resize(GLFWwindow *w, int x, int y, int fx, int fy) {
    winWidth = x > 0 ? x : 0;
    winHeight = y > 0 ? y : 0;
    fbWidth = fx;
    fbHeight = fy;
    if (w->size)
        w->size(w, x, y);
    if (w->framebuffer)
        w->framebuffer(w, fx, fy);
}
void Key(Engine::Window &window, int key, int action) {
    Key(static_cast<GLFWwindow *>(window.GetNativeHandle()), key, action);
}
void Character(Engine::Window &window, unsigned int codepoint) {
    Character(static_cast<GLFWwindow *>(window.GetNativeHandle()), codepoint);
}
void Focus(Engine::Window &window, int focusValue) {
    Focus(static_cast<GLFWwindow *>(window.GetNativeHandle()), focusValue);
}
void Resize(Engine::Window &window, int x, int y, int fx, int fy) {
    Resize(static_cast<GLFWwindow *>(window.GetNativeHandle()), x, y, fx, fy);
}
void Close(Engine::Window &window) { window.RequestClose(); }
void Cursor(Engine::Window &window, double x, double y) {
    auto *w = static_cast<GLFWwindow *>(window.GetNativeHandle());
    if (w->pos)
        w->pos(w, x, y);
}
void MouseButton(Engine::Window &window, int button, int action) {
    auto *w = static_cast<GLFWwindow *>(window.GetNativeHandle());
    if (w->button)
        w->button(w, button, action, 0);
}
void Scroll(Engine::Window &window, double x, double y) {
    auto *w = static_cast<GLFWwindow *>(window.GetNativeHandle());
    if (w->scroll)
        w->scroll(w, x, y);
}
void Hotplug(int id, int event) {
    if (joystick)
        joystick(id, event);
}
} // namespace Fake
extern "C" {
const char *glfwGetVersionString() { return "deterministic test platform"; }
int glfwInit() {
    ++Fake::initCount;
    return !Fake::failInit;
}
void glfwTerminate() { ++Fake::terminateCount; }
void glfwDefaultWindowHints() {}
void glfwWindowHint(int, int) {}
GLFWwindow *glfwCreateWindow(int, int, const char *, GLFWmonitor *, GLFWwindow *) {
    if (Fake::failWindow)
        return nullptr;
    auto *window = new GLFWwindow;
    ++Fake::liveWindows;
    return window;
}
void glfwDestroyWindow(GLFWwindow *w) {
    if (w->key || w->button || w->pos || w->scroll || w->character || w->focus || w->size ||
        w->framebuffer || w->closing || w->user)
        ++Fake::attachedAtDestroy;
    --Fake::liveWindows;
    ++Fake::destroyCount;
    delete w;
}
GLFWmonitor *glfwGetPrimaryMonitor() {
    return Fake::monitor ? reinterpret_cast<GLFWmonitor *>(1) : nullptr;
}
void glfwMakeContextCurrent(GLFWwindow *) {}
void glfwSwapInterval(int) {}
void glfwSwapBuffers(GLFWwindow *) { ++Fake::swaps; }
void glfwGetFramebufferSize(GLFWwindow *, int *x, int *y) {
    *x = Fake::fbWidth;
    *y = Fake::fbHeight;
}
void glfwGetWindowSize(GLFWwindow *, int *x, int *y) {
    *x = Fake::winWidth;
    *y = Fake::winHeight;
}
void glfwGetWindowContentScale(GLFWwindow *, float *x, float *y) {
    *x = 1.0f;
    *y = 1.0f;
}
void glfwSetWindowUserPointer(GLFWwindow *w, void *p) { w->user = p; }
void *glfwGetWindowUserPointer(GLFWwindow *w) { return w->user; }
int glfwWindowShouldClose(GLFWwindow *w) { return w->close; }
void glfwSetWindowShouldClose(GLFWwindow *w, int v) { w->close = v; }
void glfwPollEvents() {
    if (Fake::poll)
        Fake::poll();
}
void glfwWaitEventsTimeout(double timeout) {
    ++Fake::waitCalls;
    Fake::lastWaitTimeout = timeout;
    if (Fake::wait)
        Fake::wait(timeout);
}
double glfwGetTime() {
    const double t = Fake::time;
    Fake::time += Fake::step;
    return t;
}
int glfwGetWindowAttrib(GLFWwindow *, int) { return Fake::focused; }
void glfwGetCursorPos(GLFWwindow *, double *x, double *y) {
    *x = 12;
    *y = 34;
}
void glfwSetInputMode(GLFWwindow *w, int, int v) { w->cursor = v; }
int glfwGetInputMode(GLFWwindow *w, int) { return w->cursor; }
int glfwJoystickPresent(int id) {
    return id >= 0 && id < 16 && Fake::pads[static_cast<std::size_t>(id)].present;
}
int glfwJoystickIsGamepad(int id) {
    return glfwJoystickPresent(id) && Fake::pads[static_cast<std::size_t>(id)].supported;
}
int glfwGetGamepadState(int id, GLFWgamepadstate *state) {
    if (!glfwJoystickIsGamepad(id) || !Fake::pads[static_cast<std::size_t>(id)].fetch)
        return 0;
    *state = Fake::pads[static_cast<std::size_t>(id)].state;
    return 1;
}
const char *glfwGetGamepadName(int) { return "Test controller"; }
GLFWerrorfun glfwSetErrorCallback(GLFWerrorfun cb) {
    static GLFWerrorfun old = nullptr;
    return std::exchange(old, cb);
}
GLFWjoystickfun glfwSetJoystickCallback(GLFWjoystickfun cb) {
    return std::exchange(Fake::joystick, cb);
}
#define CALLBACK(Name, Type, Member)                                                               \
    Type Name(GLFWwindow *w, Type cb) { return std::exchange(w->Member, cb); }
CALLBACK(glfwSetKeyCallback, GLFWkeyfun, key)
CALLBACK(glfwSetMouseButtonCallback, GLFWmousebuttonfun, button)
CALLBACK(glfwSetCursorPosCallback, GLFWcursorposfun, pos)
CALLBACK(glfwSetScrollCallback, GLFWscrollfun, scroll)
CALLBACK(glfwSetCharCallback, GLFWcharfun, character)
CALLBACK(glfwSetWindowFocusCallback, GLFWwindowfocusfun, focus)
CALLBACK(glfwSetWindowSizeCallback, GLFWwindowsizefun, size)
CALLBACK(glfwSetFramebufferSizeCallback, GLFWframebuffersizefun, framebuffer)
CALLBACK(glfwSetWindowContentScaleCallback, GLFWwindowcontentscalefun, contentScale)
CALLBACK(glfwSetWindowCloseCallback, GLFWwindowclosefun, closing)

namespace {
const unsigned char *FakeGlGetString(unsigned int name) {
    if (name == 0x1F02u) { // GL_VERSION
        return reinterpret_cast<const unsigned char *>("3.3.0");
    }
    return reinterpret_cast<const unsigned char *>("");
}
void FakeGlGetIntegerv(unsigned int, int *data) {
    if (data != nullptr) {
        *data = 0;
    }
}
unsigned int FakeGlGetError() { return 0; }
void FakeGlNoop() {}
// Not named glViewport: the Windows GL header declares that one dllimport.
void FakeGlViewport(int, int, int, int) { ++Fake::viewports; }
} // namespace

GLFWglproc glfwGetProcAddress(const char *name) {
    if (name == nullptr) {
        return nullptr;
    }
    if (std::strcmp(name, "glGetString") == 0) {
        return reinterpret_cast<GLFWglproc>(&FakeGlGetString);
    }
    if (std::strcmp(name, "glGetIntegerv") == 0) {
        return reinterpret_cast<GLFWglproc>(&FakeGlGetIntegerv);
    }
    if (std::strcmp(name, "glGetError") == 0) {
        return reinterpret_cast<GLFWglproc>(&FakeGlGetError);
    }
    if (std::strcmp(name, "glViewport") == 0) {
        return reinterpret_cast<GLFWglproc>(&FakeGlViewport);
    }
    return reinterpret_cast<GLFWglproc>(&FakeGlNoop);
}
}
