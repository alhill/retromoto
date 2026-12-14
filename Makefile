CC := gcc
PYTHON := python3

CORE_CFLAGS := -std=c11 -ffreestanding -mgeneral-regs-only -Wall -Wextra -Werror -Wpedantic -O2
PC_CFLAGS := -std=c11 -Wall -Wextra -Werror -O2

OFFICIAL_NAMES ?= 0
RELEASE ?= 0
ifeq ($(OFFICIAL_NAMES),1)
  PC_CFLAGS += -DRM_OFFICIAL_NAMES=1
  COMPILE_DATA_FLAGS := --official-names
else
  COMPILE_DATA_FLAGS :=
endif

NAMES_STAMP := build/.names_mode

HAVE_SDL2_DEV := $(shell pkg-config --exists sdl2 2>/dev/null && echo 1 || echo 0)
ifeq ($(HAVE_SDL2_DEV),1)
  PC_CFLAGS += -DHAVE_SDL2_DEV $(shell pkg-config --cflags sdl2)
  PC_LIBS := $(shell pkg-config --libs sdl2) -lm
else
  PC_LIBS := -ldl -lm
endif

CORE_SRCS := $(wildcard src/core/*.c)
CORE_OBJS := $(patsubst src/core/%.c,build/core/%.o,$(CORE_SRCS))

PC_SRCS := src/platform/pc/json_loader.c src/platform/pc/audio_pc.c src/platform/pc/save_pc.c src/platform/pc/controls_pc.c src/platform/pc/main_pc.c
PC_OBJS := $(patsubst src/platform/pc/%.c,build/pc/%.o,$(PC_SRCS))

.PHONY: all data md-assets megadrive check-core-purity check-megadrive test run clean FORCE

all: data build/retromoto

$(NAMES_STAMP): FORCE
	@mkdir -p $(dir $@)
	@echo "$(OFFICIAL_NAMES)" | cmp -s - $@ || echo "$(OFFICIAL_NAMES)" > $@

ASSET_PNGS := $(wildcard assets/sprites/player/*.png) $(wildcard assets/sprites/rival/*.png) $(wildcard assets/backgrounds/*.png) $(wildcard assets/props/*.png)

data: generated/static_data.h generated/static_data.c generated/static_sprites.h generated/static_sprites.c generated/version.h

generated/version.h: FORCE
	$(PYTHON) tools/gen_version.py --version-file VERSION --out $@ --release $(RELEASE)

md-assets: generated/md_assets.h generated/md_assets.c

generated/md_assets.h generated/md_assets.c: $(ASSET_PNGS) tools/compile_md_assets.py
	$(PYTHON) tools/compile_md_assets.py --assets-dir assets --out-dir generated

megadrive: data md-assets
	docker run --rm --entrypoint make --user "$$(id -u):$$(id -g)" -v "$(CURDIR):/src" -w /src ghcr.io/stephane-d/sgdk:latest -f src/platform/megadrive/Makefile.sgdk

generated/static_data.h generated/static_data.c: data/bikes.json data/pilots.json $(wildcard data/tracks/*.json) tools/compile_data.py $(NAMES_STAMP)
	$(PYTHON) tools/compile_data.py --check
	$(PYTHON) tools/compile_data.py --out-dir generated $(COMPILE_DATA_FLAGS)

generated/static_sprites.h generated/static_sprites.c: $(ASSET_PNGS) tools/compile_sprites.py
	$(PYTHON) tools/compile_sprites.py --assets-dir assets --out-dir generated

CORE_HDRS := $(wildcard src/core/*.h)

build/core/%.o: src/core/%.c $(CORE_HDRS) generated/static_sprites.h generated/version.h
	@mkdir -p $(dir $@)
	$(CC) $(CORE_CFLAGS) -c $< -o $@

build/core/static_sprites.o: generated/static_sprites.c generated/static_sprites.h src/core/sprites.h
	@mkdir -p $(dir $@)
	$(CC) $(CORE_CFLAGS) -c generated/static_sprites.c -o $@

build/pc/json_loader.o: src/platform/pc/json_loader.c $(CORE_HDRS) $(wildcard src/platform/pc/*.h) $(NAMES_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(PC_CFLAGS) -c $< -o $@

build/pc/%.o: src/platform/pc/%.c $(CORE_HDRS) $(wildcard src/platform/pc/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(PC_CFLAGS) -c $< -o $@

build/retromoto: $(CORE_OBJS) build/core/static_sprites.o $(PC_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CORE_OBJS) build/core/static_sprites.o $(PC_OBJS) $(PC_LIBS) -o $@

check-core-purity: generated/version.h
	@echo "[CHECK] Verifying src/core/ freestanding purity..."
	@if grep -rnE '\b(float|double|malloc|calloc|realloc|free|printf|fprintf)\b|<stdio\.h>|<stdlib\.h>|<string\.h>|<math\.h>' src/core/; then \
		echo "[ERROR] Forbidden floating-point or libc symbol in src/core/"; \
		exit 1; \
	fi
	@for f in $(CORE_SRCS); do \
		$(CC) $(CORE_CFLAGS) -c $$f -o /dev/null; \
	done
	@echo "[OK] src/core/ is 100% freestanding integer-only C11."

check-megadrive: data $(CORE_OBJS)
	@mkdir -p build/md
	$(CC) $(CORE_CFLAGS) -c generated/static_data.c -o build/md/static_data.o
	$(CC) $(CORE_CFLAGS) -c generated/static_sprites.c -o build/md/static_sprites.o
	$(CC) $(CORE_CFLAGS) -c src/platform/megadrive/main_md.c -o build/md/main_md.o
	@echo "[OK] Mega Drive SGDK skeleton compiles cleanly under freestanding integer-only C11."

build/test_core: data $(CORE_OBJS) build/core/static_sprites.o build/pc/json_loader.o tests/test_core.c generated/static_data.c
	@mkdir -p $(dir $@)
	$(CC) $(CORE_CFLAGS) -c generated/static_data.c -o build/core/static_data.o
	$(CC) $(PC_CFLAGS) tests/test_core.c $(CORE_OBJS) build/core/static_sprites.o build/core/static_data.o build/pc/json_loader.o -lm -o $@

test: check-core-purity check-megadrive build/test_core
	./build/test_core

run: all
	./build/retromoto

clean:
	rm -rf build generated out
