CC         = gcc
CFLAGS     = -Wall -Wextra -O2 -g
GTK_CFLAGS = $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS   = $(shell pkg-config --libs gtk+-3.0)

all: editor

editor: editor.c ; $(CC) $(CFLAGS) $(GTK_CFLAGS) -o $@ $< $(GTK_LIBS)

clean: ; rm -f editor
