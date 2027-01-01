PREFIX ?= $(HOME)/.local

test:
	tests/test.sh

install:
	install -Dm755 catberry-olive $(DESTDIR)$(PREFIX)/bin/catberry-olive

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/catberry-olive

.PHONY: test install uninstall
