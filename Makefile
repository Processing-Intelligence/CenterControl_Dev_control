

ROOT      := $(CURDIR)
CONTROL   := $(ROOT)/control
THIRD_LIB := $(ROOT)/thirdparty/lib
BUILD     := $(CONTROL)/build
TARGET    := $(BUILD)/CenterControlInterface
JOBS      := $(shell nproc)

.PHONY: help setup fixlibs configure build run clean

help:
	@echo "可用目标:"
	@echo "  make setup     install gcc and cmake"
	@echo "  make fixlibs  construct soft link with MvCameraControl"
	@echo "  make build    config and compile"
	@echo "  make run      run executable file"
	@echo "  make clean    rm build"


setup:
	sudo apt update
	sudo apt install -y build-essential cmake gdb


fixlibs:
	@cd $(THIRD_LIB) && for f in lib*.so.*; do \
		[ -f "$$f" ] || continue; \
		base="$${f%%.so.*}.so"; \
		if [ ! -e "$$base" ]; then \
			echo "construct link: $$base -> $$f"; \
			ln -s "$$f" "$$base"; \
		fi; \
	done

configure: fixlibs
	cmake -S $(CONTROL) -B $(BUILD) -DCMAKE_BUILD_TYPE=Debug

build: configure
	cmake --build $(BUILD) -j$(JOBS)