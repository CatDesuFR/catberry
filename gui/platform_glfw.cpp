// Olive's window on Linux: a GLFW window with OpenGL 3.
#include "app.h"

#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GL/gl.h>

#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <unistd.h>

ImTextureID platformTexture(const unsigned char *rgba, int width, int height) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return static_cast<ImTextureID>(tex);
}

void platformFreeTexture(ImTextureID id) {
    GLuint tex = static_cast<GLuint>(id);
    glDeleteTextures(1, &tex);
}

static GLFWwindow *g_window = nullptr;
void platformMinimise() { if (g_window) glfwIconifyWindow(g_window); }

// For pictures of the window in the tests: nothing is shown on the screen then.
static const char *const kShot = std::getenv("OLIVE_SHOT");
static void writeShot(int w, int h) {
    std::vector<unsigned char> px(size_t(w) * size_t(h) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    if (FILE *f = std::fopen(kShot, "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int y = h - 1; y >= 0; y--) std::fwrite(&px[size_t(y) * size_t(w) * 3], 1, size_t(w) * 3, f);
        std::fclose(f);
    }
}
// Presses what the test asks for: "120,40 300,200 ..." one after the other.
static void script(int frame) {
    static std::vector<ImVec2> at = [] {
        std::vector<ImVec2> out;
        float x, y;
        int n = 0;
        for (const char *s = std::getenv("OLIVE_PRESS"); s && std::sscanf(s, " %f,%f%n", &x, &y, &n) == 2; s += n) out.push_back({x, y});
        return out;
    }();
    const int start = 30, each = 24, i = (frame - start) / each, phase = (frame - start) % each;
    if (frame < start || i >= int(at.size())) return;
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(at[size_t(i)].x, at[size_t(i)].y);
    if (phase == 4) io.AddMouseButtonEvent(0, true);
    if (phase == 7) io.AddMouseButtonEvent(0, false);
}

// A picture to draw into that is as large as asked, whatever the screen is.
static void offscreen(int w, int h) {
    static bool made = false;
    if (made) return;
    made = true;
    using Gen = void (*)(GLsizei, GLuint *);
    using Bind = void (*)(GLenum, GLuint);
    using Attach = void (*)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLuint tex = 0, fbo = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    reinterpret_cast<Gen>(glfwGetProcAddress("glGenFramebuffers"))(1, &fbo);
    reinterpret_cast<Bind>(glfwGetProcAddress("glBindFramebuffer"))(0x8D40, fbo);
    reinterpret_cast<Attach>(glfwGetProcAddress("glFramebufferTexture2D"))(0x8D40, 0x8CE0, GL_TEXTURE_2D, tex, 0);
}

int runWindow() {
    // A program that ended before reading its answer doesn't take the window down.
    signal(SIGPIPE, SIG_IGN);
    glfwSetErrorCallback([](int, const char *msg) { std::fprintf(stderr, "catberry-olive: %s\n", msg); });
    int width = 1180, height = 760;
    appWindowSize(width, height);
    if (const char *size = std::getenv("OLIVE_SIZE")) std::sscanf(size, "%dx%d", &width, &height);
    if (!glfwInit()) {
        std::fprintf(stderr, "catberry-olive: no display to open a window on.\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, kShot ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, kShot ? GLFW_FALSE : GLFW_TRUE);
#ifdef GLFW_WAYLAND_APP_ID
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "catberry-olive");  // matches catberry-olive.desktop: the right icon
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "catberry-olive");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "catberry-olive");
    // The compositor sometimes refuses the first surface (EGL "failed to
    // allocate resources") right after another window closed: try again.
    GLFWwindow *window = nullptr;
    for (int attempt = 0; attempt < 5 && !window; attempt++) {
        if (attempt) usleep(300 * 1000);
        window = glfwCreateWindow(width, height, "Olive", nullptr, nullptr);
    }
    if (!window && glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        // Still nothing (usually the graphics card is out of memory): try XWayland once.
        glfwTerminate();
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
        if (glfwInit()) {
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
            glfwWindowHint(GLFW_SCALE_TO_MONITOR, kShot ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, kShot ? GLFW_FALSE : GLFW_TRUE);
            glfwWindowHintString(GLFW_X11_CLASS_NAME, "catberry-olive");
            glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "catberry-olive");
            window = glfwCreateWindow(width, height, "Olive", nullptr, nullptr);
        }
    }
    if (!window) {
        std::fprintf(stderr, "catberry-olive: couldn't open a window (is the graphics card out of memory?).\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");
    // 1 on Wayland, which scales by itself.
    float sx = ImGui_ImplGlfw_GetContentScaleForWindow(window);
    if (const char *to = std::getenv("OLIVE_SCALE")) sx = float(std::atof(to));
    else if (kShot) sx = 1;
    g_window = window;
    glfwSetWindowSizeLimits(window, int(640 * (kShot ? 1 : sx)), int(440 * (kShot ? 1 : sx)), GLFW_DONT_CARE, GLFW_DONT_CARE);
    appInit(sx);

    for (int frame = 0;; frame++) {
        if (glfwWindowShouldClose(window)) {
            if (kShot || appMayClose()) break;
            glfwSetWindowShouldClose(window, GLFW_FALSE);
        }
        if (appWantsClose()) break;
        // Idle: wait for input. Busy (a command, a download): redraw ~30 times a second.
        if (kShot) glfwPollEvents();
        else if (appBusy()) glfwWaitEventsTimeout(1.0 / 30.0);
        else glfwWaitEventsTimeout(0.5);
        appSetMinimized(glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);
        appBeforeFrame();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (kShot) {
            ImGui::GetIO().DisplaySize = {float(width), float(height)};
            ImGui::GetIO().DisplayFramebufferScale = {1, 1};
            script(frame);
        }
        ImGui::NewFrame();
        appFrame();
        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        if (kShot) offscreen(width, height), w = width, h = height;
        glViewport(0, 0, w, h);
        const ImVec4 back = appBackground();
        glClearColor(back.x, back.y, back.z, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        static int still = 0;
        if (kShot) {
            still = appBusy() ? 0 : still + 1;
            const char *wait = std::getenv("OLIVE_FRAMES");
            usleep(8000);
            if ((still > 20 && frame >= (wait ? std::atoi(wait) : 60)) || frame > 4000) { writeShot(w, h); break; }
            continue;
        }
        glfwSwapBuffers(window);
    }

    appShutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
