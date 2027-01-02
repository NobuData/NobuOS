# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The NobuOS Authors
# NobuOS.  Any m68k GNU toolchain works, e.g. CROSS=m68k-elf- GCCVER=
CROSS  ?= m68k-linux-gnu-
GCCVER ?= -14
CC     := $(CROSS)gcc$(GCCVER)
B      ?= build

# Fault injection for testing the test, e.g.
#   make B=build/bad FAULT_ADDR=0x2A1234 FAULT_BITS=0x0400 [FAULT_PASS=n]
#   make B=build/low FAULT_LOW=0x0001
# Other test builds:
#   make B=build/test TESTS=1               run the system call tests at boot
#   make B=build/bench TESTS=1 BENCH=1      also check the CPU fill used as a baseline
#   make B=build/crash CRASH=illegal        execute one instruction and crash
#   make B=build/demo DEMO=blit_fill        draw 400 windows; or DEMO=cpu_fill
#   make B=build/drag DRAG=blit_copy        drag a window; or DRAG=cpu_copy
#   make B=build/page PAGE=blit_text        print 100 pages; or PAGE=cpu_text
#   make B=build/bench PROGRAM=bench        time the system calls
#   make B=build/list LIST=strings          scroll 200 lines; or LIST=letters
DEFS   := $(if $(TESTS)$(DEMO)$(DRAG)$(PAGE)$(LIST),-DTESTS) $(if $(CRASH),'-DCRASH="$(CRASH)"') $(if $(FAULT_ADDR),-DFAULT_ADDR=$(FAULT_ADDR)UL -DFAULT_BITS=$(FAULT_BITS) -DFAULT_PASS=$(or $(FAULT_PASS),1))
comma  := ,
ADEFS  := $(if $(FAULT_LOW),-Wa$(comma)--defsym$(comma)FAULT_LOW=$(FAULT_LOW))

ARCH   := -m68000 -fno-pic -no-pie -fno-leading-underscore
CFLAGS := $(ARCH) -Wa,--register-prefix-optional -std=gnu11 -O2 -flto -fomit-frame-pointer -ffreestanding \
          -fno-stack-protector -fno-store-merging -fno-tree-loop-distribute-patterns \
          -fno-asynchronous-unwind-tables --param=min-pagesize=0 -Wall -Wextra -Wno-unused-value
AFLAGS := $(ARCH) -Wa,--register-prefix-optional
# Files that call each other stand together: short branches reach 32 KB.
OBJS   := $(addprefix $(B)/,boot.o video.o memtest.o except.o blit.o vdi.o shapes.o line.o mouse.o gem.o traps.o irq.o \
          keyboard.o console.o bconio.o memory.o process.o files.o cache.o hard.o floppy.o clock.o text.o programs.o \
          aes.o objects.o resources.o menu.o forms.o settings.o selector.o windows.o shell.o \
          ramtest.o system.o crash.o $(if $(TESTS),calls.o console-test.o programs-test.o child.o vdi-test.o files-test.o events-test.o trees-test.o menus-test.o asking-test.o frames-test.o beside-test.o launch-test.o copying-test.o formatting-test.o blit-test.o cpufill.o cpucopy.o cputext.o) $(if $(DEMO),demo.o cpufill.o) $(if $(DRAG),drag.o cpucopy.o) \
          $(if $(PAGE),page.o cputext.o) $(if $(LIST),list.o))

$(B)/nobuos.img: $(B)/nobuos.elf $(if $(TESTS),$(B)/test.st)
	$(CROSS)objcopy -O binary -j .text --gap-fill 0xFF --pad-to 0xE40000 $< $@
	@$(CROSS)size $<

# libgcc is deliberately not linked: distributions build it for the 68020.
#
# The Linux compilers ignore the 68000's alignment rule, whatever -mstrict-align
# says: setting four chars in a row can become one long write at an odd address.
# -fno-store-merging avoids most of it.  This check fails the build on the rest, as
# far as the offsets show it; make the array a multiple of four long, or align it.
ODD    := '\.[wl][[:space:]](.*,)?-?[0-9]*[13579]\(%|\.[wl][[:space:]](.*,)?\(?[A-Za-z_.][A-Za-z_.0-9]*\+[0-9]*[13579](,|\)|$$)'
$(B)/nobuos.elf: $(OBJS) src/rom.ld
	@rm -f $@.ltrans*.s
	$(CC) $(CFLAGS) -save-temps=obj -nostdlib -static -Wl,--build-id=none,-z,noexecstack -T src/rom.ld -o $@ $(OBJS)
	@ls $@.ltrans*.s >/dev/null && ! grep -nE $(ODD) $@.ltrans*.s || \
	    { rm -f $@; echo "word access at an odd address, or no compiler output to check"; exit 1; }
	@# A static C function with the name of an assembly routine would silently take its calls.
	@$(CROSS)nm -g --defined-only $(filter $(patsubst src/%.s,$(B)/%.o,$(wildcard src/*.s)),$(OBJS)) | awk '$$2 ~ /[TtBbCc]/ {print $$3}' | sort -u > $@.names
	@! sed -nE 's/^([A-Za-z_][A-Za-z_0-9]*):.*/\1/p' $@.ltrans*.s | sort -u | comm -12 - $@.names | grep . || \
	    { rm -f $@; echo "the names above exist twice, in C and in assembly"; exit 1; }

$(B)/%.o: src/%.s src/hw.inc src/vdi.inc build/tables.inc | $(B)
	$(CC) $(AFLAGS) $(ADEFS) -c $< -o $@

$(B)/console-test.o: test/console.c test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/blit-test.o: test/blit.c test/draw.h src/boot.h | $(B)
	$(CC) $(CFLAGS) $(if $(BENCH),-DBENCH) -c $< -o $@

$(B)/page.o: test/page.c src/boot.h | $(B)
	$(CC) $(CFLAGS) -DPAGE=$(PAGE) -c $< -o $@

$(B)/list.o: test/list.c test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -DLIST=$(LIST) -c $< -o $@

$(B)/drag.o: test/drag.c src/boot.h | $(B)
	$(CC) $(CFLAGS) -DDRAG=$(DRAG) -c $< -o $@

$(B)/demo.o: test/demo.c src/boot.h | $(B)
	$(CC) $(CFLAGS) -DDEMO=$(DEMO) -c $< -o $@

$(B)/%.o: test/%.s src/hw.inc | $(B)
	$(CC) $(AFLAGS) -c $< -o $@

$(B)/%.o: test/%.c test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/%.o: src/%.c src/boot.h | $(B)
	$(CC) $(CFLAGS) $(DEFS) -c $< -o $@
	@# Fail if the flags ever let a post-68000 instruction through.
	$(CC) $(CFLAGS) $(DEFS) -fno-lto -S $< -o $(B)/$*.lst
	$(CROSS)as -m68000 --register-prefix-optional $(B)/$*.lst -o /dev/null

$(B)/programs-test.o: test/programs.c test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/vdi-test.o: test/vdi.c test/draw.h programs/vdi.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/trees-test.o: test/trees.c test/draw.h programs/objects.h programs/aes.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/menus-test.o: test/menus.c programs/objects.h programs/aes.h programs/page.h test/script.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/asking-test.o: test/asking.c programs/objects.h programs/aes.h test/script.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/frames-test.o: test/frames.c test/draw.h test/child.h programs/objects.h programs/vdi.h programs/aes.h test/script.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/beside-test.o: test/beside.c test/child.h programs/aes.h test/script.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/copying-test.o: test/copying.c programs/copy.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/formatting-test.o: test/formatting.c programs/format.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/launch-test.o: test/launch.c programs/settings.h test/child.h programs/objects.h programs/aes.h test/script.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/events-test.o: test/events.c test/script.h programs/aes.h programs/page.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/files-test.o: test/files.c test/child.h test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

# The disk the file tests read
$(B)/test.st: tools/testdisk.py tools/mkrsc.py tools/icons.txt tools/mkdisk.py tools/mkhard.py $(B)/child.prg $(B)/guest.acc
	python3 tools/testdisk.py $@ $(B)/child.prg $(B)/guest.acc
	python3 tools/mkhard.py $@.h0 $@.h1

$(B)/child.o: $(B)/child.prg | $(B)
	printf '.section .rodata\n.globl child\n.balign 4\nchild: .incbin "$<"\n' | $(CROSS)as -m68000 - -o $@

# A program in the ROM image, ready to be loaded into memory.
PROGRAM ?= desktop
$(B)/programs.o: $(B)/$(PROGRAM).prg | $(B)
	printf '.section .rodata\n.globl rom_program\n.balign 4\nrom_program: .incbin "$<"\n' | $(CROSS)as -m68000 - -o $@

# What programs/show.c loads
$(B)/%.rsc: tools/mkrsc.py tools/icons.txt | $(B)
	python3 tools/mkrsc.py $@

# The desktop has its pictures and menus inside.
$(B)/desktop.prg: $(B)/desktop.rsc programs/copy.h programs/format.h programs/settings.h

vpath %.c programs test
$(B)/%.prg: %.c programs/start.s programs/vdi.h programs/aes.h programs/objects.h programs/page.h test/trap.h tools/mkprg.py | $(B)
	$(CC) $(AFLAGS) -c programs/start.s -o $(B)/start-prg.o
	$(CC) $(filter-out -flto,$(CFLAGS)) -fno-reorder-functions -S $< -o $(B)/$*-prg.s
	@! grep -nE $(ODD) $(B)/$*-prg.s || { echo "$<: word access at an odd address"; exit 1; }
	$(CROSS)as -m68000 -I $(B) --register-prefix-optional $(B)/$*-prg.s -o $(B)/$*-prg.o
	python3 tools/mkprg.py $(CROSS) $@ $(B)/start-prg.o $(B)/$*-prg.o

# A desk accessory: only its start is another one
$(B)/%.acc: %.c programs/accstart.s programs/vdi.h programs/aes.h programs/objects.h programs/page.h test/trap.h tools/mkprg.py | $(B)
	$(CC) $(AFLAGS) -c programs/accstart.s -o $(B)/start-acc.o
	$(CC) $(filter-out -flto,$(CFLAGS)) -fno-reorder-functions -S $< -o $(B)/$*-acc.s
	@! grep -nE $(ODD) $(B)/$*-acc.s || { echo "$<: word access at an odd address"; exit 1; }
	$(CROSS)as -m68000 --register-prefix-optional $(B)/$*-acc.s -o $(B)/$*-acc.o
	python3 tools/mkprg.py $(CROSS) $@ $(B)/start-acc.o $(B)/$*-acc.o

build/tables.inc: tools/mktables.py tools/mouse.txt tools/logo.txt tools/alerts.txt tools/font6x6.txt tools/font8x8.txt tools/font8x16.txt
	python3 $<

$(B):
	mkdir -p $@

# The test suite: the tests as programs for any TOS, each saving its log.
# They go into the TESTS folder of the hard disk image (web/build.sh).
PCFLAGS := $(filter-out -flto,$(CFLAGS)) -DPROGRAM -Wno-maybe-uninitialized -Wno-unused-function -Wno-unused-variable -fno-strict-aliasing
suite: build/suite/CALLS.TOS build/suite/VDI.TOS build/suite/FILES.TOS build/suite/AES.TOS build/suite/CHILD.PRG build/suite/TEST.RSC
build/suite:
	mkdir -p $@
build/suite/start.o: test/start.s | build/suite
	$(CC) $(AFLAGS) -c $< -o $@
build/suite/tables.o: test/tables.s build/tables.inc | build/suite
	$(CC) $(AFLAGS) -c $< -o $@
build/suite/%.o: test/%.c test/log.h test/draw.h test/trap.h test/child.h test/script.h programs/objects.h programs/vdi.h programs/aes.h programs/page.h src/boot.h | build/suite
	$(CC) $(PCFLAGS) -S $< -o build/suite/$*.s
	@! grep -nE $(ODD) build/suite/$*.s || { echo "$<: word access at an odd address"; exit 1; }
	$(CROSS)as -m68000 --register-prefix-optional build/suite/$*.s -o $@
build/suite/CALLS.TOS: build/suite/start.o build/suite/calls.o tools/mkprg.py
	python3 tools/mkprg.py $(CROSS) $@ build/suite/start.o build/suite/calls.o
build/suite/FILES.TOS: $(addprefix build/suite/,start.o filesprog.o files.o) tools/mkprg.py
	python3 tools/mkprg.py $(CROSS) $@ $(filter %.o,$^)
build/suite/AES.TOS: $(addprefix build/suite/,start.o aesprog.o events.o menus.o asking.o frames.o trees.o vdi.o blit.o tables.o) tools/mkprg.py
	python3 tools/mkprg.py $(CROSS) $@ $(filter %.o,$^)
# A resource file they load
build/suite/TEST.RSC: tools/testdisk.py tools/mkrsc.py tools/icons.txt | build/suite
	python3 tools/testdisk.py $@
# A program the AES tests start
build/suite/CHILD.PRG: build/child.prg | build/suite
	cp $< $@
build/suite/VDI.TOS: $(addprefix build/suite/,start.o vdiprog.o vdi.o blit.o tables.o) tools/mkprg.py
	python3 tools/mkprg.py $(CROSS) $@ $(filter %.o,$^)

run: $(B)/nobuos.img
	hatari --machine ste --memsize 4 --tos $< --patch-tos off

clean:
	rm -rf build
.PHONY: run clean suite
