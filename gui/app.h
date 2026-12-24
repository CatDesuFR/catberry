// The Chablis window: Home and Settings, drawn with Dear ImGui. The platform
// file makes the window and calls these.
#pragma once

#include <imgui.h>
#include <string>

int runWindow();  // in the platform file: opens the window, returns when it closes

void appInit(float scale);
void appFrame();
bool appBusy();  // redraw often: something is running
void appSetMinimized(bool minimized);
void appShutdown();
ImVec4 appBackground();

ImTextureID platformTexture(const unsigned char *rgba, int width, int height);
void platformFreeTexture(ImTextureID id);
std::string platformExeDir();
