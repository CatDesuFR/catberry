PREFIX ?= $(HOME)/.local
CXX ?= g++
WINCXX ?= x86_64-w64-mingw32-g++
WINDRES ?= x86_64-w64-mingw32-windres
PKG_CONFIG ?= pkg-config
CXXFLAGS ?= -O2
WARN = -Wall -Wextra
STD = -std=c++17 -isystem third_party -isystem third_party/imgui -isystem third_party/imgui/backends
CORE := $(filter-out src/settings_list.inc,$(wildcard src/*.cpp))
IMGUI := $(addprefix third_party/imgui/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp)
GUI := $(wildcard gui/app*.cpp gui/page*.cpp gui/widgets.cpp)
LINUX := $(CORE) $(GUI) gui/platform_glfw.cpp $(IMGUI) $(addprefix third_party/imgui/backends/,imgui_impl_glfw.cpp imgui_impl_opengl3.cpp)
WINGUI := $(CORE) $(GUI) gui/platform_win32.cpp $(IMGUI) $(addprefix third_party/imgui/backends/,imgui_impl_win32.cpp imgui_impl_dx11.cpp)
HEADERS := $(wildcard src/*.h gui/*.h src/*.inc)
DIST = dist/catberry-olive-windows
LINUXFLAGS = $(shell $(PKG_CONFIG) --cflags glfw3) -DOLIVE_SHARE='"$(SHARE)"'
SHARE ?= $(PREFIX)/share/catberry-olive

lo = $(patsubst %.cpp,build/linux/%.o,$(1))
wo = $(patsubst %.cpp,build/windows/%.o,$(1))

all: catberry-olive

build/linux/%.o: %.cpp $(HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(if $(findstring third_party,$<),-w,$(WARN)) $(STD) $(LINUXFLAGS) -c $< -o $@
build/windows/%.o: %.cpp $(HEADERS)
	@mkdir -p $(@D)
	$(WINCXX) -O2 $(if $(findstring third_party,$<),-w,$(WARN)) $(STD) -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 -c $< -o $@

catberry-olive: $(call lo,olive.cpp $(LINUX))
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@ $(shell $(PKG_CONFIG) --libs glfw3) -lGL -ldl -lpthread

build/core_test: $(call lo,tests/core_test.cpp $(CORE))
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@ -ldl -lpthread

test: catberry-olive build/core_test
	tests/test.sh

install: catberry-olive
	install -Dm755 catberry-olive $(DESTDIR)$(PREFIX)/bin/catberry-olive
	mkdir -p $(DESTDIR)$(PREFIX)/share/catberry-olive
	cp -r assets/licences $(DESTDIR)$(PREFIX)/share/catberry-olive/
	install -Dm644 packaging/catberry-olive.desktop $(DESTDIR)$(PREFIX)/share/applications/catberry-olive.desktop
	install -Dm644 packaging/catberry-olive.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/catberry-olive.svg
	install -Dm644 README.md $(DESTDIR)$(PREFIX)/share/doc/catberry-olive/README.md
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/catberry-olive $(DESTDIR)$(PREFIX)/share/applications/catberry-olive.desktop $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/catberry-olive.svg
	rm -rf $(DESTDIR)$(PREFIX)/share/catberry-olive $(DESTDIR)$(PREFIX)/share/doc/catberry-olive $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive

WINLIBS = -static -s -lole32 -luuid -lshell32 -ladvapi32 -lgdi32 -lwinmm
build/windows/icon.o: gui/olive.rc gui/olive.ico
	@mkdir -p $(@D)
	$(WINDRES) -I gui gui/olive.rc $@
build/windows/core_test.exe: $(call wo,tests/core_test.cpp $(CORE))
	$(WINCXX) $^ -o $@ $(WINLIBS)

# dist/catberry-olive-windows.zip, needs MinGW-w64
windows: $(call wo,olive.cpp $(WINGUI)) build/windows/icon.o
	rm -rf $(DIST) $(DIST).zip && mkdir -p $(DIST)/catberry-olive-files/assets
	$(WINCXX) -municode $(call wo,olive.cpp $(CORE)) build/windows/icon.o -o $(DIST)/catberry-olive.exe $(WINLIBS)
	$(WINCXX) -mwindows -municode $(call wo,$(WINGUI)) build/windows/icon.o -o $(DIST)/catberry-olive-files/Olive.exe $(WINLIBS) -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -limm32
	cp -r assets/licences $(DIST)/catberry-olive-files/assets/
	cp LICENSE README.md $(DIST)/catberry-olive-files/
	cd dist && zip -qr catberry-olive-windows.zip catberry-olive-windows

clean:
	rm -rf catberry-olive dist build

.PHONY: all test install uninstall windows clean
