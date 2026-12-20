// The catberry window: Dashboard, Tools and Creators, drawn with Dear ImGui.
// The platform file (GLFW + OpenGL on Linux, Win32 + D3D11 on Windows) makes
// the window and calls these.
#pragma once

#include <imgui.h>
#include <string>

// Set up fonts and theme. `scale` is the monitor's content scale (1 = 96 dpi).
void appInit(float scale);
// Draw one frame (fills the whole window).
void appFrame();
// Whether something is changing on screen (a command or a download running):
// the platform then redraws often instead of waiting for input.
bool appBusy();
// The window was minimized or brought back (the creator's song pauses).
void appSetMinimized(bool minimized);
// Stop the running command and background work before the window closes.
void appShutdown();

// From the platform file: a texture from RGBA pixels (0 if it failed), and
// freeing one.
ImTextureID platformTexture(const unsigned char *rgba, int width, int height);
void platformFreeTexture(ImTextureID id);
// The folder this program is in ("" if unknown).
std::string platformExeDir();
