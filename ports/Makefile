# The SDK, and programs built with it for A/UX 3: m68k-elf-gcc against our headers,
# linked against A/UX's shared C library and libaux. Written for macOS's make 3.81.
#
#   make                  the SDK and its test programs
#   make test-aux         the test programs, in A/UX in QEMU
#   make port-NAME        NAME/'s package, in build/packages/
#   make test-port-NAME   that, then installed with pkg and tested in A/UX
#   make test-toolchain   the gcc, gmake and gzip packages, installed with pkg in A/UX,
#                         building gzip 1.3.5 there from its source
#   make clean            all of build/ (downloads in dist/ are kept)

CC = m68k-elf-gcc
AR = m68k-elf-ar
PYTHON = python3 -I
TOOLS = ../tools
GCC_INCLUDE := $(shell $(CC) -print-file-name=include)
WARN = -Wall -Wextra -Wno-unused-parameter
CFLAGS = -m68020 -m68881 -Os -fno-asynchronous-unwind-tables $(WARN) \
	-nostdinc -isystem sdk/include -isystem $(GCC_INCLUDE) -MMD -MP
LDFLAGS = -nostdlib -static -T sdk/lib/aux.ld -Lsdk/lib -Wl,--build-id=none \
	-Wl,--no-warn-rwx-segments

# For tests in QEMU (tools/aux-run.py): a stock A/UX 3.1 disk image, or a 3.0.1 one from
# tools/make-301-disk.py (never changed: tests boot a clone), and a Quadra 800 ROM. Set
# AUX_DISK and AUX_ROM in local.mk at the top of the repository (ignored by git) or on
# make's command line.
-include ../local.mk
export AUX_DISK AUX_ROM

CRT0 = build/sdk/crt/crt0.o
LIBAUX_SRC = init stdio stdio-extra printf ctype malloc malloc-a0 exit string stdlib \
	signal unistd locale time env sys setjmp pwd ssp mman process exec strftime resource wchar wctype \
	open scanf
LIBAUX = build/sdk/libaux.a
LIBTERMCAP = build/sdk/libtermcap.a
SDK = $(CRT0) $(LIBAUX) $(LIBTERMCAP) sdk/lib/aux.ld sdk/lib/libc1_s.ld sdk/tools/elf2aout.py
TESTS = build/test/hello build/test/sdk
PTYRUN = build/test/ptyrun

all: sdk $(TESTS) $(PTYRUN)

sdk: $(SDK)

build/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(LIBAUX): $(LIBAUX_SRC:%=build/sdk/libaux/%.o)
	rm -f $@
	$(AR) rcs $@ $^

$(LIBTERMCAP): build/sdk/libtermcap/termcap.o
	rm -f $@
	$(AR) rcs $@ $^

build/test/%.elf: build/test/%.o $(SDK)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CRT0) $< $(LIBTERMCAP) $(LIBAUX) -lgcc

build/test/%: build/test/%.elf sdk/tools/elf2aout.py
	$(PYTHON) sdk/tools/elf2aout.py $< $@

test-aux: $(TESTS)
	$(PYTHON) $(TOOLS)/aux-run.py test/aux-test.sh $(TESTS)

port-%: sdk
	$(PYTHON) $(TOOLS)/build-port.py $*

test-port-%: sdk $(PTYRUN)
	$(PYTHON) $(TOOLS)/build-port.py --test $*

# The packages as this repository builds them, and what test/source names.
pkg_version = $(shell sed -n 's/^version //p' $(1)/+PKG)
TOOLCHAIN = $(foreach p,gcc gmake gzip,build/packages/$(p)-$(call pkg_version,$(p)).pkg) \
	dist/gzip_1.3.5.orig.tar.gz

test-toolchain: port-gcc port-gmake port-gzip
	$(MAKE) -C ../pkg build/aux/pkg
	$(PYTHON) $(TOOLS)/build-port.py --fetch test
	$(PYTHON) $(TOOLS)/aux-run.py -t 600 test/toolchain.sh ../pkg/build/aux/pkg $(TOOLCHAIN)

clean:
	rm -rf build

.PHONY: all sdk test-aux test-toolchain clean port-% test-port-%
.SECONDARY:

-include $(shell find build -name '*.d' 2>/dev/null)
