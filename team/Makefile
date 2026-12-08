CC = gcc
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -O2

all: messenger_server messenger_client

messenger_server: server.c protocol.h ../net.c ../net.h
	$(CC) $(CPPFLAGS) $(CFLAGS) server.c ../net.c -o $@

messenger_client: client.c protocol.h ../net.c ../net.h
	$(CC) $(CPPFLAGS) $(CFLAGS) client.c ../net.c $$(pkg-config --cflags --libs gtk+-3.0) -o $@

clean:
	rm -f messenger_server messenger_client

.PHONY: all clean
