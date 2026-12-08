CC = gcc
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -O2
CORE = thread_demo bounded_buffer alternate tcp_echo chat http_server cgi_echo

all: core gui
core: $(CORE)
gui: gui_demo editor

thread_demo bounded_buffer alternate: %: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $< -o $@

tcp_echo chat http_server: %: %.c net.c net.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $< net.c -o $@

cgi_echo: cgi_echo.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@

gui_demo editor: %: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $$(pkg-config --cflags --libs gtk+-3.0) -o $@

clean:
	rm -f $(CORE) gui_demo editor

.PHONY: all core gui clean
