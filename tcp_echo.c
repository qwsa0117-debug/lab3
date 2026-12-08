#include "net.h"
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int fd;
    char data[256];
    ssize_t size;
    if (argc == 2 && strcmp(argv[1], "server") == 0) {
        int listener = listen_local(ECHO_PORT);
        if (listener < 0) {
            perror("listen");
            return 1;
        }
        puts("echo listening on 127.0.0.1:5001");
        fflush(stdout);
        fd = accept(listener, NULL, NULL);
        close(listener);
        if (fd < 0) {
            perror("accept");
            return 1;
        }
        printf("server received: ");
        while ((size = recv(fd, data, sizeof data, 0)) > 0) {
            fwrite(data, 1, (size_t)size, stdout);
            if (send_all(fd, data, (size_t)size) < 0) {
                close(fd);
                return 1;
            }
        }
    } else if (argc == 3 && strcmp(argv[1], "client") == 0) {
        fd = connect_local(ECHO_PORT);
        if (fd < 0) {
            perror("connect");
            return 1;
        }
        if (send_all(fd, argv[2], strlen(argv[2])) < 0 ||
            send_all(fd, "\n", 1) < 0 || shutdown(fd, SHUT_WR) < 0) {
            close(fd);
            return 1;
        }
        printf("client received: ");
        while ((size = recv(fd, data, sizeof data, 0)) > 0)
            fwrite(data, 1, (size_t)size, stdout);
    } else {
        fprintf(stderr, "usage: %s server | client MESSAGE\n", argv[0]);
        return 2;
    }
    close(fd);
    return size < 0;
}
