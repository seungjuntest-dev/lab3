CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
PROGS   = tcp_server tcp_client udp_server udp_client

all: $(PROGS)

%: %.c ; $(CC) $(CFLAGS) -o $@ $<

clean: ; rm -f $(PROGS)
