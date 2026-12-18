# Host tests for code that doesn't need Geode: make -C tests
CXX ?= c++
CXXFLAGS = -std=c++20 -Wall -Wextra -Werror -I../src

all: touch_test
	./touch_test

touch_test: touch_test.cpp ../src/gui/Touch.hpp
	$(CXX) $(CXXFLAGS) -o $@ touch_test.cpp

clean:
	rm -f touch_test
.PHONY: all clean
