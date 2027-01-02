CC      = gcc
CFLAGS  = -O2 -std=c11 -Wall -Wextra
LDLIBS  = -lm

all: sisim

sisim: sisim.c
	$(CC) $(CFLAGS) -o $@ sisim.c $(LDLIBS)

test: sisim
	sh ./test.sh

clean:
	rm -f sisim

.PHONY: all test clean
autonomy:
	sh autonomy/run.sh
