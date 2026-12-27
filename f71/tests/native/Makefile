# Host build of the test of the display line (line-seen.h), of the taken keys (keys-taken.h) and of the timer test: the core's timer.c as the app builds it, with a clock of the test's own.
#   make -C tests/native            build and run (ASan + UBSan)
ROOT    := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CORE    := $(ROOT)/vendor/emu71plus
COMMON  := $(ROOT)/../shared
OUT     ?= $(ROOT)/build/native-test
CC      ?= cc
JAVA_HOME ?= $(abspath $(dir $(realpath $(shell command -v javac)))/..)
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS  ?= -O1 -g
TIMERDEFS ?= -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID
INCLUDES := -include $(COMMON)/test/native/host-stubs/host-prelude.h -I$(COMMON)/test/native/host-stubs -I$(JAVA_HOME)/include -I$(JAVA_HOME)/include/linux \
	-I$(COMMON)/cpp/win32 -I$(COMMON)/cpp -I$(ROOT)/app/src/main/cpp/win32 -I$(OUT)/core -I$(CORE) -I$(ROOT)/app/src/main/cpp

.PHONY: check
check: $(OUT)/test_timer_late $(OUT)/test_line_seen $(OUT)/test_keys_taken $(OUT)/test_face_picture $(OUT)/test_paste $(OUT)/test_load_wait
	$(OUT)/test_timer_late
	$(OUT)/test_line_seen
	$(OUT)/test_keys_taken
	$(OUT)/test_paste
	$(OUT)/test_load_wait
	$(OUT)/test_face_picture $(wildcard $(ROOT)/app/src/main/assets/calculators/*adaptive*.face)

# The picture of the Adaptive faceplates, with the core's facewin.c and the renderer; optimized, it draws whole faces.
$(OUT)/test_face_picture: $(COMMON)/test/native/test_face_picture.c $(wildcard $(CORE)/*.C $(CORE)/*.H $(CORE)/face/*)
	mkdir -p $(OUT)/core-face
	for f in $(notdir $(wildcard $(CORE)/*.H)) FACEWIN.C FACE.C SCALE.C; do cp "$(CORE)/$$f" "$(OUT)/core-face/$$(echo $$f | tr A-Z a-z)"; done
	cp $(CORE)/EMU71.H $(OUT)/core-face/Emu71.h
	$(CC) -std=gnu11 -w -O2 -g $(SAN) -DEMUXX=71 -DNDEBUG $(TIMERDEFS) -DNP_FACE_EMBED -I$(OUT)/core-face $(INCLUDES) -ffunction-sections -fdata-sections \
		$< $(OUT)/core-face/face.c $(OUT)/core-face/scale.c $(CORE)/face/np_face.c $(CORE)/face/np_face_raster.c -Wl,--gc-sections -lm -o $@

$(OUT)/test_keys_taken: test_keys_taken.c $(ROOT)/app/src/main/cpp/keys-taken.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -Wall -Wextra -Werror $(CFLAGS) $(SAN) -I$(ROOT)/app/src/main/cpp test_keys_taken.c -o $@

$(OUT)/test_line_seen: test_line_seen.c $(ROOT)/app/src/main/cpp/line-seen.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -Wall -Wextra -Werror $(CFLAGS) $(SAN) -I$(ROOT)/app/src/main/cpp test_line_seen.c -o $@

# The names of the core's files as its sources spell them (plus-core.cmake).
$(OUT)/test_timer_late: test_timer_late.c $(wildcard $(CORE)/*.C $(CORE)/*.H)
	mkdir -p $(OUT)/core
	for f in $(notdir $(wildcard $(CORE)/*.H)) TIMER.C; do cp "$(CORE)/$$f" "$(OUT)/core/$$(echo $$f | tr A-Z a-z)"; done
	cp $(CORE)/EMU71.H $(OUT)/core/Emu71.h
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) -DEMUXX=71 -DNDEBUG $(TIMERDEFS) $(INCLUDES) -ffunction-sections -fdata-sections \
		test_timer_late.c -Wl,--gc-sections -o $@

# The timer target prepares the lowercase core headers.
$(OUT)/test_paste: test_paste.c $(ROOT)/app/src/main/cpp/android-loadprog.c $(ROOT)/app/src/main/cpp/paste-text.h | $(OUT)/test_timer_late
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) -DEMUXX=71 -DNDEBUG $(TIMERDEFS) $(INCLUDES) -ffunction-sections -fdata-sections \
		test_paste.c $(ROOT)/app/src/main/cpp/android-loadprog.c -Wl,--gc-sections -o $@

# loadprog.c of the core with the keys and the waits of the app, for a calculator of the test's own
$(OUT)/test_load_wait: test_load_wait.c $(ROOT)/app/src/main/cpp/android-paste.c $(ROOT)/app/src/main/cpp/keys-taken.h $(CORE)/LOADPROG.C | $(OUT)/test_timer_late
	cp $(CORE)/LOADPROG.C $(OUT)/core/loadprog.c
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) -DEMUXX=71 -DNDEBUG $(TIMERDEFS) $(INCLUDES) -I$(OUT) -ffunction-sections -fdata-sections \
		test_load_wait.c -Wl,--gc-sections -o $@
