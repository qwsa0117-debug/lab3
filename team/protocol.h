#ifndef LAB3_PROTOCOL_H
#define LAB3_PROTOCOL_H

#include <stdbool.h>
#include <string.h>

enum {
    MESSENGER_PORT = 5003,
    CLIENT_MAX = 16,
    LABEL_MAX = 24,
    FILE_MAX = 64 * 1024,
    FILE_NAME_MAX = 96,
    TEXT_MAX = 1024,
    FRAME_MAX = (FILE_MAX + 2) / 3 * 4 + FILE_NAME_MAX + LABEL_MAX + 32
};

static inline bool valid_ascii(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9');
}

static inline bool valid_token(const char *s, size_t limit, bool dots)
{
    size_t length = strlen(s);
    if (length == 0 || length > limit || (dots && s[0] == '.'))
        return false;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (!valid_ascii(c) && c != '_' && c != '-' && !(dots && c == '.'))
            return false;
    }
    return true;
}

static inline bool valid_base64(const char *s)
{
    size_t n = strlen(s);
    if (n == 0)
        return true;
    if (n % 4 || n > (FILE_MAX + 2) / 3 * 4)
        return false;
    size_t padding = (s[n-1] == '=') + (s[n-2] == '=');
    if ((n / 4) * 3 - padding > FILE_MAX)
        return false;
    for (size_t i = 0; i < n-padding; ++i)
        if (!valid_ascii((unsigned char)s[i]) && s[i] != '+' && s[i] != '/')
            return false;
    for (size_t i = n-padding; i < n; ++i)
        if (s[i] != '=')
            return false;
    return true;
}

#endif
