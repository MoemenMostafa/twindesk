CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined
SRC = test_main.c ../common/km_proto.c ../common/hid_parser.c ../rp2040-a/src/km_core.c
INC = -I../common -I../rp2040-a/src

run: test_km test_curves
	./test_km
	./test_curves

test_curves: test_curves.c ../esp32-revd/main/ptr_curves.c ../esp32-revd/main/ptr_curves.h
	$(CC) $(CFLAGS) -I../esp32-revd/main -o $@ test_curves.c ../esp32-revd/main/ptr_curves.c -lm

test_km: $(SRC) ../common/*.h ../rp2040-a/src/km_core.h
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRC) -lm

clean:
	rm -f test_km test_curves

.PHONY: run clean
