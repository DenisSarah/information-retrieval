CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -Wpedantic
BIN = ../build/hw02
SRC = $(wildcard src/*.cpp)
CORE = ../src/text.cpp ../src/index/index.cpp ../src/index/binary_io.cpp
HEADERS = $(wildcard include/*.hpp ../include/search/*.hpp) ../include/index/binary_io.hpp

$(BIN): $(SRC) $(CORE) $(HEADERS) Makefile
	mkdir -p ../build
	$(CXX) $(CXXFLAGS) -Iinclude -I../include $(SRC) $(CORE) -o $@

WEB = ../build/hw02-web
WEB_SRC = web/main.cpp src/rank.cpp src/storage.cpp src/blocks.cpp src/packing.cpp ../src/web/app.cpp ../src/web/http.cpp \
          ../src/web/urls.cpp ../src/cli/snippet.cpp ../src/import/json_record.cpp

$(WEB): $(WEB_SRC) $(CORE) $(HEADERS) $(wildcard ../include/web/*.hpp) ../include/import/json_record.hpp ../include/cli/output.hpp Makefile
	mkdir -p ../build
	$(CXX) $(CXXFLAGS) -Iinclude -I../include $(WEB_SRC) $(CORE) -pthread -lz -o $@

.PHONY: web
web: $(WEB)
	cd .. && ./build/hw02-web
