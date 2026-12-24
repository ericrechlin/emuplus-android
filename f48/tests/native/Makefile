# Host build of the test of the 38G's display (lcd-hold38.h) and of the timer test: the core's timer.c as the app builds it, with a clock of the test's own.
#   make -C tests/native            build and run (ASan + UBSan)
ROOT    := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
CORE    := $(ROOT)/vendor/emu48plus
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
check: $(OUT)/test_timer_late $(OUT)/test_face_picture $(OUT)/test_on_held $(OUT)/test_annunciator_hold $(OUT)/test_lcd_hold38
	$(OUT)/test_annunciator_hold
	$(OUT)/test_lcd_hold38
	$(OUT)/test_on_held
	$(OUT)/test_timer_late
	$(OUT)/test_face_picture $(wildcard $(ROOT)/app/src/main/assets/calculators/*adaptive*.face)

# The display of the 38G that is blank for a moment only (lcd-hold38.h).
$(OUT)/test_lcd_hold38: test_lcd_hold38.c $(ROOT)/app/src/main/cpp/lcd-hold38.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -Wall $(CFLAGS) $(SAN) -I$(ROOT)/app/src/main/cpp test_lcd_hold38.c -o $@

# An annunciator that goes off for a moment only (annunciator-hold.h).
$(OUT)/test_annunciator_hold: test_annunciator_hold.c $(ROOT)/app/src/main/cpp/annunciator-hold.h
	mkdir -p $(OUT)
	$(CC) -std=gnu11 -Wall $(CFLAGS) $(SAN) -I$(ROOT)/app/src/main/cpp test_annunciator_hold.c -o $@

# ON goes down and comes up when the calculator can see it: the core's keyboard.c with a clock of the test's own.
$(OUT)/test_on_held: $(COMMON)/test/native/test_on_held.c $(wildcard $(CORE)/*.C $(CORE)/*.H) $(COMMON)/cpp/key-on.inc $(COMMON)/cpp/key-queue.inc
	mkdir -p $(OUT)/core-on
	for f in $(notdir $(wildcard $(CORE)/*.H)) KEYBOARD.C; do cp "$(CORE)/$$f" "$(OUT)/core-on/$$(echo $$f | tr A-Z a-z)"; done
	cp $(CORE)/EMU48.H $(OUT)/core-on/Emu48.h
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) -DEMUXX=48 -DNDEBUG $(TIMERDEFS) -I$(OUT)/core-on $(INCLUDES) -ffunction-sections -fdata-sections \
		$< -Wl,--gc-sections -o $@

# The picture of the Adaptive faceplates, with the core's facewin.c and the renderer; optimized, it draws whole faces.
$(OUT)/test_face_picture: $(COMMON)/test/native/test_face_picture.c $(wildcard $(CORE)/*.C $(CORE)/*.H $(CORE)/face/*)
	mkdir -p $(OUT)/core-face
	for f in $(notdir $(wildcard $(CORE)/*.H)) FACEWIN.C FACE.C SCALE.C; do cp "$(CORE)/$$f" "$(OUT)/core-face/$$(echo $$f | tr A-Z a-z)"; done
	cp $(CORE)/EMU48.H $(OUT)/core-face/Emu48.h
	$(CC) -std=gnu11 -w -O2 -g $(SAN) -DEMUXX=48 -DNDEBUG $(TIMERDEFS) -DNP_FACE_EMBED -I$(OUT)/core-face $(INCLUDES) -ffunction-sections -fdata-sections \
		$< $(OUT)/core-face/face.c $(OUT)/core-face/scale.c $(CORE)/face/np_face.c $(CORE)/face/np_face_raster.c -Wl,--gc-sections -lm -o $@

# The names of the core's files as its sources spell them (plus-core.cmake).
$(OUT)/test_timer_late: test_timer_late.c $(wildcard $(CORE)/*.C $(CORE)/*.H)
	mkdir -p $(OUT)/core
	for f in $(notdir $(wildcard $(CORE)/*.H)) TIMER.C; do cp "$(CORE)/$$f" "$(OUT)/core/$$(echo $$f | tr A-Z a-z)"; done
	cp $(CORE)/EMU48.H $(OUT)/core/Emu48.h
	$(CC) -std=gnu11 -w $(CFLAGS) $(SAN) -DEMUXX=48 -DNDEBUG $(TIMERDEFS) $(INCLUDES) -ffunction-sections -fdata-sections \
		test_timer_late.c -Wl,--gc-sections -o $@
