#ifndef SMARTSORTER_COMM_VISION_CLIENT_H
#define SMARTSORTER_COMM_VISION_CLIENT_H
#include "comm_types.h"
#include "link.h"
#define VISION_EVENT_CAP 8u
#ifndef VISION_ALLOW_BENCH
#define VISION_ALLOW_BENCH 0
#endif
typedef enum {
    VISION_EVT_NONE, VISION_EVT_READY, VISION_EVT_BEGIN_ACK,
    VISION_EVT_RESULT, VISION_EVT_DISPLAY, VISION_EVT_RELEASED,
    VISION_EVT_SHOWN_ACK, VISION_EVT_ABORTED, VISION_EVT_ERROR
} vision_evt_t;
/* Events own their payload: later replies cannot overwrite a taken event. */
typedef struct {
    vision_evt_t type;
    vision_err_t error;
    uint16_t job, oid;
    vision_result_t result;
    vision_display_t display;
} vision_event_t;
typedef struct {
    uint32_t boot_ms, ack_ms, scan_ms, view_ms, done_ms, shown_ms;
    uint32_t retry_ms;
    uint8_t retries;
} vision_config_t;
/* Statically allocated storage. All fields below are private implementation
 * details; use API/events, never inspect or write state from App. */
typedef struct {
    link_t link;
    vision_config_t config;
    vision_event_t queue[VISION_EVENT_CAP];
    vision_result_t result;
    uint8_t state, qhead, qtail, qcount, retry_left, deadline_enabled;
    uint8_t latched_error, hello_valid;
    vision_err_t error;
    uint16_t pending_seq, job, oid, last_oid, total;
    uint32_t now, sent_at, wait_ms, item_deadline, phase_deadline;
    uint32_t rejected_frames;
} vision_client_t;

vision_config_t vision_default_config(void);
void vision_client_init(vision_client_t *vc, const comm_io_t *io,
                        const vision_config_t *config);
/* Local reset only; does not reset remote counters. Preserves TX SEQ progression.
 * Do not reset/BEGIN in the middle of a physical round to hide an error. */
void vision_client_reset(vision_client_t *vc);
int vision_boot(vision_client_t *vc, uint32_t now);
int vision_begin(vision_client_t *vc, uint16_t job, uint32_t now);
/* deadline must be in the future within INT32_MAX ms; latched for this item.
 * Machine coordinate bounds and physical action feedback belong to App/Services. */
int vision_scan(vision_client_t *vc, uint16_t job, uint16_t oid,
                uint32_t deadline, uint32_t now);
int vision_view(vision_client_t *vc, uint16_t job, uint16_t oid, uint32_t now);
int vision_done(vision_client_t *vc, uint16_t job, uint16_t oid,
                uint8_t box, int ok, uint32_t now);
int vision_shown(vision_client_t *vc, uint16_t job, uint16_t oid, uint32_t now);
int vision_abort(vision_client_t *vc, uint32_t now);
/* Deliberately refuses automatic recovery until remote status query is agreed. */
int vision_recover(vision_client_t *vc);
void vision_feed(vision_client_t *vc, const uint8_t *data, uint16_t len, uint32_t now);
int vision_poll(vision_client_t *vc, uint32_t now, vision_event_t *event);
vision_err_t vision_error(const vision_client_t *vc);
/* Stop all pending traffic after a local application fault. */
void vision_stop(vision_client_t *vc);
int vision_is_busy(const vision_client_t *vc);
#endif
