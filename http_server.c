#include "net.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

enum { HEADER_MAX = 8192, BODY_MAX = 4096 };

static int respond(int fd, const char *status, const char *type,
                   const void *body, size_t count)
{
    char head[256];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, type, count);
    if (n < 0 || n >= (int)sizeof head || send_all(fd, head, (size_t)n) < 0)
        return -1;
    return send_all(fd, body, count);
}

static void error_response(int fd, const char *status)
{
    respond(fd, status, "text/plain", status, strlen(status));
}

static int run_cgi(int fd, const char *method, const char *query,
                   const char *body, size_t length)
{
    FILE *input = tmpfile(), *output = tmpfile();
    int ok = 0;
    pid_t child = -1;
    if (!input || !output || fwrite(body, 1, length, input) != length ||
        fflush(input) == EOF || fseek(input, 0, SEEK_SET) < 0)
        goto done;
    char method_env[32], query_env[128], length_env[32];
    snprintf(method_env, sizeof method_env, "REQUEST_METHOD=%s", method);
    snprintf(query_env, sizeof query_env, "QUERY_STRING=%s", query);
    snprintf(length_env, sizeof length_env, "CONTENT_LENGTH=%zu", length);
    char *env[] = {method_env, query_env, length_env, NULL};
    char *args[] = {"./cgi_echo", NULL};
    child = fork();
    if (child == 0) {
        if (dup2(fileno(input), STDIN_FILENO) < 0 ||
            dup2(fileno(output), STDOUT_FILENO) < 0)
            _exit(126);
        close(fd);
        fclose(input);
        fclose(output);
        execve(args[0], args, env);
        _exit(127);
    }
    int status;
    pid_t waited;
    if (child < 0)
        goto done;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
        fseek(output, 0, SEEK_SET) < 0)
        goto done;
    char result[BODY_MAX + 256];
    size_t count = fread(result, 1, sizeof result - 1, output);
    if (ferror(output) || !feof(output))
        goto done;
    result[count] = '\0';
    static const char cgi_header[] = "Content-Type: text/plain\r\n\r\n";
    size_t prefix = sizeof cgi_header - 1;
    if (count < prefix || memcmp(result, cgi_header, prefix))
        goto done;
    respond(fd, "200 OK", "text/plain", result + prefix, count - prefix);
    ok = 1;
done:
    if (input)
        fclose(input);
    if (output)
        fclose(output);
    return ok;
}

static void handle(int fd)
{
    char request[HEADER_MAX + BODY_MAX + 1], *end = NULL;
    size_t used = 0, length = 0;
    int has_length = 0;
    while (used < HEADER_MAX) {
        ssize_t n = recv(fd, request + used, HEADER_MAX - used, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return;
        used += (size_t)n;
        request[used] = '\0';
        end = strstr(request, "\r\n\r\n");
        if (end)
            break;
    }
    if (!end) {
        error_response(fd, "431 Request Header Fields Too Large");
        return;
    }

    char *body = end + 4;
    char *line_end = strstr(request, "\r\n");
    *line_end = '\0';
    char method[8], target[96], version[12], extra;
    if (sscanf(request, "%7s %95s %11s %c", method, target, version, &extra) != 3 ||
        (strcmp(version, "HTTP/1.1") && strcmp(version, "HTTP/1.0"))) {
        error_response(fd, "400 Bad Request");
        return;
    }
    if (strcmp(method, "GET") && strcmp(method, "POST")) {
        error_response(fd, "501 Not Implemented");
        return;
    }

    for (char *line = line_end + 2; line < end; line = line_end + 2) {
        line_end = strstr(line, "\r\n");
        *line_end = '\0';
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            error_response(fd, "501 Not Implemented");
            return;
        }
        if (strncasecmp(line, "Content-Length:", 15))
            continue;
        char *value = line + 15, *next;
        while (*value == ' ' || *value == '\t')
            ++value;
        errno = 0;
        unsigned long number = strtoul(value, &next, 10);
        while (*next == ' ' || *next == '\t')
            ++next;
        if (has_length || !isdigit((unsigned char)*value) || errno || *next) {
            error_response(fd, "400 Bad Request");
            return;
        }
        if (number > BODY_MAX) {
            error_response(fd, "413 Content Too Large");
            return;
        }
        has_length = 1;
        length = (size_t)number;
    }

    if (!strcmp(method, "POST") && !has_length) {
        error_response(fd, "411 Length Required");
        return;
    }
    size_t available = used - (size_t)(body - request);
    while (available < length) {
        ssize_t n = recv(fd, body + available, length - available, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            error_response(fd, "400 Bad Request");
            return;
        }
        available += (size_t)n;
    }
    char *query = strchr(target, '?');
    if (query)
        *query++ = '\0';
    if (!strcmp(target, "/cgi-bin/echo")) {
        if (!run_cgi(fd, method, query ? query : "", body, length))
            error_response(fd, "502 Bad Gateway");
    } else if (!strcmp(target, "/") && !strcmp(method, "GET")) {
        const char home[] = "<h1>Lab3 HTTP server</h1>\n";
        respond(fd, "200 OK", "text/html", home, sizeof home - 1);
    } else if (!strcmp(target, "/submit") && !strcmp(method, "POST")) {
        respond(fd, "200 OK", "text/plain", body, length);
    } else {
        error_response(fd, "404 Not Found");
    }
}

int main(void)
{
    int listener = listen_local(HTTP_PORT);
    if (listener < 0) {
        perror("listen");
        return 1;
    }
    puts("HTTP listening on 127.0.0.1:8080");
    fflush(stdout);
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0 && errno == EINTR)
            continue;
        if (fd < 0) {
            perror("accept");
            close(listener);
            return 1;
        }
        struct timeval timeout = {3, 0};
        if (!setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) &&
            !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout))
            handle(fd);
        close(fd);
    }
}
