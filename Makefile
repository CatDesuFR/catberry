PREFIX ?= $(HOME)/.local
CXX ?= g++
WINCXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -Wall -Wextra
VERSION := $(shell sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD)
DEFS = -DOLIVE_VERSION='"$(VERSION)"'
# The ready-made programs: packaging/files.sh files
FILES ?= files
DIST = dist/catberry-olive-windows

all: catberry-olive

catberry-olive: olive.cpp packaging/arch/PKGBUILD
	$(CXX) $(CXXFLAGS) -std=c++17 $(DEFS) $(LDFLAGS) olive.cpp -o $@

test: catberry-olive
	tests/test.sh

have-files:
	@test -f $(FILES)/linux/larpcity-launcher && test -f $(FILES)/windows/larpcity-launcher.exe || \
		{ echo "The ready-made programs are not in $(FILES): run packaging/files.sh $(FILES)"; exit 1; }

install: catberry-olive have-files
	install -Dm755 catberry-olive $(DESTDIR)$(PREFIX)/bin/catberry-olive
	install -Dm755 build.sh $(DESTDIR)$(PREFIX)/share/catberry-olive/build.sh
	install -Dm644 olive.patch $(DESTDIR)$(PREFIX)/share/catberry-olive/olive.patch
	rm -rf $(DESTDIR)$(PREFIX)/share/catberry-olive/files
	cp -r $(FILES)/linux $(DESTDIR)$(PREFIX)/share/catberry-olive/files
	install -Dm644 README.md $(DESTDIR)$(PREFIX)/share/doc/catberry-olive/README.md
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/catberry-olive
	rm -rf $(DESTDIR)$(PREFIX)/share/catberry-olive $(DESTDIR)$(PREFIX)/share/doc/catberry-olive $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive

# dist/catberry-olive-windows.zip, needs MinGW-w64
windows: have-files
	rm -rf $(DIST) $(DIST).zip && mkdir -p $(DIST)
	$(WINCXX) $(CXXFLAGS) -std=c++17 -municode -static -s $(DEFS) olive.cpp -o $(DIST)/catberry-olive.exe
	cp -r $(FILES)/windows $(DIST)/catberry-olive-files.tmp
	mkdir $(DIST)/catberry-olive-files && mv $(DIST)/catberry-olive-files.tmp $(DIST)/catberry-olive-files/files
	cp olive.patch LICENSE README.md $(DIST)/catberry-olive-files/
	cd dist && zip -qr catberry-olive-windows.zip catberry-olive-windows

clean:
	rm -rf catberry-olive dist

.PHONY: all test have-files install uninstall windows clean
