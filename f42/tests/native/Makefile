# Invoked from the output directory by debugger-test.sh.
app := $(ROOT)/app/src/main/cpp
common := $(ROOT)/../shared
stubs := $(common)/test/native/host-stubs
vpath %.c $(ROOT)/tests/native $(common)/test/native $(common)/cpp $(app)/core

sanitize := -pthread -fsanitize=address,undefined
flags := -std=gnu11 -g -O1 -w -UNDEBUG -DEMUXX=42 $(sanitize) -fno-sanitize-recover=all \
         -include "$(stubs)/host-prelude.h" -I"$(stubs)" -I"$(JAVA_HOME)/include" \
         -I"$(JAVA_HOME)/include/linux" -I"$(app)/core" -Iinclude \
         -I"$(common)/cpp/win32" -I"$(common)/cpp" -I"$(app)"

.PHONY: all
all: test_app_jni test_bmp_rle test_debugger_jni test_lcd_hold test_on_release

test_debugger_jni: test_debugger_jni.o android-debugger.o engine.o disasm.o dismem.o
test_bmp_rle: test_bmp_rle.o bmp-rle.o
test_lcd_hold: test_lcd_hold.o

# Keep only the app entry points under test. The rest need the Android runtime.
test_app_jni.o: flags += -ffunction-sections -fdata-sections
test_app_jni: test_app_jni.o
test_app_jni: link_flags := -Wl,--gc-sections

test_app_jni test_bmp_rle test_debugger_jni test_lcd_hold:
	$(CC) $(sanitize) $(link_flags) -o $@ $^

# The processor as the app builds it, some hundred million instructions: optimized, without the sanitizers.
on := test_on_release fetch mops opcodes timer keyboard win32-layer win32-string picture-swap
on_flags := $(filter-out -O1 $(sanitize) -fno-sanitize-recover=all,$(flags)) -O2 -pthread -DNEW_WIN32_SOUND_ENGINE -DNP_FACE_EMBED \
            -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID -ffunction-sections -fdata-sections
test_on_release: $(on:%=on-%.o)
	$(CC) -pthread -Wl,--gc-sections -o $@ $^ -lm
on-%.o: %.c toolchain $(ROOT)/tests/native/Makefile
	$(CC) $(on_flags) -MMD -MP -c -o $@ "$<"

%.o: %.c toolchain $(ROOT)/tests/native/Makefile
	$(CC) $(flags) -MMD -MP -c -o $@ "$<"

-include $(wildcard *.d)
