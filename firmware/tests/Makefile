CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined
SRC = test_main.c ../common/km_proto.c ../common/hid_parser.c ../rp2040-a/src/km_core.c
INC = -I../common -I../rp2040-a/src

run: test_km test_curves test_track test_led test_devwatch test_bridge test_keymap test_debounce test_setup_os test_clip test_cliphub test_cliptype test_signal test_idle
	./test_km
	./test_curves
	./test_track
	./test_led
	./test_devwatch
	./test_bridge
	./test_keymap
	./test_debounce
	./test_setup_os
	./test_clip
	./test_cliphub
	./test_cliptype
	./test_signal
	./test_idle

test_curves: test_curves.c ../esp32-revd/main/ptr_curves.c ../esp32-revd/main/ptr_curves.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_curves.c ../esp32-revd/main/ptr_curves.c -lm

test_track: test_track.c ../esp32-revd/main/ptr_track.c ../esp32-revd/main/ptr_track.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_track.c ../esp32-revd/main/ptr_track.c -lm

test_led: test_led.c ../esp32-revd/main/status_led.c ../esp32-revd/main/status_led.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_led.c ../esp32-revd/main/status_led.c

test_devwatch: test_devwatch.c ../esp32-revd/main/dev_watch.c ../esp32-revd/main/dev_watch.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_devwatch.c ../esp32-revd/main/dev_watch.c

test_bridge: test_bridge.c ../c3-revd/main/bridge_esc.c ../c3-revd/main/bridge_esc.h
	$(CC) $(CFLAGS) -I../c3-revd/main -o $@ test_bridge.c ../c3-revd/main/bridge_esc.c

test_keymap: test_keymap.c ../esp32-revd/main/keymap.c ../esp32-revd/main/keymap.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_keymap.c ../esp32-revd/main/keymap.c

test_debounce: test_debounce.c ../esp32-revd/main/kbd_debounce.c ../esp32-revd/main/kbd_debounce.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_debounce.c ../esp32-revd/main/kbd_debounce.c

test_setup_os: test_setup_os.c ../esp32-revd/main/setup_os.c ../esp32-revd/main/setup_os.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_setup_os.c ../esp32-revd/main/setup_os.c

test_clip: test_clip.c ../c3-revd/main/clip_xfer.c ../c3-revd/main/clip_xfer.h
	$(CC) $(CFLAGS) -I../c3-revd/main -o $@ test_clip.c ../c3-revd/main/clip_xfer.c

test_cliphub: test_cliphub.c ../c3-revd/main/clip_hub.c ../c3-revd/main/clip_hub.h ../c3-revd/main/clip_xfer.c ../c3-revd/main/clip_xfer.h
	$(CC) $(CFLAGS) -I../c3-revd/main -o $@ test_cliphub.c ../c3-revd/main/clip_hub.c ../c3-revd/main/clip_xfer.c

test_cliptype: test_cliptype.c ../c3-revd/main/clip_type.c ../c3-revd/main/clip_type.h ../esp32-revd/main/keymap.c ../esp32-revd/main/keymap.h
	$(CC) $(CFLAGS) -I../c3-revd/main -I../esp32-revd/main -o $@ test_cliptype.c ../c3-revd/main/clip_type.c ../esp32-revd/main/keymap.c

test_signal: test_signal.c ../../helper/signal-cases.txt ../common/signal_stat.c ../common/signal_stat.h
	$(CC) $(CFLAGS) -I../common -o $@ test_signal.c ../common/signal_stat.c

test_idle: test_idle.c ../esp32-revd/main/idle_power.c ../esp32-revd/main/idle_power.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_idle.c ../esp32-revd/main/idle_power.c

test_km: $(SRC) ../common/*.h ../rp2040-a/src/km_core.h
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRC) -lm

clean:
	rm -f test_km test_curves test_track test_led test_devwatch test_bridge test_keymap test_debounce test_setup_os test_clip test_cliphub test_cliptype test_signal test_idle

.PHONY: run clean
