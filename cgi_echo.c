#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    const char *method = getenv("REQUEST_METHOD");
    const char *query = getenv("QUERY_STRING");
    const char *length = getenv("CONTENT_LENGTH");
    if (!method || !query || !length)
        return 1;
    printf("Content-Type: text/plain\r\n\r\n");
    printf("CGI method=%s\n", method);
    if (!strcmp(method, "POST")) {
        printf("body=");
        char data[256];
        size_t left = (size_t)strtoul(length, NULL, 10);
        while (left) {
            size_t count = fread(data, 1, left < sizeof data ? left : sizeof data, stdin);
            if (!count)
                return 1;
            fwrite(data, 1, count, stdout);
            left -= count;
        }
        putchar('\n');
    } else {
        printf("query=%s\n", query);
    }
    return ferror(stdout);
}
