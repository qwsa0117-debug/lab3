#include "protocol.h"
#include "../net.h"
#include <errno.h>
#include <stdio.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

typedef struct {
    int fd;
    size_t used;
    char pending[FRAME_MAX + 4096];
    char room[LABEL_MAX+1];
    char name[LABEL_MAX+1];
} Peer;

static Peer peers[CLIENT_MAX];

static void close_peer(Peer *peer)
{
    close(peer->fd);
    peer->fd = -1;
    peer->used = 0;
    peer->room[0] = peer->name[0] = '\0';
}

static bool reply(Peer *peer, const char *text)
{
    return send_all(peer->fd, text, strlen(text)) == 0;
}

static void relay(Peer *sender, const char *frame)
{
    for (int i = 0; i < CLIENT_MAX; ++i) {
        Peer *peer = &peers[i];
        if (peer != sender && peer->fd >= 0 && !strcmp(peer->room, sender->room) &&
            !reply(peer, frame))
            close_peer(peer);
    }
}

static bool join(Peer *peer, char *room)
{
    char *name = strchr(room, ' ');
    if (!name)
        return reply(peer,"ERR Enter a room and username\n");
    *name++ = '\0';
    if (!valid_token(room, LABEL_MAX, false) || !valid_token(name, LABEL_MAX, false))
        return reply(peer,"ERR Use letters, digits, underscores or hyphens\n");
    for (int i = 0; i < CLIENT_MAX; ++i)
        if (&peers[i] != peer && peers[i].fd >= 0 &&
            !strcmp(peers[i].room, room) && !strcmp(peers[i].name, name))
            return reply(peer,"ERR Name already used in this room\n");
    strcpy(peer->room, room);
    strcpy(peer->name, name);
    printf("JOIN %s %s\n", peer->room, peer->name);
    return reply(peer,"OK Joined room\n");
}

static bool handle_frame(Peer *peer, char *frame)
{
    if (!strncmp(frame,"JOIN ",5))
        return join(peer, frame+5);
    if (!peer->room[0])
        return reply(peer,"ERR Join a room first\n");

    char out[FRAME_MAX];
    if (!strncmp(frame,"MSG ",4) && strlen(frame+4) > 0 &&
        strlen(frame+4) <= TEXT_MAX && !strchr(frame+4,'\r')) {
        snprintf(out,sizeof out,"MSG %s %s\n",peer->name,frame+4);
    } else if (!strncmp(frame,"FILE ",5)) {
        char *filename = frame+5, *data = strchr(filename,' ');
        if (!data)
            return reply(peer,"ERR Invalid file frame\n");
        *data++ = '\0';
        if (!valid_token(filename, FILE_NAME_MAX, true) || !valid_base64(data))
            return reply(peer,"ERR Invalid filename or file payload\n");
        snprintf(out,sizeof out,"FILE %s %s %s\n",peer->name,filename,data);
        printf("FILE %s %s %s\n", peer->room, peer->name, filename);
    } else {
        return reply(peer,"ERR Invalid command\n");
    }
    relay(peer,out);
    return true;
}

static bool read_peer(Peer *peer)
{
    char buf[4096];
    ssize_t n = recv(peer->fd,buf,sizeof buf,0);
    if (n < 0 && errno == EINTR)
        return true;
    if (n <= 0 || memchr(buf, '\0', (size_t)n))
        return false;
    memcpy(peer->pending+peer->used,buf,(size_t)n);
    peer->used += (size_t)n;
    size_t handled = 0;
    while (handled < peer->used) {
        char *frame = peer->pending + handled;
        char *nl = memchr(frame,'\n',peer->used-handled);
        if (!nl)
            break;
        size_t size = (size_t)(nl-frame);
        if (size > FRAME_MAX)
            return false;
        *nl = '\0';
        if (!handle_frame(peer, frame))
            return false;
        handled += size+1;
    }
    peer->used -= handled;
    if (handled)
        memmove(peer->pending,peer->pending+handled,peer->used);
    return peer->used <= FRAME_MAX;
}

static void accept_peer(int listener)
{
    int fd = accept(listener,NULL,NULL);
    if (fd < 0)
        return;
    int index = 0;
    while (index < CLIENT_MAX && peers[index].fd >= 0)
        ++index;
    const struct timeval timeout = {2,0};
    if (index >= CLIENT_MAX || fd >= FD_SETSIZE ||
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout)) {
        close(fd);
        return;
    }
    peers[index].fd = fd;
    if (!reply(&peers[index],"READY\n"))
        close_peer(&peers[index]);
}

int main(void)
{
    for (int i = 0; i < CLIENT_MAX; ++i)
        peers[i].fd = -1;
    int listener = listen_local(MESSENGER_PORT);
    if (listener < 0 || listener >= FD_SETSIZE) {
        if (listener >= 0)
            close(listener);
        fprintf(stderr,"Could not listen on 127.0.0.1:%d\n",MESSENGER_PORT);
        return 1;
    }
    setvbuf(stdout,NULL,_IOLBF,0);
    printf("Lab3 messenger ready on 127.0.0.1:%d\n",MESSENGER_PORT);
    for (;;) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(listener,&fds);
        int max_fd = listener;
        for (int i = 0; i < CLIENT_MAX; ++i) {
            int fd = peers[i].fd;
            if (fd >= 0) {
                FD_SET(fd,&fds);
                if (fd > max_fd)
                    max_fd = fd;
            }
        }
        if (select(max_fd+1,&fds,NULL,NULL,NULL) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }
        if (FD_ISSET(listener,&fds))
            accept_peer(listener);
        for (int i = 0; i < CLIENT_MAX; ++i)
            if (peers[i].fd >= 0 && FD_ISSET(peers[i].fd,&fds) &&
                !read_peer(&peers[i]))
                close_peer(&peers[i]);
    }
    for (int i = 0; i < CLIENT_MAX; ++i)
        if (peers[i].fd >= 0)
            close_peer(&peers[i]);
    close(listener);
    return 1;
}
