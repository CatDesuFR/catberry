// Between the window (platform_*.cpp) and what is drawn in it.
#pragma once

#include <imgui.h>

#include <string>

void appWindowSize(int &w, int &h);  // before the window is made
void appInit(float scale);
void appBeforeFrame();               // before ImGui begins one: fonts change here
void appFrame();
bool appBusy();                      // redraw all the time
void appSetMinimized(bool minimized);
bool appMayClose();                  // false: it asks the player first
bool appWantsClose();
void appShutdown();
ImVec4 appBackground();
bool appIsDark();

ImTextureID platformTexture(const unsigned char *rgba, int width, int height);
void platformFreeTexture(ImTextureID id);
void platformMinimise();
