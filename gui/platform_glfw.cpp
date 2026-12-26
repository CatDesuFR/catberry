// The Chablis window on Linux: a GLFW window with OpenGL 3.
#include "app.h"
#include "../src/files.h"
#include "../src/sky.h"

#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GL/gl.h>

#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <unistd.h>

namespace {
constexpr char kDesktopId[] = "chablis";

void setWindowHints() {
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
#ifdef GLFW_WAYLAND_APP_ID
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, kDesktopId);
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, kDesktopId);
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, kDesktopId);
}

void setWindowIcon(GLFWwindow *window) {
    // Wayland gets its icon from the desktop entry matched by app ID.
    if (glfwGetPlatform() != GLFW_PLATFORM_X11) return;

    std::string bytes;
    if (!readFile(assetFile("logo.png"), bytes, 4 << 20)) return;
    GLFWimage icon{};
    icon.pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()),
                                        static_cast<int>(bytes.size()), &icon.width, &icon.height,
                                        nullptr, STBI_rgb_alpha);
    if (!icon.pixels) return;
    glfwSetWindowIcon(window, 1, &icon);
    stbi_image_free(icon.pixels);
}
} // namespace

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

std::string platformExeDir() {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    std::string path(buf, size_t(n));
    return path.substr(0, path.find_last_of('/'));
}

int runWindow() {
    signal(SIGPIPE, SIG_IGN);
    glfwSetErrorCallback([](int, const char *msg) { std::fprintf(stderr, "chablis: %s\n", msg); });
    if (!glfwInit()) {
        std::fprintf(stderr, "chablis: no display to open a window on.\n");
        return 1;
    }
    setWindowHints();
    // The compositor sometimes refuses the first surface (EGL "failed to
    // allocate resources") right after another window closed: try again.
    GLFWwindow *window = nullptr;
    for (int attempt = 0; attempt < 5 && !window; attempt++) {
        if (attempt) usleep(300 * 1000);
        window = glfwCreateWindow(1080, 720, "Chablis", nullptr, nullptr);
    }
    if (!window && glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        // Still nothing (usually the graphics card is out of memory): try XWayland once.
        glfwTerminate();
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
        if (glfwInit()) {
            setWindowHints();
            window = glfwCreateWindow(1080, 720, "Chablis", nullptr, nullptr);
        }
    }
    if (!window) {
        std::fprintf(stderr, "chablis: couldn't open a window (is the graphics card out of memory?).\n");
        glfwTerminate();
        return 1;
    }
    setWindowIcon(window);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    float sx = 1.f, sy = 1.f;
    glfwGetWindowContentScale(window, &sx, &sy);
    // X11 uses pixels for window dimensions; Wayland uses logical units.
    float windowScale = glfwGetPlatform() == GLFW_PLATFORM_X11 ? sx : 1.f;
    glfwSetWindowSizeLimits(window, int(760 * windowScale), int(500 * windowScale), GLFW_DONT_CARE, GLFW_DONT_CARE);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");
    appInit(sx);

    while (!glfwWindowShouldClose(window)) {
        // Idle: wait for input. Busy (a command, a download): redraw ~30 times a second.
        if (appBusy()) glfwWaitEventsTimeout(1.0 / 30.0);
        else glfwWaitEventsTimeout(0.5);
        appSetMinimized(glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        appFrame();
        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        ImVec4 back = appBackground();
        glClearColor(back.x, back.y, back.z, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        // CHABLIS_SHOT=file.ppm: save a frame once loading is done, and quit (for checking the look).
        static const char *shot = std::getenv("CHABLIS_SHOT");
        static int frames = 0;
        if (shot && ++frames >= 40 && (!appBusy() || frames > 900)) {
            std::vector<unsigned char> px(size_t(w) * size_t(h) * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            if (FILE *f = std::fopen(shot, "wb")) {
                std::fprintf(f, "P6\n%d %d\n255\n", w, h);
                for (int y = h - 1; y >= 0; y--) std::fwrite(&px[size_t(y) * size_t(w) * 3], 1, size_t(w) * 3, f);
                std::fclose(f);
            }
            glfwSetWindowShouldClose(window, GLFW_TRUE);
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
