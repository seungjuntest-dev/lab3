CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g

all: webserver cgi-bin/form.cgi ; chmod +x cgi-bin/*.cgi

webserver: webserver.c ; $(CC) $(CFLAGS) -o $@ $< -pthread

cgi-bin/form.cgi: form_cgi.c ; $(CC) $(CFLAGS) -o $@ $<

run: all ; ./webserver 8080 www cgi-bin

clean: ; rm -f webserver cgi-bin/form.cgi
