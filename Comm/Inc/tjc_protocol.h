#ifndef SMARTSORTER_COMM_TJC_PROTOCOL_H
#define SMARTSORTER_COMM_TJC_PROTOCOL_H

#include "comm_io.h"

/* 0 on success. Text bytes must already use the HMI project's encoding.
 * Attribute names are trusted application constants. */
int tjc_command(const comm_io_t *io, const char *command);
int tjc_text(const comm_io_t *io, const char *attribute, const char *value);
int tjc_number(const comm_io_t *io, const char *attribute, uint16_t value);

#endif
