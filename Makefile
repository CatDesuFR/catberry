PREFIX ?= $(HOME)/.local

test:
	tests/test.sh

install:
	install -Dm755 catberry-olive $(DESTDIR)$(PREFIX)/bin/catberry-olive
	install -Dm755 build.sh $(DESTDIR)$(PREFIX)/share/catberry-olive/build.sh
	install -Dm644 olive.patch $(DESTDIR)$(PREFIX)/share/catberry-olive/olive.patch
	install -Dm644 README.md $(DESTDIR)$(PREFIX)/share/doc/catberry-olive/README.md
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/catberry-olive
	rm -rf $(DESTDIR)$(PREFIX)/share/catberry-olive $(DESTDIR)$(PREFIX)/share/doc/catberry-olive $(DESTDIR)$(PREFIX)/share/licenses/catberry-olive

.PHONY: test install uninstall
