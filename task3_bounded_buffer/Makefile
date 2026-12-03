CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
LDLIBS  = -pthread

all: bounded_buffer

bounded_buffer: bounded_buffer.c ; $(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

test: bounded_buffer ; ./bounded_buffer -p 3 -c 2 -n 10 -s 4 -v

clean: ; rm -f bounded_buffer
