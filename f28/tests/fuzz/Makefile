# libFuzzer targets for the Android layer's parsers (clang required).
#   make -C tests/fuzz            build and fuzz each target for FUZZ_SECONDS (before a release)
#   make -C tests/fuzz replay     build and replay the fixed crash inputs only (tools/check.sh)
ROOT    := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CPP     := $(ROOT)/app/src/main/cpp
COMMON  := $(ROOT)/../shared
OUT     ?= $(ROOT)/build/fuzz
CLANG   ?= clang
comma   := ,
FUZZ_SECONDS ?= 60
JAVA_HOME ?= $(abspath $(dir $(realpath $(shell command -v javac)))/..)
FLAGS   := -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -w \
	-DEMUXX=28 -include $(COMMON)/test/native/host-stubs/host-prelude.h -I$(COMMON)/test/native/host-stubs -I$(JAVA_HOME)/include -I$(JAVA_HOME)/include/linux \
	-I$(CPP)/win32/case -I$(COMMON)/cpp/win32 -I$(CPP)/core -I$(CPP) -I$(COMMON)/cpp

#   make -C tests/fuzz replay-plain   the same replay with any C compiler
.PHONY: check replay replay-plain clean
check: $(OUT)/fuzz_rle_bmp
	mkdir -p $(OUT)/corpus-rle-bmp
	$(OUT)/fuzz_rle_bmp -max_total_time=$(FUZZ_SECONDS) -print_final_stats=1 $(OUT)/corpus-rle-bmp $(ROOT)/tests/fuzz/regressions/rle-bmp

replay: $(OUT)/fuzz_rle_bmp
	$(OUT)/fuzz_rle_bmp -runs=0 $(ROOT)/tests/fuzz/regressions/rle-bmp

replay-plain:
	mkdir -p $(OUT)
	$(CC) $(subst fuzzer$(comma),,$(FLAGS)) $(ROOT)/tests/fuzz/replay_main.c $(ROOT)/tests/fuzz/fuzz_rle_bmp.c $(COMMON)/cpp/bmp-rle.c -o $(OUT)/replay_rle_bmp
	$(OUT)/replay_rle_bmp $(ROOT)/tests/fuzz/regressions/rle-bmp/*

$(OUT)/fuzz_rle_bmp: fuzz_rle_bmp.c $(COMMON)/cpp/bmp-rle.c $(COMMON)/cpp/bmp-rle.h
	mkdir -p $(OUT)
	$(CLANG) $(FLAGS) $(ROOT)/tests/fuzz/fuzz_rle_bmp.c $(COMMON)/cpp/bmp-rle.c -o $@

clean:
	rm -rf $(OUT)
