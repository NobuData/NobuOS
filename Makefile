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
DEFS   := $(if $(TESTS)$(DEMO)$(DRAG)$(PAGE),-DTESTS) $(if $(CRASH),'-DCRASH="$(CRASH)"') $(if $(FAULT_ADDR),-DFAULT_ADDR=$(FAULT_ADDR)UL -DFAULT_BITS=$(FAULT_BITS) -DFAULT_PASS=$(or $(FAULT_PASS),1))
comma  := ,
ADEFS  := $(if $(FAULT_LOW),-Wa$(comma)--defsym$(comma)FAULT_LOW=$(FAULT_LOW))

ARCH   := -m68000 -fno-pic -no-pie -fno-leading-underscore
CFLAGS := $(ARCH) -Wa,--register-prefix-optional -std=gnu11 -O2 -flto -fomit-frame-pointer -ffreestanding \
          -fno-stack-protector -fno-tree-loop-distribute-patterns \
          -fno-asynchronous-unwind-tables --param=min-pagesize=0 -Wall -Wextra -Wno-unused-value
AFLAGS := $(ARCH) -Wa,--register-prefix-optional
OBJS   := $(addprefix $(B)/,boot.o video.o memtest.o except.o irq.o traps.o blit.o \
          keyboard.o console.o bconio.o \
          ramtest.o system.o crash.o $(if $(TESTS),calls.o console-test.o blit-test.o cpufill.o cpucopy.o cputext.o) $(if $(DEMO),demo.o cpufill.o) $(if $(DRAG),drag.o cpucopy.o) \
          $(if $(PAGE),page.o cputext.o))

$(B)/nobuos.img: $(B)/nobuos.elf
	$(CROSS)objcopy -O binary -j .text --gap-fill 0xFF --pad-to 0xE40000 $< $@
	@$(CROSS)size $<

# libgcc is deliberately not linked: distributions build it for the 68020.
$(B)/nobuos.elf: $(OBJS) src/rom.ld
	$(CC) $(CFLAGS) -nostdlib -static -Wl,--build-id=none,-z,noexecstack -T src/rom.ld -o $@ $(OBJS)

$(B)/%.o: src/%.s src/hw.inc build/tables.inc | $(B)
	$(CC) $(AFLAGS) $(ADEFS) -c $< -o $@

$(B)/console-test.o: test/console.c test/trap.h src/boot.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
	$(CC) $(CFLAGS) -fno-lto -S $< -o $(B)/console-test.lst
	@! grep -nE '\.[wl] .*[^0-9][0-9]*[13579]\(%(sp|fp)' $(B)/console-test.lst

$(B)/blit-test.o: test/blit.c src/boot.h | $(B)
	$(CC) $(CFLAGS) $(if $(BENCH),-DBENCH) -c $< -o $@

$(B)/page.o: test/page.c src/boot.h | $(B)
	$(CC) $(CFLAGS) -DPAGE=$(PAGE) -c $< -o $@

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
	@# GCC 14 can clear a small odd-sized local array with a word write at an
	@# odd address, which a 68000 cannot do.  Give such arrays an even size.
	@! grep -nE '\.[wl] .*[^0-9][0-9]*[13579]\(%(sp|fp)' $(B)/$*.lst || \
	    { echo "$<: word access at an odd stack address"; exit 1; }

build/tables.inc: tools/mktables.py tools/font8x8.txt tools/font8x16.txt
	python3 $<

$(B):
	mkdir -p $@

# The same system call tests as a program for any TOS: writes RESULT.TXT
tos-test: build/calltest.prg
build/calltest.prg: test/calls.c test/trap.h test/start.s tools/mkprg.py | $(B)
	$(CC) $(AFLAGS) -c test/start.s -o build/start.o
	$(CC) $(filter-out -flto,$(CFLAGS)) -DPROGRAM -c test/calls.c -o build/calls-prg.o
	python3 tools/mkprg.py $(CROSS) $@ build/start.o build/calls-prg.o

run: $(B)/nobuos.img
	hatari --machine ste --memsize 4 --tos $< --patch-tos off

clean:
	rm -rf build
.PHONY: run clean tos-test
