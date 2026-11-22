/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stddef.h>
void *memset(void *destination, int value, size_t bytes)
{
    unsigned char *p=destination;
    while (bytes--) *p++=(unsigned char)value;
    return destination;
}
void *memcpy(void *destination, const void *source, size_t bytes)
{
    unsigned char *d=destination;
    const unsigned char *s=source;
    while (bytes--) *d++=*s++;
    return destination;
}
