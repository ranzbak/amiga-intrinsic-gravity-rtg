# The Bartman/Abyss "Amiga C/C++" VSCode extension brings the compiler.
TOOLS  ?= $(lastword $(wildcard $(HOME)/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux))
CROSS   = $(TOOLS)/opt/bin/m68k-amiga-elf-
CORE    = src/draw.c src/show.c src/player.c
HDR     = $(wildcard src/*.h)
WARN    = -Wall -Wextra -Wno-parentheses -Wno-sign-compare -Wno-misleading-indentation
M68K    = -m68060 -mhard-float -malign-int -mno-strict-align -Ofast -fsingle-precision-constant -nostdlib -fomit-frame-pointer \
          -fno-tree-loop-distribute-patterns -fno-jump-tables -Wno-pointer-sign -Wno-volatile-register-var -Wno-unused-parameter -Wno-array-bounds
BAD     = \s(fint\.|fintx|fmovecr|f[sd]?(sin|cos|tan|etox|log|mod|rem|scale|sgl)|(mul|div)[su]\.l .*,d[0-7],d[0-7]|movep)
HOST    = gcc -g -DHOST -ffast-math -fsingle-precision-constant $(WARN) src/host.c $(CORE) -lm

all: Intrinsic Intrinsic.info

# elf2hunk makes a far PC-relative jump an absolute one: LoadSeg then sends it astray
NEAR    = @! $(CROSS)objdump -r $< | grep R_68K_PC32 || { echo "$<: a jump that elf2hunk breaks"; false; }
# no instruction that a 68060 or 68080 leaves to software: fmovecr, sines and the like, 64 bit mul and div, movep
# (ammx.S is left out: objdump does not know its words; no jump tables, for it takes them for instructions)
Intrinsic: build/intrinsic.elf
	$(NEAR)
	@! $(CROSS)objdump -d $< | sed '/<am_[a-z]*>:$$/,/^$$/d' | grep -E '$(BAD)' || { echo "$<: not for a 68060"; false; }
	$(TOOLS)/elf2hunk $< $@ > /dev/null
build/intrinsic.elf: src/amiga.c src/ammx.S $(CORE) $(HDR) music/intrinsic.mod | build
	$(CROSS)gcc $(M68K) $(WARN) -g -flto -flto-partition=one -fwhole-program -Wl,--emit-relocs,-Ttext=0,-Map=build/intrinsic.map src/amiga.c src/ammx.S $(CORE) -o $@
Intrinsic.info: tools/mkicon.py | build
	python3 $<

build/host: src/host.c $(CORE) $(HDR) | build
	$(HOST) -O2 -o $@
build/host_san: src/host.c $(CORE) $(HDR) | build
	$(HOST) -O1 -fsanitize=address,undefined -fno-sanitize-recover -o $@

# a film of the whole show on the PC; HIRES=1 make preview: 1280x720
preview: build/host
	build/host 0 214.4 .04 | ffmpeg -loglevel error -y -f image2pipe -framerate 25 -c:v ppm -i - \
	  -f libopenmpt -i music/intrinsic.mod -c:v libx264 -threads 2 -crf 18 -pix_fmt yuv420p -c:a aac -b:a 192k -shortest build/intrinsic.mp4

test: build/host build/host_san
	tools/test.sh

dist: Intrinsic.zip
Intrinsic.zip: Intrinsic Intrinsic.info README.md LICENSE
	rm -rf build/dist $@; mkdir -p build/dist/Intrinsic
	cp Intrinsic Intrinsic.info README.md LICENSE build/dist/Intrinsic; cp build/Drawer.info build/dist/Intrinsic.info
	cd build/dist && zip -qrX9 ../../$@ Intrinsic.info Intrinsic
	@test `wc -c < $@` -le 880000 || { echo "$@: too large for a floppy"; rm $@; false; }     # an FFS floppy holds 886272 bytes
# a test of the AMMX loops for the Amiga, its report also on the serial line; see its source
build/Steps: tools/bench/steps.c tools/bench/steps.S tools/bench/steps_expected.h src/ammx.S src/ammx.h | build
	$(CROSS)gcc $(M68K) -w -g -flto -flto-partition=one -fwhole-program -Isrc -Wl,--emit-relocs,-Ttext=0 tools/bench/steps.c tools/bench/steps.S -o $@.elf
	$(subst $<,$@.elf,$(NEAR))
	$(TOOLS)/elf2hunk $@.elf $@ > /dev/null
build:
	mkdir -p $@
clean:
	rm -rf build Intrinsic Intrinsic.info Intrinsic.zip
.PHONY: all preview test dist clean
