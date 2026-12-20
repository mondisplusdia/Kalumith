CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
LDLIBS ?= -lncursesw -pthread

all: mainmenu

mainmenu: mainmenu.cpp
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f mainmenu

.PHONY: all clean
