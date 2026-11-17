#include "screen_client.h"
#include "tjc_protocol.h"
#include <string.h>

enum { SCREEN_FIELDS = 4 };

void screen_init(screen_client_t *screen, comm_io_t io)
{
    memset(screen, 0, sizeof(*screen));
    screen->io = io;
}

int screen_show(screen_client_t *screen, const screen_item_t *item, uint32_t timeout_ms)
{
    if (screen->status != SCREEN_IDLE || !item || !timeout_ms ||
        !item->index || item->index > item->total || !item->pic_id ||
        !item->name[0] || !memchr(item->name, '\0', sizeof(item->name))) return -1;
    for (const unsigned char *p = (const unsigned char *)item->name; *p; ++p) {
        if (*p < 0x20 || *p == 0x7f || *p == 0xff || *p == '"' || *p == '\\') return -1;
    }
    screen->item = *item;
    screen->timeout_ms = timeout_ms;
    screen->step = 0;
    screen->status = SCREEN_BUSY;
    return 0;
}

static void check_timeout(screen_client_t *screen, uint32_t now)
{
    if (screen->status == SCREEN_BUSY && screen->waiting &&
        (uint32_t)(now - screen->sent_at) >= screen->timeout_ms) {
        screen->status = SCREEN_TIMEOUT;
    }
}

void screen_feed(screen_client_t *screen, const uint8_t *data, uint16_t length, uint32_t now)
{
    check_timeout(screen, now);
    if (screen->status != SCREEN_BUSY) return;
    /* The dedicated page emits only bkcmd replies and unsolicited startup
     * frames. Reply length saturates, so long frames never become valid ACKs. */
    for (uint16_t i = 0; i < length; ++i) {
        uint8_t byte = data[i];
        if (!screen->reply_length) screen->first_byte = byte;
        if (screen->reply_length < 255) ++screen->reply_length;
        screen->ff_count = byte == 0xff ? (uint8_t)(screen->ff_count + 1) : 0;
        if (screen->ff_count != 3) continue;

        if (screen->waiting && screen->reply_length == 4 && screen->first_byte == 0x01) {
            screen->waiting = 0;
            if (++screen->step == SCREEN_FIELDS) screen->status = SCREEN_APPLIED;
        } else if (screen->waiting || screen->first_byte == 0x88) {
            screen->status = SCREEN_REPLY_ERROR;
        }
        screen->reply_length = 0;
        screen->ff_count = 0;
        if (screen->status != SCREEN_BUSY) return;
    }
}

void screen_poll(screen_client_t *screen, uint32_t now)
{
    check_timeout(screen, now);
    if (screen->status != SCREEN_BUSY || screen->waiting) return;
    if (screen->reply_length) {
        screen->status = SCREEN_REPLY_ERROR;
        return;
    }

    int result;
    switch (screen->step) {
    case 0: result = tjc_text(&screen->io, "tName.txt", screen->item.name); break;
    case 1: result = tjc_number(&screen->io, "nIndex.val", screen->item.index); break;
    case 2: result = tjc_number(&screen->io, "nTotal.val", screen->item.total); break;
    default: result = tjc_number(&screen->io, "pItem.pic", screen->item.pic_id); break;
    }
    if (result != 0) {
        screen->status = SCREEN_TX_ERROR;
        return;
    }
    screen->sent_at = now;
    screen->waiting = 1;
}

screen_status_t screen_result(screen_client_t *screen, uint16_t *job, uint16_t *oid)
{
    screen_status_t status = screen->status;
    if (status == SCREEN_IDLE || status == SCREEN_BUSY) return status;
    if (job) *job = screen->item.job;
    if (oid) *oid = screen->item.oid;
    if (status == SCREEN_APPLIED) screen->status = SCREEN_IDLE;
    return status;
}
