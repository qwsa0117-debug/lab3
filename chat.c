#include "net.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

enum { MAX_CLIENTS = 16, MAX_LINE = 256 };
struct peer { int fd; size_t used; char line[MAX_LINE]; };

static int receive_line(struct peer *peers, int index)
{
    struct peer *from = &peers[index];
    char chunk[MAX_LINE], message[MAX_LINE + 24];
    ssize_t n = recv(from->fd, chunk, sizeof chunk, 0);
    if (n < 0 && errno == EINTR)
        return 0;
    for (ssize_t i = 0; i < n; ++i) {
        if (from->used == sizeof from->line)
            return -1;
        from->line[from->used++] = chunk[i];
        if (chunk[i] != '\n')
            continue;
        int size = snprintf(message, sizeof message, "[client %d] %.*s",
                            index + 1, (int)from->used, from->line);
        from->used = 0;
        fputs(message, stdout);
        fflush(stdout);
        for (int j = 0; j < MAX_CLIENTS; ++j) {
            if (j != index && peers[j].fd >= 0 &&
                send_all(peers[j].fd, message, (size_t)size) < 0) {
                close(peers[j].fd);
                peers[j].fd = -1;
            }
        }
    }
    return n > 0 ? 0 : -1;
}

static int run_server(void)
{
    struct peer peers[MAX_CLIENTS] = {0};
    int listener = listen_local(CHAT_PORT);
    if (listener < 0 || listener >= FD_SETSIZE) {
        if (listener >= 0)
            close(listener);
        return 1;
    }
    for (int i = 0; i < MAX_CLIENTS; ++i)
        peers[i].fd = -1;
    puts("chat listening on 127.0.0.1:5002");
    fflush(stdout);

    for (;;) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener, &readable);
        int largest = listener;
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            int fd = peers[i].fd;
            if (fd >= 0) {
                FD_SET(fd, &readable);
                if (fd > largest)
                    largest = fd;
            }
        }
        if (select(largest + 1, &readable, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }
        if (FD_ISSET(listener, &readable)) {
            int fd = accept(listener, NULL, NULL);
            if (fd >= 0) {
                int i = 0;
                while (i < MAX_CLIENTS && peers[i].fd >= 0)
                    ++i;
                const struct timeval timeout = {1, 0};
                const char ready[] = "ready\n";
                if (i == MAX_CLIENTS || fd >= FD_SETSIZE ||
                    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) ||
                    send_all(fd, ready, sizeof ready - 1) < 0) {
                    close(fd);
                } else {
                    peers[i] = (struct peer){ .fd = fd };
                    printf("client %d connected\n", i + 1);
                    fflush(stdout);
                }
            }
        }
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            int fd = peers[i].fd;
            if (fd >= 0 && FD_ISSET(fd, &readable) &&
                receive_line(peers, i) < 0) {
                close(fd);
                peers[i].fd = -1;
            }
        }
    }
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (peers[i].fd >= 0)
            close(peers[i].fd);
    close(listener);
    return 1;
}

static int run_client(void)
{
    int fd = connect_local(CHAT_PORT);
    if (fd < 0) {
        perror("connect");
        return 1;
    }
    int status = 0;
    for (;;) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(fd, &readable);
        FD_SET(STDIN_FILENO, &readable);
        if (select(fd + 1, &readable, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            status = 1;
            break;
        }
        char data[MAX_LINE];
        if (FD_ISSET(fd, &readable)) {
            ssize_t n = recv(fd, data, sizeof data, 0);
            if (n <= 0) {
                status = n < 0;
                break;
            }
            fwrite(data, 1, (size_t)n, stdout);
            fflush(stdout);
        }
        if (FD_ISSET(STDIN_FILENO, &readable)) {
            ssize_t n = read(STDIN_FILENO, data, sizeof data);
            if (n <= 0)
                break;
            if (send_all(fd, data, (size_t)n) < 0) {
                status = 1;
                break;
            }
        }
    }
    close(fd);
    return status;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "server") == 0)
        return run_server();
    if (argc == 2 && strcmp(argv[1], "client") == 0)
        return run_client();
    fprintf(stderr, "usage: %s server | client\n", argv[0]);
    return 2;
}
