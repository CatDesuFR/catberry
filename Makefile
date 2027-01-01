# catberry: the launcher that runs the catberry tools (catberry-ac and
# catberry-mtools, built from the ac and mtools branches).
CXX ?= g++
WINCXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -Wall -Wextra
PREFIX ?= $(HOME)/.local

PROGRAM = catberry
WINDOWS_DIST = dist/$(PROGRAM)-windows
SRCS = $(wildcard src/*.cpp)
HEADERS = $(wildcard src/*.h)
# Everything but main(), for the tests.
LIB_SRCS = $(filter-out src/main.cpp,$(SRCS))
TEST_SRCS = $(wildcard tests/*.cpp)

$(PROGRAM): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -std=c++17 $(SRCS) -pthread -o $@

# The window (catberry -gui): Dear ImGui; GLFW + OpenGL on Linux, Win32 + D3D11 on Windows.
IMGUI = third_party/imgui
IMGUI_SRCS = $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp
GUI_SRCS = gui/app.cpp gui/audio.cpp gui/logic.cpp gui/runner.cpp src/version.cpp src/accounts.cpp src/keys.cpp src/ed25519.cpp \
	src/pbkdf2.cpp src/sha256.cpp
GUI_HEADERS = $(wildcard gui/*.h) $(wildcard src/*.h)
GUI_FLAGS = -std=c++17 -I$(IMGUI) -I$(IMGUI)/backends
GUI_PROGRAM = catberry-gui

all: $(PROGRAM) $(GUI_PROGRAM)

$(GUI_PROGRAM): $(GUI_SRCS) gui/platform_glfw.cpp $(GUI_HEADERS)
	$(CXX) $(CXXFLAGS) $(GUI_FLAGS) $(GUI_SRCS) gui/platform_glfw.cpp $(IMGUI_SRCS) \
		$(IMGUI)/backends/imgui_impl_glfw.cpp $(IMGUI)/backends/imgui_impl_opengl3.cpp \
		$$(pkg-config --cflags --libs glfw3 gl) -pthread -ldl -lm -o $@

# Unit tests of the launcher's logic: make test
test: $(LIB_SRCS) $(TEST_SRCS) $(HEADERS) tests/test.h gui/logic.cpp gui/logic.h gui/runner.cpp gui/runner.h
	$(CXX) $(CXXFLAGS) -std=c++17 $(LIB_SRCS) gui/logic.cpp gui/runner.cpp $(TEST_SRCS) -o tests/run-tests -pthread
	cd tests && ./run-tests

install: $(PROGRAM) $(GUI_PROGRAM)
	install -Dm755 $(PROGRAM) $(DESTDIR)$(PREFIX)/bin/$(PROGRAM)
	install -Dm755 $(GUI_PROGRAM) $(DESTDIR)$(PREFIX)/bin/$(GUI_PROGRAM)
	install -Dm644 packaging/catberry.desktop $(DESTDIR)$(PREFIX)/share/applications/catberry.desktop
	install -Dm644 packaging/catberry.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/catberry.svg

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(PROGRAM) $(DESTDIR)$(PREFIX)/bin/$(GUI_PROGRAM)
	rm -f $(DESTDIR)$(PREFIX)/share/applications/catberry.desktop
	rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/catberry.svg

# Windows build, cross-compiled with MinGW-w64: a folder with the exe,
# install.bat and uninstall.bat, plus a zip of it when zip is available.
windows: $(WINDOWS_DIST)/$(PROGRAM).exe $(WINDOWS_DIST)/$(GUI_PROGRAM).exe $(WINDOWS_DIST)/install.bat $(WINDOWS_DIST)/uninstall.bat
	@if command -v zip >/dev/null; then \
		rm -f dist/$(PROGRAM)-windows.zip && cd dist && zip -qr $(PROGRAM)-windows.zip $(PROGRAM)-windows && \
		echo "Built dist/$(PROGRAM)-windows.zip"; \
	else echo "Built $(WINDOWS_DIST)/"; fi

$(WINDOWS_DIST)/$(PROGRAM).exe: $(SRCS) $(HEADERS)
	mkdir -p $(@D)
	$(WINCXX) $(CXXFLAGS) -std=c++17 -static -s $(SRCS) -ladvapi32 -o $@

# The window on Windows: Win32 + Direct3D 11, no console.
WINDRES ?= $(patsubst %-g++,%-windres,$(patsubst %-g++-posix,%-g++,$(WINCXX)))
$(WINDOWS_DIST)/$(GUI_PROGRAM).exe: $(GUI_SRCS) gui/platform_win32.cpp $(GUI_HEADERS) gui/catberry.rc gui/catberry.ico
	mkdir -p $(@D)
	cd gui && $(WINDRES) catberry.rc -O coff -o ../$(@D)/catberry-icon.o
	$(WINCXX) $(CXXFLAGS) $(GUI_FLAGS) -static -s -mwindows -municode $(GUI_SRCS) gui/platform_win32.cpp $(IMGUI_SRCS) \
		$(IMGUI)/backends/imgui_impl_win32.cpp $(IMGUI)/backends/imgui_impl_dx11.cpp $(@D)/catberry-icon.o \
		-ld3d11 -ld3dcompiler -ldxgi -ldwmapi -lgdi32 -lole32 -ladvapi32 -o $@
	rm -f $(@D)/catberry-icon.o

# Batch files need Windows line endings.
$(WINDOWS_DIST)/%.bat: windows/%.bat
	mkdir -p $(@D)
	sed 's/\r*$$/\r/' $< > $@

clean:
	rm -rf $(PROGRAM) $(GUI_PROGRAM) dist tests/run-tests

.PHONY: all install uninstall windows clean test
