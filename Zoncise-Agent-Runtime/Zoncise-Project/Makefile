CXX      := /usr/bin/g++
NCURSES_CFLAGS := $(shell pkg-config --cflags ncursesw 2>/dev/null || echo -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=600)
NCURSES_LIBS   := $(shell pkg-config --libs ncursesw 2>/dev/null || echo -lncursesw -ltinfo)
CXXFLAGS := -fdiagnostics-color=always -g -std=c++17 -finput-charset=UTF-8 -fexec-charset=UTF-8 -DCPPHTTPLIB_OPENSSL_SUPPORT -I. $(NCURSES_CFLAGS)
LDFLAGS  := -lssl -lcrypto -lpthread $(NCURSES_LIBS)
SRCS     := main.cpp modules/session/session.cpp \
            modules/tui/ui_text.cpp modules/tui/theme.cpp modules/agent/agent_text.cpp modules/agent/agent.cpp modules/tool-call-framework/tools.cpp modules/tool-call-framework/tools/bash/bash.cpp modules/tool-call-framework/tools/read_file/read_file.cpp modules/tool-call-framework/tools/write_file/write_file.cpp modules/tui/tui.cpp
OBJS     := $(patsubst %.cpp,build/obj/%.o,$(SRCS))
TARGET   := build/main

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@

build/obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf build/obj $(TARGET)

.PHONY: all clean
