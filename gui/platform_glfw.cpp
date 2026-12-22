// catberry-gui on Linux: a GLFW window with OpenGL 3.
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

std::string platformExeDir() {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    std::string path(buf, size_t(n));
    return path.substr(0, path.find_last_of('/'));
}

int main() {
    // Before any thread: commands inherit it (pkexec instead of sudo), and a
    // command that ended before reading its answer doesn't take the window down.
    setenv("CATBERRY_GUI", "1", 1);
    signal(SIGPIPE, SIG_IGN);
    glfwSetErrorCallback([](int, const char *msg) { std::fprintf(stderr, "catberry-gui: %s\n", msg); });
    if (!glfwInit()) {
        std::fprintf(stderr, "catberry-gui: no display to open a window on.\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
#ifdef GLFW_WAYLAND_APP_ID
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "catberry");  // matches catberry.desktop: the right icon
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "catberry");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "catberry");
    // The compositor sometimes refuses the first surface (EGL "failed to
    // allocate resources") right after another window closed: try again.
    GLFWwindow *window = nullptr;
    for (int attempt = 0; attempt < 5 && !window; attempt++) {
        if (attempt) usleep(300 * 1000);
        window = glfwCreateWindow(1180, 760, "Catberry", nullptr, nullptr);
    }
    if (!window && glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        // Still nothing (usually the graphics card is out of memory): try XWayland once.
        glfwTerminate();
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
        if (glfwInit()) {
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
            glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
            glfwWindowHintString(GLFW_X11_CLASS_NAME, "catberry");
            glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "catberry");
            window = glfwCreateWindow(1180, 760, "Catberry", nullptr, nullptr);
        }
    }
    if (!window) {
        std::fprintf(stderr, "catberry-gui: couldn't open a window (is the graphics card out of memory?).\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    float sx = 1.f, sy = 1.f;
    glfwGetWindowContentScale(window, &sx, &sy);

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
        glClearColor(0x14 / 255.f, 0x11 / 255.f, 0x20 / 255.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        // CATBERRY_GUI_SHOT=file.ppm: save a frame once loading is done, and quit (for checking the look).
        static const char *shot = std::getenv("CATBERRY_GUI_SHOT");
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
