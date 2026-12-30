# catberry-chablis: a Roblox launcher and settings app (Linux: through Sober).
CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra
CXXFLAGS += -Wno-maybe-uninitialized
PREFIX ?= $(HOME)/.local

PROGRAM = catberry-chablis
TEST_PROGRAM = tests/run-tests
.DEFAULT_GOAL := $(PROGRAM)
VERSION := $(shell sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD 2>/dev/null)
FLAGS = -std=c++17 -isystem third_party -I$(OBJ) -DCHABLIS_VERSION='"$(VERSION)"' -DCHABLIS_SHARE='"$(PREFIX)/share/catberry-chablis"'
# Chablis Private is compiled into every build. Its page, skies and sounds stay
# hidden until someone signs in and unlocks them with a key (the CatDesu
# developer account unlocks without one); the key hashes come from the gitignored
# private-keys.inc, so a clean checkout builds with none and Private stays off.
FLAGS += -DCHABLIS_PRIVATE
OBJ = dist/obj
# Strip symbols and debug info from the shipped binary, so it's harder to read
# with reverse-engineering tools. Build with DEBUG=1 to keep them.
STRIP = $(if $(DEBUG),,-s)
LIB_OBJS = $(patsubst src/%.cpp,$(OBJ)/%.o,$(filter-out src/main.cpp,$(wildcard src/*.cpp)))
TEST_OBJS = $(patsubst tests/%.cpp,$(OBJ)/tests/%.o,$(wildcard tests/*.cpp))
HEADERS = $(wildcard src/*.h gui/*.h tests/*.h)

# Stamp the current commit into a header, rewritten only when it changes, so the
# version sites recompile on a new commit without a full `make clean`.
$(OBJ)/build-stamp.h: stamp
	@mkdir -p $(@D)
	@printf '#define CHABLIS_BUILD "%s"\n' "$$(git rev-parse --short HEAD 2>/dev/null || echo release)" > $@.tmp
	@if cmp -s $@.tmp $@ 2>/dev/null; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(OBJ)/cli.o $(OBJ)/gui/app.o: $(OBJ)/build-stamp.h

$(OBJ)/%.o: src/%.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -c $< -o $@

$(OBJ)/tests/%.o: tests/%.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -c $< -o $@

IMGUI = third_party/imgui
GUI_OBJS = $(patsubst %.cpp,$(OBJ)/%.o,$(wildcard gui/*.cpp) $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp \
	$(IMGUI)/imgui_widgets.cpp $(IMGUI)/backends/imgui_impl_glfw.cpp $(IMGUI)/backends/imgui_impl_opengl3.cpp)

$(OBJ)/main.o: src/main.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -isystem $(IMGUI) -c $< -o $@

$(OBJ)/gui/%.o: gui/%.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -isystem $(IMGUI) -isystem $(IMGUI)/backends -c $< -o $@

$(OBJ)/third_party/%.o: third_party/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -std=c++17 -I$(IMGUI) -I$(IMGUI)/backends -c $< -o $@

$(PROGRAM): $(LIB_OBJS) $(OBJ)/main.o $(GUI_OBJS)
	$(CXX) $^ $$(pkg-config --libs glfw3 gl) -pthread -ldl -lm $(STRIP) -o $@

test: $(TEST_PROGRAM)
	CHABLIS_ASSETS=$${CHABLIS_ASSETS:-"$(CURDIR)/assets"} $(TEST_PROGRAM)

$(TEST_PROGRAM): $(LIB_OBJS) $(TEST_OBJS) $(OBJ)/gui/audio.o $(OBJ)/gui/sound_library.o
	$(CXX) $^ -o $@ -pthread -ldl -lm

clean:
	rm -rf $(PROGRAM) dist $(TEST_PROGRAM)

.PHONY: test clean stamp
