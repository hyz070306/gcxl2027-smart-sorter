#include "vision_client.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

/* Internal protocol states. Not an App contract. */
enum {
    OFF, BOOT_WAIT, READY, BEGIN_WAIT, BEGUN, SCAN_WAIT, VIEW_WAIT,
    RESULT_OK, RESULT_VIEW, RESULT_FREE, RESULT_BLOCK, DONE_WAIT,
    RELEASE_WAIT, DISPLAY_READY, SHOWN_WAIT, ABORT_WAIT, UNKNOWN, ENDED
};

static int passed(uint32_t now, uint32_t end)
{
    return (int32_t)(now - end) >= 0;
}
static int waiting(uint8_t s)
{
    return s == BOOT_WAIT || s == BEGIN_WAIT || s == SCAN_WAIT ||
           s == VIEW_WAIT || s == DONE_WAIT || s == RELEASE_WAIT ||
           s == SHOWN_WAIT || s == ABORT_WAIT;
}
static void release(vision_client_t *v)
{
    if (v->pending_seq != 0) link_release(&v->link, v->pending_seq);
    v->pending_seq = 0;
}
static void fail(vision_client_t *v, vision_err_t err)
{
    release(v);
    v->state = UNKNOWN;
    v->deadline_enabled = 0;
    v->error = err;
    v->latched_error = 1;
}
static int push(vision_client_t *v, const vision_event_t *e)
{
    if (v->qcount == VISION_EVENT_CAP) {
        fail(v, VE_EVT_OVERFLOW);
        return 0;
    }
    v->queue[v->qhead] = *e;
    v->qhead = (uint8_t)((v->qhead + 1u) % VISION_EVENT_CAP);
    v->qcount++;
    return 1;
}
static void notify(vision_client_t *v, vision_evt_t type)
{
    vision_event_t e;
    memset(&e, 0, sizeof(e));
    e.type = type;
    e.job = v->job; e.oid = v->oid;
    (void)push(v, &e);
}
static int available(const vision_client_t *v)
{
    return v && !v->qcount && !v->latched_error && v->state != UNKNOWN;
}
static int number(const char *s, int32_t lo, int32_t hi, int32_t *out)
{
    uint32_t val = 0;
    int neg = 0;
    if (!s || !*s) return 0;
    if (*s == '-') { neg = 1; ++s; }
    if (!*s) return 0;
    while (*s) {
        unsigned d = (unsigned char)*s++ - (unsigned)'0';
        if (d > 9u || val > (65535u - d) / 10u) return 0;
        val = val * 10u + d;
    }
    *out = neg ? -(int32_t)val : (int32_t)val;
    return *out >= lo && *out <= hi;
}
static int getnum(const proto_frame_t *f, unsigned i, int32_t lo,
                  int32_t hi, int32_t *out)
{
    return i < f->nf && number(f->f[i], lo, hi, out);
}
static int matches(vision_client_t *v, const proto_frame_t *f)
{
    int32_t job, oid;
    if (!getnum(f, 0, 1, 65535, &job) ||
        !getnum(f, 1, 1, 65535, &oid) ||
        job != v->job || oid != v->oid) {
        v->rejected_frames++;
        return 0;
    }
    return 1;
}
static int ack(const vision_client_t *v, const proto_frame_t *f, const char *tag)
{
    int32_t seq;
    return f->nf == 2 && getnum(f, 0, 1, 65535, &seq) &&
           seq == v->pending_seq && !strcmp(f->f[1], tag);
}
static int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
/* Validate UTF-8 scalars (reject NUL, controls, overlongs and surrogates). */
static int name_decode(const char *s, char *out)
{
    size_t n = strlen(s), count = n / 2u;
    if (!n || n % 2u || count > VISION_NAME_MAX) return 0;
    for (size_t i = 0; i < count; ++i) {
        int a = nibble(s[2u*i]), b = nibble(s[2u*i+1u]);
        if (a < 0 || b < 0) return 0;
        out[i] = (char)((a << 4) | b);
    }
    out[count] = 0;
    for (size_t i = 0; i < count;) {
        uint8_t c = (uint8_t)out[i++];
        if (c < 0x20u || c == 0x7fu) return 0;
        if (c < 0x80u) continue;
        unsigned more;
        uint32_t cp, min;
        if (c >= 0xc2u && c <= 0xdfu) { more=1; cp=c&31u; min=0x80u; }
        else if (c >= 0xe0u && c <= 0xefu) { more=2; cp=c&15u; min=0x800u; }
        else if (c >= 0xf0u && c <= 0xf4u) { more=3; cp=c&7u; min=0x10000u; }
        else return 0;
        if (i + more > count) return 0;
        while (more--) {
            uint8_t b = (uint8_t)out[i++];
            if ((b & 0xc0u) != 0x80u) return 0;
            cp = (cp << 6) | (b & 63u);
        }
        if (cp < min || cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu))
            return 0;
    }
    return 1;
}
static int parse_result(const proto_frame_t *f, vision_result_t *r)
{
    static const char *const names[] = {
        "OK","NEED_VIEW","NO_OBJECT","LOW_CONF","CONFLICT","BOX_FULL",
        "UNCALIBRATED","OUT_OF_RANGE","NO_SAFE_PICK","SCAN_TIMEOUT",
        "SEG_MODEL_REQUIRED","CLASS_ROUTES_REQUIRED","PICK_SETUP_REQUIRED",
        "BACKGROUND_REQUIRED","BAD_SEG_MASK","BAD_SEG_INPUT_FORMAT",
        "BAD_CALIBRATION","BAD_FRAME","ROUND_COMPLETE"
    };
    int32_t box,x,y,yaw,conf;
    unsigned status;
    if (f->nf != 9) return 0;
    for (status=0; status < sizeof(names)/sizeof(names[0]); ++status)
        if (!strcmp(names[status], f->f[2])) break;
    if (status == sizeof(names)/sizeof(names[0])) return 0;
    if (!getnum(f,3,0,6,&box) || strlen(f->f[4]) != 1u ||
        !getnum(f,5,INT16_MIN,INT16_MAX,&x) ||
        !getnum(f,6,INT16_MIN,INT16_MAX,&y) ||
        !getnum(f,7,-900,900,&yaw) || !getnum(f,8,0,1000,&conf)) return 0;
    char mark = f->f[4][0];
    if (mark != '-' && (mark < 'A' || mark > 'F')) return 0;
    if (status == VS_OK && (box == 0 || mark == '-')) return 0;
    if (status == VS_NEED_VIEW && box != 0) return 0;
    r->status=(vision_status_t)status; r->box=(uint8_t)box; r->mark=(uint8_t)mark;
    r->x10=(int16_t)x; r->y10=(int16_t)y; r->yaw10=(int16_t)yaw;
    r->confidence=(uint16_t)conf;
    return 1;
}
static void on_frame(const proto_frame_t *f, void *user)
{
    vision_client_t *v = user;
    if (f->src != 'M') { v->rejected_frames++; return; }
    if (f->id == MSG_HELLO) {
        int identity_ok = f->nf == 2 && !strcmp(f->f[0],"SORT2");
#if VISION_ALLOW_BENCH
        identity_ok = identity_ok || (f->nf == 2 && !strcmp(f->f[0],"SORT2-BENCH"));
#endif
        if (!identity_ok || strcmp(f->f[1],SORT2_VERSION)) {
            fail(v,VE_PROTOCOL); return;
        }
        v->hello_valid=1;
        if (v->state != OFF && v->state != BOOT_WAIT && v->state != UNKNOWN)
            fail(v,VE_RESTARTED);
        return;
    }
    if (v->state == UNKNOWN || v->state == OFF) return;
    if (f->id == MSG_ERROR) {
        int32_t seq;
        if (f->nf != 2 || !getnum(f,0,0,65535,&seq)) {
            fail(v,VE_PROTOCOL); return;
        }
        if (seq == 0 || (v->pending_seq && seq == v->pending_seq))
            fail(v,VE_REMOTE);
        else v->rejected_frames++;
        return;
    }
    if (f->id == MSG_ACK) {
        if (v->state == BOOT_WAIT && v->hello_valid && ack(v,f,"SYNC")) {
            release(v); v->state=READY; notify(v,VISION_EVT_READY); return;
        }
        if (v->state == BEGIN_WAIT && ack(v,f,"BEGIN")) {
            release(v); v->state=BEGUN; v->total=0; v->last_oid=0;
            notify(v,VISION_EVT_BEGIN_ACK); return;
        }
        if (v->state == RELEASE_WAIT && ack(v,f,"RELEASED")) {
            release(v); v->state=BEGUN; v->deadline_enabled=0;
            notify(v,VISION_EVT_RELEASED); return;
        }
        if (v->state == SHOWN_WAIT && ack(v,f,"SHOWN")) {
            release(v); v->state=BEGUN; v->deadline_enabled=0;
            notify(v,VISION_EVT_SHOWN_ACK); return;
        }
        if (v->state == ABORT_WAIT && ack(v,f,"ABORTED")) {
            release(v); v->state=ENDED; v->deadline_enabled=0;
            notify(v,VISION_EVT_ABORTED); return;
        }
        v->rejected_frames++;
        return;
    }
    if (f->id == MSG_RESULT2 && (v->state == SCAN_WAIT || v->state == VIEW_WAIT)) {
        vision_event_t e;
        memset(&e,0,sizeof(e));
        if (!matches(v,f)) return;
        if (!parse_result(f,&e.result)) { fail(v,VE_PROTOCOL); return; }
        e.job=v->job; e.oid=v->oid;
        e.type=VISION_EVT_RESULT; e.result.job=v->job; e.result.oid=v->oid;
        v->result=e.result;
        /* A held object after VIEW must never unlock a new top-view SCAN. */
        uint8_t old = v->state;
        if (e.result.status == VS_OK) {
            if (passed(v->now,v->phase_deadline)) { fail(v,VE_BUDGET); return; }
            v->state=RESULT_OK;
        }
        else if (e.result.status == VS_NEED_VIEW) v->state=RESULT_VIEW;
        else if (old == SCAN_WAIT && (e.result.status == VS_LOW_CONF ||
                                     e.result.status == VS_NO_OBJECT)) v->state=RESULT_FREE;
        else v->state=RESULT_BLOCK;
        release(v); (void)push(v,&e);
        return;
    }
    if (f->id == MSG_DISPLAY2 && v->state == DONE_WAIT) {
        vision_event_t e;
        int32_t box,img,total;
        memset(&e,0,sizeof(e));
        if (!matches(v,f)) return;
        if (f->nf != 6 || !getnum(f,2,1,6,&box) || box != v->result.box ||
            !getnum(f,3,2,255,&img) || !getnum(f,4,1,24,&total) ||
            total != (int32_t)v->total+1 || !name_decode(f->f[5],e.display.name_utf8)) {
            fail(v,VE_PROTOCOL); return;
        }
        e.job=v->job; e.oid=v->oid;
        e.type=VISION_EVT_DISPLAY; e.display.job=v->job; e.display.oid=v->oid;
        e.display.box=(uint8_t)box; e.display.image_id=(uint8_t)img;
        e.display.total=(uint16_t)total; v->total=(uint16_t)total;
        release(v); v->state=DISPLAY_READY; (void)push(v,&e);
    }
    /* HB/PONG are diagnostic only: never release a task or imply readiness. */
}
static void check_deadline(vision_client_t *v, uint32_t now)
{
    v->now=now;
    if (v->deadline_enabled && passed(now,v->item_deadline)) fail(v,VE_BUDGET);
    if (v->state == RESULT_OK && passed(now,v->phase_deadline)) fail(v,VE_BUDGET);
    if ((v->state == DONE_WAIT || v->state == DISPLAY_READY) &&
        passed(now,v->phase_deadline)) fail(v,VE_BUDGET);
}
static int send_cmd(vision_client_t *v, const char *type, const char *const *f,
                    uint8_t nf, uint8_t state, uint32_t wait, uint32_t now)
{
    uint16_t seq=link_send(&v->link,'C',type,f,nf);
    if (!seq) { fail(v,VE_TX_FAIL); return 0; }
    v->pending_seq=seq; v->state=state; v->sent_at=now; v->wait_ms=wait;
    v->retry_left=v->config.retries; v->error=VE_NONE;
    return 1;
}
vision_config_t vision_default_config(void)
{
    vision_config_t c={10000u,500u,3500u,4000u,1500u,1200u,1200u,1u};
    return c;
}
void vision_client_init(vision_client_t *v, const comm_io_t *io,
                        const vision_config_t *config)
{
    if (!v) return;
    memset(v,0,sizeof(*v));
    v->config=config ? *config : vision_default_config();
    link_init(&v->link,io,on_frame,v);
    if (!v->config.boot_ms || !v->config.ack_ms || !v->config.scan_ms ||
        !v->config.view_ms || !v->config.done_ms || !v->config.shown_ms ||
        !v->config.retry_ms || v->config.boot_ms > INT32_MAX ||
        v->config.ack_ms > INT32_MAX || v->config.scan_ms > INT32_MAX ||
        v->config.view_ms > INT32_MAX || v->config.done_ms > INT32_MAX ||
        v->config.shown_ms > INT32_MAX || v->config.retry_ms > INT32_MAX)
        fail(v,VE_PROTOCOL);
}
void vision_client_reset(vision_client_t *v)
{
    if (!v) return;
    const comm_io_t *io=v->link.io;
    uint16_t next=v->link.next_seq;
    vision_config_t config=v->config;
    vision_client_init(v,io,&config);
    v->link.next_seq=next;
}
int vision_boot(vision_client_t *v, uint32_t now)
{
    if (!available(v) || v->state != OFF) return 0;
    v->hello_valid=0;
    int ok=send_cmd(v,"SYNC",NULL,0,BOOT_WAIT,v->config.boot_ms,now);
    /* SYNC is accepted only before the peer has ever begun a round. */
    return ok;
}
int vision_begin(vision_client_t *v, uint16_t job, uint32_t now)
{
    if (!available(v) || v->state != READY || !job) return 0;
    char j[8]; snprintf(j,sizeof(j),"%u",(unsigned)job);
    const char *f[]={j};
    v->job=job;
    return send_cmd(v,"BEGIN",f,1,BEGIN_WAIT,v->config.ack_ms,now);
}
int vision_scan(vision_client_t *v, uint16_t job, uint16_t oid,
                uint32_t deadline, uint32_t now)
{
    if (!v) return 0;
    check_deadline(v,now);
    if (!available(v) || v->state != BEGUN || job != v->job ||
        !oid || oid <= v->last_oid || passed(now,deadline)) return 0;
    char j[8],o[8];
    snprintf(j,sizeof(j),"%u",(unsigned)job);
    snprintf(o,sizeof(o),"%u",(unsigned)oid);
    char budget[8];
    snprintf(budget,sizeof(budget),"%u",SORT2_SCAN_BUDGET_MS);
    const char *f[]={j,o,budget};
    v->oid=oid; v->last_oid=oid; v->deadline_enabled=1; v->item_deadline=deadline;
    v->phase_deadline=now+SORT2_PICK_WINDOW_MS;
    return send_cmd(v,"SCAN",f,3,SCAN_WAIT,v->config.scan_ms,now);
}
static int item_allowed(vision_client_t *v, uint16_t job, uint16_t oid, uint32_t now)
{
    if (!v) return 0;
    check_deadline(v,now);
    return available(v) && v->job == job && v->oid == oid;
}
int vision_view(vision_client_t *v, uint16_t job, uint16_t oid, uint32_t now)
{
    /* SORT2 2.2.2 has no post-pick VIEW path. Never emit an unsupported request. */
    (void)v; (void)job; (void)oid; (void)now;
    return 0;
}
int vision_done(vision_client_t *v, uint16_t job, uint16_t oid,
                uint8_t box, int ok, uint32_t now)
{
    if (!item_allowed(v,job,oid,now)) return 0;
    if (ok) {
        if (v->state != RESULT_OK || box != v->result.box) return 0;
    } else {
        if (v->state != RESULT_OK && v->state != RESULT_FREE &&
            v->state != RESULT_BLOCK && v->state != RESULT_VIEW) return 0;
        if (box != 0 && box != v->result.box) return 0;
    }
    char j[8],o[8],b[8]; snprintf(j,sizeof(j),"%u",(unsigned)job);
    snprintf(o,sizeof(o),"%u",(unsigned)oid); snprintf(b,sizeof(b),"%u",(unsigned)box);
    const char *f[]={j,o,b,ok ? "OK":"FAIL"};
    if (ok) v->phase_deadline=now+SORT2_SCREEN_WINDOW_MS;
    return send_cmd(v,"DONE",f,4,ok ? DONE_WAIT:RELEASE_WAIT,v->config.done_ms,now);
}
int vision_shown(vision_client_t *v, uint16_t job, uint16_t oid, uint32_t now)
{
    if (!item_allowed(v,job,oid,now) || v->state != DISPLAY_READY) return 0;
    char j[8],o[8]; snprintf(j,sizeof(j),"%u",(unsigned)job);
    snprintf(o,sizeof(o),"%u",(unsigned)oid); const char *f[]={j,o};
    return send_cmd(v,"SHOWN",f,2,SHOWN_WAIT,v->config.shown_ms,now);
}
int vision_abort(vision_client_t *v, uint32_t now)
{
    if (!v) return 0;
    check_deadline(v,now);
    if (!available(v) || (v->state != RESULT_OK && v->state != RESULT_VIEW &&
        v->state != RESULT_FREE && v->state != RESULT_BLOCK)) return 0;
    return send_cmd(v,"ABORT",NULL,0,ABORT_WAIT,v->config.ack_ms,now);
}
int vision_recover(vision_client_t *v)
{
    if (v && v->state == UNKNOWN) v->error=VE_RECOVERY_UNCONFIRMED;
    return 0;
}
void vision_feed(vision_client_t *v, const uint8_t *data, uint16_t len, uint32_t now)
{
    if (!v) return;
    check_deadline(v,now);
    link_feed(&v->link,data,len);
}
int vision_poll(vision_client_t *v, uint32_t now, vision_event_t *e)
{
    if (!v || !e) return 0;
    memset(e,0,sizeof(*e));
    check_deadline(v,now);
    if (v->state != UNKNOWN && waiting(v->state) &&
        (uint32_t)(now-v->sent_at) >= v->wait_ms) {
        if (!v->retry_left) fail(v,VE_TIMEOUT);
        else {
            v->retry_left--;
            if (link_retry(&v->link,v->pending_seq)) fail(v,VE_TX_FAIL);
            else { v->sent_at=now; v->wait_ms=v->config.retry_ms; }
        }
    }
    /* Fatal errors take precedence. Older success events are not actionable. */
    if (v->latched_error) {
        v->latched_error=0; e->type=VISION_EVT_ERROR; e->error=v->error;
        return 1;
    }
    if (v->state == UNKNOWN || !v->qcount) return 0;
    *e=v->queue[v->qtail]; v->qtail=(uint8_t)((v->qtail+1u)%VISION_EVENT_CAP);
    v->qcount--;
    return 1;
}
vision_err_t vision_error(const vision_client_t *v)
{
    return v ? v->error : VE_PROTOCOL;
}
void vision_stop(vision_client_t *v)
{
    if (!v) return;
    release(v);
    v->state = UNKNOWN;
    v->deadline_enabled = 0;
    v->qhead = v->qtail = v->qcount = v->latched_error = 0;
}
int vision_is_busy(const vision_client_t *v)
{
    return v && waiting(v->state);
}
