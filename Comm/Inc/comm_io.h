#ifndef SMARTSORTER_COMM_IO_H
#define SMARTSORTER_COMM_IO_H
#include <stdint.h>
/* write must copy/consume all bytes before returning 0; no partial success.
 * A DMA adapter must queue/copy the buffer, not retain a temporary pointer. */
typedef struct {
    int (*write)(const uint8_t *data, uint16_t len, void *user);
    void *user;
} comm_io_t;
#endif
