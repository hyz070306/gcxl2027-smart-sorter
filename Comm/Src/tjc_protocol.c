#include "tjc_protocol.h"
#include <stdio.h>
#include <string.h>

enum { TJC_FRAME_CAPACITY = 96 };

int tjc_command(const comm_io_t *io, const char *command)
{
    uint8_t frame[TJC_FRAME_CAPACITY];
    if (!io || !io->write || !command) return -1;
    size_t length = strlen(command);
    if (length == 0 || length > sizeof(frame) - 3) return -1;
    for (size_t i = 0; i < length; ++i) {
        uint8_t byte = (uint8_t)command[i];
        if (byte < 0x20 || byte == 0x7f || byte == 0xff) return -1;
    }
    memcpy(frame, command, length);
    memset(frame + length, 0xff, 3);
    return io->write(frame, (uint16_t)(length + 3), io->user);
}

int tjc_text(const comm_io_t *io, const char *attribute, const char *value)
{
    char command[TJC_FRAME_CAPACITY];
    if (!attribute || !value || strpbrk(value, "\"\\")) return -1;
    int length = snprintf(command, sizeof(command), "%s=\"%s\"", attribute, value);
    if (length < 0 || (size_t)length >= sizeof(command)) return -1;
    return tjc_command(io, command);
}

int tjc_number(const comm_io_t *io, const char *attribute, uint16_t value)
{
    char command[TJC_FRAME_CAPACITY];
    if (!attribute) return -1;
    int length = snprintf(command, sizeof(command), "%s=%u", attribute, (unsigned)value);
    if (length < 0 || (size_t)length >= sizeof(command)) return -1;
    return tjc_command(io, command);
}
