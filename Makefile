CXX ?= g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wshadow -Werror -Iinclude
ifeq ($(DEBUG),1)
CXXFLAGS += -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
else
CXXFLAGS += -O2
endif

EMXX ?= em++
CLANG_FORMAT ?= clang-format
FORMAT_SRCS := src/qm.cpp src/main.cpp src/test.cpp src/bind.cpp include/qm.hpp

.PHONY: all test wasm clean serve format

all: kmviz kmviz_test

kmviz: src/qm.cpp src/main.cpp include/qm.hpp
	$(CXX) $(CXXFLAGS) src/qm.cpp src/main.cpp -o $@

kmviz_test: src/qm.cpp src/test.cpp include/qm.hpp
	$(CXX) $(CXXFLAGS) src/qm.cpp src/test.cpp -o $@

test: kmviz_test
	./kmviz_test

docs/kmviz.js: src/qm.cpp src/bind.cpp include/qm.hpp
	$(EMXX) -std=c++20 -O2 -Iinclude src/qm.cpp src/bind.cpp \
		--bind \
		-s MODULARIZE=1 \
		-s EXPORT_NAME=createKmviz \
		-s EXPORT_ES6=0 \
		-s ENVIRONMENT=web,node \
		-s ALLOW_MEMORY_GROWTH=1 \
		-s FILESYSTEM=0 \
		-o docs/kmviz.js

wasm: docs/kmviz.js

serve: docs/kmviz.js
	cd docs && python3 -m http.server 8000

format:
	$(CLANG_FORMAT) -i $(FORMAT_SRCS)

clean:
	rm -f kmviz kmviz_test src/*.o
