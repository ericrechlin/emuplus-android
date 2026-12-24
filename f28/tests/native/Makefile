# Host builds of the shared layer's tests (common/test/native): the debugger
# JNI test, android-debugger.c linked against the production core engine.c,
# disasm.c and dismem.c, and the RLE bitmap decoder test; stub Android headers.
#   make -C tests/native            build and run (ASan + UBSan)
#   make -C tests/native SAN=       build and run without sanitizers
ROOT    := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CPP     := $(ROOT)/app/src/main/cpp
COMMON  := $(ROOT)/../shared
OUT     ?= $(ROOT)/build/native-test
CC      ?= cc
JAVA_HOME ?= $(abspath $(dir $(realpath $(shell command -v javac)))/..)
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS  ?= -O1 -g
TIMERDEFS ?= -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID
DEFINES := -DEMUXX=28 -DNEW_WIN32_SOUND_ENGINE -DLODEPNG_NO_COMPILE_CRC -DSTG_NO_COMPILE_ENCODER
INCLUDES := -include $(COMMON)/test/native/host-stubs/host-prelude.h -I$(COMMON)/test/native/host-stubs -I$(JAVA_HOME)/include -I$(JAVA_HOME)/include/linux \
	-I$(CPP)/win32/case -I$(COMMON)/cpp/win32 -I$(CPP)/core -I$(CPP) -I$(COMMON)/cpp
SOURCES := $(COMMON)/test/native/test_debugger_jni.c $(COMMON)/cpp/android-debugger.c \
	$(CPP)/core/engine.c $(CPP)/core/disasm.c $(CPP)/core/dismem.c

.PHONY: check clean
check: $(OUT)/test_debugger_jni $(OUT)/test_bmp_rle $(OUT)/test_face_switch $(OUT)/test_timer_poll $(OUT)/test_face_picture $(OUT)/test_on_held
	$(OUT)/test_on_held
	$(OUT)/test_debugger_jni
	$(OUT)/test_bmp_rle
	$(OUT)/test_face_switch
	$(OUT)/test_timer_poll
	$(OUT)/test_face_picture $(wildcard $(ROOT)/app/src/main/assets/calculators/*adaptive*.face)

# The picture of the Adaptive faceplates, with the core's facewin.c and the renderer; optimized, it draws whole faces.
$(OUT)/test_face_picture: $(COMMON)/test/native/test_face_picture.c $(CPP)/core/facewin.c $(CPP)/core/face.c $(CPP)/core/scale.c $(wildcard $(CPP)/core/face/*)
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w -O2 -g $(SAN) $(DEFINES) $(TIMERDEFS) -DNP_FACE_EMBED -DNDEBUG $(INCLUDES) -ffunction-sections -fdata-sections \
		$< $(CPP)/core/face.c $(CPP)/core/scale.c $(CPP)/core/face/np_face.c $(CPP)/core/face/np_face_raster.c -Wl,--gc-sections -lm -o $@

# ON goes down and comes up when the calculator can see it: the core's keyboard.c with a clock of the test's own.
$(OUT)/test_on_held: $(COMMON)/test/native/test_on_held.c $(CPP)/core/keyboard.c $(CPP)/core/Emu28.h $(COMMON)/cpp/key-on.inc $(COMMON)/cpp/key-queue.inc
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) $(DEFINES) $(TIMERDEFS) $(INCLUDES) -ffunction-sections -fdata-sections \
		$< -Wl,--gc-sections -o $@

# Link just the face-switch path from the app's JNI bridge against a stub core.
$(OUT)/test_face_switch: test_face_switch.c $(CPP)/emu-jni.c $(CPP)/emu.h $(CPP)/core/Emu28.h $(COMMON)/cpp/win32-layer.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) $(DEFINES) $(INCLUDES) -ffunction-sections -fdata-sections \
		test_face_switch.c $(CPP)/emu-jni.c -Wl,--gc-sections -o $@

# The timer of the core as the app builds it, with a clock of the test's own.
$(OUT)/test_timer_poll: test_timer_poll.c $(CPP)/core/timer.c $(CPP)/core/Emu28.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) $(DEFINES) $(TIMERDEFS) $(INCLUDES) -ffunction-sections -fdata-sections \
		test_timer_poll.c -Wl,--gc-sections -o $@

# The shared RLE bitmap decoder against exact-size buffers.
$(OUT)/test_bmp_rle: $(COMMON)/test/native/test_bmp_rle.c $(COMMON)/cpp/bmp-rle.c $(COMMON)/cpp/bmp-rle.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) $(DEFINES) $(INCLUDES) $(COMMON)/test/native/test_bmp_rle.c $(COMMON)/cpp/bmp-rle.c -o $@

$(OUT)/test_debugger_jni: $(SOURCES) $(wildcard $(CPP)/*.h $(COMMON)/cpp/*.h $(CPP)/core/*.h $(CPP)/core/*.H)
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) $(DEFINES) $(INCLUDES) $(SOURCES) -o $@ -lpthread

clean:
	rm -rf $(OUT)
