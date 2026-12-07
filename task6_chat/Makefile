CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
PROGS   = chat_server chat_client

all: $(PROGS)

%: %.c ; $(CC) $(CFLAGS) -o $@ $<

clean: ; rm -f $(PROGS)
