CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
LDLIBS  = -pthread

all: hello_turn

hello_turn: hello_turn.c ; $(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

clean: ; rm -f hello_turn
