CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
LDLIBS  = -pthread

all: thread_basic

thread_basic: thread_basic.c ; $(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

clean: ; rm -f thread_basic
