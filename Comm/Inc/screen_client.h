#ifndef SMARTSORTER_COMM_SCREEN_CLIENT_H
#define SMARTSORTER_COMM_SCREEN_CLIENT_H

#include "comm_io.h"

#define SCREEN_NAME_CAP 33u

typedef struct {
    uint16_t job, oid, index, total, pic_id;
    char name[SCREEN_NAME_CAP]; /* Already encoded for the HMI font. */
} screen_item_t;

typedef enum {
    SCREEN_IDLE,
    SCREEN_BUSY,
    SCREEN_APPLIED,
    SCREEN_TX_ERROR,
    SCREEN_REPLY_ERROR,
    SCREEN_TIMEOUT
} screen_status_t;

typedef struct {
    comm_io_t io;
    screen_item_t item;
    screen_status_t status;
    uint32_t sent_at, timeout_ms;
    uint8_t step, waiting, reply_length, first_byte, ff_count;
} screen_client_t;

/* Call after the HMI is on page 0 with bkcmd=3 and RX has been drained.
 * After any fault, resynchronize the screen and drain RX before reinit. */
void screen_init(screen_client_t *screen, comm_io_t io);
/* The client owns the command stream while busy. Feed RX before polling TX. */
int screen_show(screen_client_t *screen, const screen_item_t *item, uint32_t timeout_ms);
void screen_feed(screen_client_t *screen, const uint8_t *data, uint16_t length, uint32_t now);
void screen_poll(screen_client_t *screen, uint32_t now);
/* Read the result and its job/oid. APPLIED is consumed once and means four
 * successful instruction replies. Errors remain readable until reinit. */
screen_status_t screen_result(screen_client_t *screen, uint16_t *job, uint16_t *oid);

#endif /* SMARTSORTER_COMM_SCREEN_CLIENT_H */
