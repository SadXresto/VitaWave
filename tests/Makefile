# Host-side tests for VitaWave's platform-independent logic.
# Usage: make hosttests   (from the project root, or `make` in this folder)
CC      ?= cc
CFLAGS  ?= -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter
INCLUDES := -I../src -I../third_party

SRC := test_main.c stub_host.c \
       ../src/core/ringbuf.c ../src/core/util.c ../src/core/str.c \
       ../src/library/tags.c ../src/library/store.c ../src/library/library.c \
       ../third_party/cJSON.c

BIN := vw_hosttests

.PHONY: hosttests clean
hosttests: $(BIN)
	./$(BIN)

$(BIN): $(SRC) ../src/core/ringbuf.h ../src/library/store.h ../src/library/tags.h
	$(CC) $(CFLAGS) $(INCLUDES) $(SRC) -o $(BIN) -lm

clean:
	rm -f $(BIN) tests_tmp_tag.mp3 tests_tmp_bad.mp3
