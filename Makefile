# catberry-chablis: a Roblox launcher and settings app (Linux: through Sober).
CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra
CXXFLAGS += -Wno-maybe-uninitialized
PREFIX ?= $(HOME)/.local

PROGRAM = catberry-chablis
.DEFAULT_GOAL := $(PROGRAM)
VERSION := $(shell sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD 2>/dev/null)
BUILD := $(shell git rev-parse --short HEAD 2>/dev/null || echo release)
FLAGS = -std=c++17 -isystem third_party -DCHABLIS_VERSION='"$(VERSION)"' -DCHABLIS_BUILD='"$(BUILD)"' -DCHABLIS_SHARE='"$(PREFIX)/share/catberry-chablis"'
OBJ = dist/obj
LIB_OBJS = $(patsubst src/%.cpp,$(OBJ)/%.o,$(filter-out src/main.cpp,$(wildcard src/*.cpp)))
TEST_OBJS = $(patsubst tests/%.cpp,$(OBJ)/tests/%.o,$(wildcard tests/*.cpp))
HEADERS = $(wildcard src/*.h gui/*.h tests/*.h)

$(OBJ)/%.o: src/%.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -c $< -o $@

$(OBJ)/tests/%.o: tests/%.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -c $< -o $@

test: tests/run-tests
	./tests/run-tests

tests/run-tests: $(LIB_OBJS) $(TEST_OBJS)
	$(CXX) $^ -o $@ -pthread -ldl

clean:
	rm -rf $(PROGRAM) dist tests/run-tests

.PHONY: test clean
