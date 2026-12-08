#ifndef LAB3_NET_H
#define LAB3_NET_H

#include <netinet/in.h>
#include <stdint.h>
#include <stddef.h>

enum { ECHO_PORT = 5001, CHAT_PORT = 5002, HTTP_PORT = 8080 };
int listen_local(uint16_t port);
int connect_local(uint16_t port);
int send_all(int fd, const void *data, size_t count);

#endif
