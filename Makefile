# catberry-spotifyao: launches Spotify with spotifyao's add-on injected.
CXX ?= g++
WINCXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -Wall -Wextra
# json.hpp trips GCC's maybe-uninitialized false positive once inlined.
CXXFLAGS += -Wno-maybe-uninitialized
LDLIBS = -pthread
PREFIX ?= $(HOME)/.local

PROGRAM = catberry-spotifyao
.DEFAULT_GOAL := $(PROGRAM)
VERSION := $(shell sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD)
DEFS = -DSPOTIFYAO_VERSION='"$(VERSION)"' -isystem third_party
SRCS = $(wildcard src/*.cpp)
LIB_SRCS = $(filter-out src/main.cpp,$(SRCS))
HEADERS = $(wildcard src/*.h) src/addon_bundle.h
ADDON = $(wildcard addon/*.js addon/lib/*.js addon/*.css)
TEST_SRCS = $(wildcard tests/*.cpp)
WINDOWS_DIST = dist/$(PROGRAM)-windows
WINLIBS = -lws2_32 -lole32 -lshell32 -luuid -ladvapi32 -lcomdlg32

src/addon_bundle.h: $(ADDON) scripts/embed-addon.sh
	sh scripts/embed-addon.sh > $@

$(PROGRAM): $(SRCS) $(HEADERS) packaging/arch/PKGBUILD
	$(CXX) $(CXXFLAGS) -std=c++17 $(DEFS) $(SRCS) -o $@ $(LDLIBS)

# Unit tests: the C++ logic, then the add-on's pure logic with node.
test: $(LIB_SRCS) $(TEST_SRCS) $(HEADERS) tests/test.h
	$(CXX) $(CXXFLAGS) -std=c++17 $(DEFS) $(LIB_SRCS) $(TEST_SRCS) -o tests/run-tests $(LDLIBS)
	cd tests && ./run-tests
	@if ls tests/addon/*.test.mjs >/dev/null 2>&1; then node --test tests/addon/; fi

install: $(PROGRAM)
	install -Dm755 $(PROGRAM) $(DESTDIR)$(PREFIX)/bin/$(PROGRAM)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(PROGRAM)

windows: $(WINDOWS_DIST)/$(PROGRAM).exe $(WINDOWS_DIST)/install.bat $(WINDOWS_DIST)/uninstall.bat
	@if command -v zip >/dev/null; then \
		rm -f dist/$(PROGRAM)-windows.zip && cd dist && zip -qr $(PROGRAM)-windows.zip $(PROGRAM)-windows && \
		echo "Built dist/$(PROGRAM)-windows.zip"; \
	else echo "Built $(WINDOWS_DIST)/"; fi

$(WINDOWS_DIST)/$(PROGRAM).exe: $(SRCS) $(HEADERS) packaging/arch/PKGBUILD
	mkdir -p $(@D)
	$(WINCXX) $(CXXFLAGS) -std=c++17 -static -s -mwindows $(DEFS) $(SRCS) -o $@ $(WINLIBS)

$(WINDOWS_DIST)/%.bat: windows/%.bat
	mkdir -p $(@D)
	sed 's/\r*$$/\r/' $< > $@

clean:
	rm -f $(PROGRAM) tests/run-tests
	rm -rf dist

.PHONY: test install uninstall windows clean
