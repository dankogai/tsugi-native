# Builds the translator: tsugi makes a module of it, which runs under wasmtime
# once, to translate itself. From then on it is a native program.
#
#   make              build/translate, which bin/tsugi-native runs
#   make test         the collector's own test, and tsugi's golden tests as
#                     native programs
#   make package      build/tsugi-native-PACKAGE.tar.gz, which a release has:
#                     what it takes to use it, with the translator built
#
# TSUGI is the command of a checkout of tsugi.

TSUGI ?= ../tsugi/bin/tsugi

all: build/translate

build/translate.wasm: $(wildcard src/*.tsugi)
	mkdir -p build
	$(TSUGI) build src/main.tsugi $@

build/translate.c: build/translate.wasm
	wasmtime run -O gc-heap-initial-size=1073741824 --dir . $< $< $@

build/translate: build/translate.c $(wildcard runtime/*.h) bin/tsugi-native
	bin/tsugi-native --c build/translate.c $@

test: build/translate
	bin/tsugi-native --c tests/collector.c build/collector
	build/collector
	TSUGI=$(TSUGI) sh tests/golden.sh

PACKAGE ?= $(shell uname -s)-$(shell uname -m)

# Without COPYFILE_DISABLE macOS puts files of its own beside each.
package: build/translate
	rm -rf build/package
	mkdir -p build/package/tsugi-native/build
	cp -R bin runtime README.md LICENSE build/package/tsugi-native
	cp build/translate build/package/tsugi-native/build
	COPYFILE_DISABLE=1 tar -C build/package -czf \
	  build/tsugi-native-$(PACKAGE).tar.gz tsugi-native

clean:
	rm -rf build

.PHONY: all test package clean
