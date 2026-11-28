#include "test_util.h"
#include "vision_client.h"
#include <stdint.h>
#include <string.h>

typedef struct {
    char tx[8192];
    uint16_t len;
    int reject;
} fake_t;
static fake_t io;
static vision_client_t v;
static vision_event_t event;
static uint16_t remote_seq;
static uint32_t clock_ms;
static int write_bytes(const uint8_t *buf, uint16_t len, void *user)
{
    fake_t *f=user;
    if (f->reject || (unsigned)f->len+len >= sizeof(f->tx)) return -1;
    memcpy(f->tx+f->len,buf,len); f->len=(uint16_t)(f->len+len);
    f->tx[f->len]=0;
    return 0;
}
static const comm_io_t transport={write_bytes,&io};
static void fresh(void)
{
    memset(&io,0,sizeof(io));
    remote_seq=100; clock_ms=0;
    vision_client_init(&v,&transport,NULL);
}
static void reply_seq(char src, uint16_t seq, const char *type,
                      const char *const *fields, uint8_t count)
{
    char raw[256];
    int n=proto_build(raw,sizeof(raw),src,seq,type,fields,count);
    CHECK(n > 0);
    /* Real stream boundary: every frame is delivered in two fragments. */
    vision_feed(&v,(const uint8_t *)raw,(uint16_t)(n/2),clock_ms);
    vision_feed(&v,(const uint8_t *)raw+n/2,(uint16_t)(n-n/2),clock_ms);
}
static void reply(const char *type, const char *const *fields, uint8_t count)
{
    reply_seq('M',remote_seq++,type,fields,count);
}
static void ready(void)
{
    if (v.state == 1u) { /* BOOT_WAIT fixture: SYNC replies HELLO then READY. */
        const char *hello[]={"SORT2","2.2.2"}; reply("HELLO",hello,2);
        const char *idle[]={"IDLE"}; reply("READY",idle,1);
        char seq[8]; snprintf(seq,sizeof(seq),"%u",(unsigned)v.pending_seq);
        const char *sync[]={seq,"SYNC"}; reply("ACK",sync,2);
        return;
    }
    const char *f[]={"IDLE"}; reply("READY",f,1);
}
static void take(vision_evt_t expected)
{
    CHECK_EQ(vision_poll(&v,clock_ms,&event),1);
    CHECK_EQ(event.type,expected);
}
static uint16_t last_seq(void)
{
    /* TX is ASCII and request SEQ is fixed-width at offset 6. */
    const char *s=strrchr(io.tx,'@');
    unsigned seq=0;
    CHECK(s != NULL);
    if (s) CHECK_EQ(sscanf(s,"@V1,C,%4x",&seq),1);
    return (uint16_t)seq;
}
static void ack_seq(uint16_t seq, const char *tag)
{
    char text[8]; snprintf(text,sizeof(text),"%u",(unsigned)seq);
    const char *f[]={text,tag}; reply("ACK",f,2);
}
static void begun(void)
{
    fresh();
    CHECK_EQ(vision_boot(&v,clock_ms),1);
    ready(); take(VISION_EVT_READY);
    CHECK_EQ(vision_begin(&v,1,clock_ms),1);
    ack_seq(last_seq(),"BEGIN"); take(VISION_EVT_BEGIN_ACK);
}
static void scan(uint16_t oid)
{
    CHECK_EQ(vision_scan(&v,1,oid,clock_ms+13000u,clock_ms),1);
}
static void result(uint16_t oid, const char *status, const char *box,
                   const char *mark, const char *x, const char *conf)
{
    char o[8]; snprintf(o,sizeof(o),"%u",(unsigned)oid);
    const char *f[]={"1",o,status,box,mark,x,"200","-300",conf};
    reply("RESULT2",f,9);
}
static void display(uint16_t oid, const char *total, const char *name)
{
    char o[8]; snprintf(o,sizeof(o),"%u",(unsigned)oid);
    const char *f[]={"1",o,"1","2",total,name};
    reply("DISPLAY2",f,6);
}
static void stored(uint16_t oid)
{
    scan(oid); result(oid,"OK","1","A","100","950"); take(VISION_EVT_RESULT);
    CHECK_EQ(event.result.x10,100);
    CHECK_EQ(event.result.yaw10,-300);
    CHECK_EQ(vision_done(&v,1,oid,1,1,clock_ms),1);
}
static void error_is(vision_err_t err)
{
    take(VISION_EVT_ERROR); CHECK_EQ(event.error,err);
    CHECK_EQ(vision_scan(&v,1,20,clock_ms+13000u,clock_ms),0);
}
int test_vision_client(void)
{
    const char *name="E7BAA2E889B2E6ADA3E696B9E4BD9341";
    /* Complete two-item client loop, consuming real encoded wire replies. */
    begun();
    for (uint16_t oid=1; oid<=2; ++oid) {
        stored(oid);
        display(oid,oid==1 ? "1":"2",name);
        take(VISION_EVT_DISPLAY);
        CHECK_EQ(event.display.total,oid);
        CHECK(strcmp(event.display.name_utf8,"红色正方体A")==0);
        CHECK_EQ(vision_scan(&v,1,3,13000,clock_ms),0);
        CHECK_EQ(vision_shown(&v,1,oid,clock_ms),1);
        ready();
        CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
        ack_seq((uint16_t)(last_seq()-1u),"SHOWN");
        CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
        ack_seq(last_seq(),"SHOWN"); take(VISION_EVT_SHOWN_ACK);
    }

    /* BEGIN must wait for both readiness and the matching ACK request SEQ. */
    fresh(); CHECK_EQ(vision_begin(&v,1,0),0);
    CHECK_EQ(vision_boot(&v,0),1);
    const char *hb[]={"READY"}; reply("HB",hb,1);
    const char *pong[]={"1"}; reply("PONG",pong,1);
    CHECK_EQ(vision_poll(&v,0,&event),0);
    CHECK_EQ(vision_begin(&v,1,0),0);
    ready(); /* Event must be consumed before a new request. */
    CHECK_EQ(vision_begin(&v,1,0),0); take(VISION_EVT_READY);
    CHECK_EQ(vision_begin(&v,1,0),1);
    uint16_t request=last_seq();
    ack_seq((uint16_t)(request+1u),"BEGIN");
    CHECK_EQ(vision_poll(&v,0,&event),0);
    CHECK(vision_is_busy(&v));
    ack_seq(request,"BEGIN"); take(VISION_EVT_BEGIN_ACK);

    /* Raw bytes of retransmission must remain identical, including SEQ/CRC. */
    begun(); scan(1);
    char original[256]; strcpy(original,strrchr(io.tx,'@'));
    uint16_t before=io.len;
    clock_ms=3500; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    CHECK(strcmp(io.tx+before,original)==0);
    clock_ms=4700; error_is(VE_TIMEOUT);
    ready(); reply("HB",hb,1);
    CHECK_EQ(vision_begin(&v,2,clock_ms),0);
    CHECK_EQ(vision_recover(&v),0);
    CHECK_EQ(vision_error(&v),VE_RECOVERY_UNCONFIRMED);

    /* Matching job/oid, strict numeric parsing, source filtering. */
    begun(); scan(1);
    result(2,"OK","1","A","100","950");
    CHECK_EQ(vision_poll(&v,0,&event),0);
    const char *wrongjob[]={"2","1","OK","1","A","100","200","0","950"};
    reply("RESULT2",wrongjob,9);
    CHECK_EQ(vision_poll(&v,0,&event),0);
    const char *valid[]={"1","1","OK","1","A","100","200","0","950"};
    reply_seq('C',remote_seq,"RESULT2",valid,9);
    reply("RESULT2",valid,9); take(VISION_EVT_RESULT);

    begun(); scan(1); result(1,"OK","1","A","12oops","950"); error_is(VE_PROTOCOL);
    begun(); scan(1); result(1,"OK","1","A","100","1001"); error_is(VE_PROTOCOL);
    begun(); scan(1); result(1,"OK","0","A","100","950"); error_is(VE_PROTOCOL);
    begun(); scan(1); result(1,"OK","1","A","-32768","950");
    take(VISION_EVT_RESULT); CHECK_EQ(event.result.x10,-32768);

    /* VIEW is disabled in 2.2.2; a held legacy candidate still needs release. */
    begun(); scan(1); result(1,"NEED_VIEW","0","-","100","950");
    take(VISION_EVT_RESULT);
    CHECK_EQ(vision_scan(&v,1,2,13000,0),0);
    CHECK_EQ(vision_view(&v,1,2,0),0);
    CHECK_EQ(vision_view(&v,1,1,0),0);
    CHECK_EQ(vision_done(&v,1,1,0,0,0),1);
    ack_seq(last_seq(),"RELEASED"); take(VISION_EVT_RELEASED);

    /* A failed VIEW still holds the physical object: do not enable SCAN. */
    begun(); scan(1); result(1,"NEED_VIEW","0","-","100","950");
    take(VISION_EVT_RESULT); CHECK_EQ(vision_view(&v,1,1,0),0);
    CHECK_EQ(vision_scan(&v,1,2,13000,0),0);
    CHECK_EQ(vision_abort(&v,0),1);

    /* DONE,FAIL releases one item and preserves successful count/job. */
    begun(); stored(1); display(1,"1",name); take(VISION_EVT_DISPLAY);
    CHECK_EQ(vision_shown(&v,1,1,0),1); ack_seq(last_seq(),"SHOWN"); take(VISION_EVT_SHOWN_ACK);
    scan(2); result(2,"OK","1","A","100","950"); take(VISION_EVT_RESULT);
    CHECK_EQ(vision_done(&v,1,2,1,0,0),1);
    ack_seq(last_seq(),"ABORTED"); CHECK_EQ(vision_poll(&v,0,&event),0);
    ack_seq(last_seq(),"RELEASED"); take(VISION_EVT_RELEASED);
    CHECK_EQ(vision_begin(&v,2,0),0);
    stored(3); display(3,"2",name); take(VISION_EVT_DISPLAY);
    CHECK_EQ(event.display.total,2);

    /* Lost DONE / SHOWN replies resend only that command, never new SCAN. */
    begun(); stored(1); strcpy(original,strrchr(io.tx,'@')); before=io.len;
    clock_ms=1500; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    CHECK(strcmp(io.tx+before,original)==0);
    display(1,"1",name); take(VISION_EVT_DISPLAY);
    CHECK_EQ(vision_shown(&v,1,1,clock_ms),1);
    strcpy(original,strrchr(io.tx,'@')); before=io.len;
    clock_ms+=1200; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    CHECK(strcmp(io.tx+before,original)==0);
    ack_seq(last_seq(),"SHOWN"); take(VISION_EVT_SHOWN_ACK);

    /* Duplicate accepted RESULT/DISPLAY only produce a single event. */
    begun(); scan(1); uint16_t duplicate_seq=remote_seq;
    reply_seq('M',duplicate_seq,"RESULT2",valid,9);
    reply_seq('M',duplicate_seq,"RESULT2",valid,9);
    remote_seq++; take(VISION_EVT_RESULT);
    CHECK_EQ(vision_poll(&v,0,&event),0);
    CHECK_EQ(v.link.rx_dup,1);
    CHECK_EQ(vision_done(&v,1,1,1,1,0),1);
    const char *disp[]={"1","1","1","2","1",name};
    duplicate_seq=remote_seq++;
    reply_seq('M',duplicate_seq,"DISPLAY2",disp,6);
    reply_seq('M',duplicate_seq,"DISPLAY2",disp,6);
    take(VISION_EVT_DISPLAY); CHECK_EQ(vision_poll(&v,0,&event),0);

    /* HELLO using an old RX SEQ still reports reboot ahead of queued success. */
    const char *hello[]={"SORT2","2.2.2"};
    reply_seq('M',duplicate_seq,"HELLO",hello,2);
    error_is(VE_RESTARTED);
    CHECK_EQ(vision_begin(&v,2,0),0);

    /* Deadline can expire during a wait OR while App performs mechanical work. */
    begun(); clock_ms=UINT32_MAX-100u;
    CHECK_EQ(vision_scan(&v,1,1,99u,clock_ms),1);
    clock_ms=98u; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    clock_ms=99u; error_is(VE_BUDGET);
    begun(); scan(1); result(1,"OK","1","A","100","950"); take(VISION_EVT_RESULT);
    clock_ms=13000; CHECK_EQ(vision_done(&v,1,1,1,1,clock_ms),0);
    error_is(VE_BUDGET);

    /* Invalid UTF-8, wrong totals, and premature replies cannot show success. */
    begun(); stored(1); display(1,"2",name); error_is(VE_PROTOCOL);
    begun(); stored(1); display(1,"1","C080"); error_is(VE_PROTOCOL);
    begun(); stored(1); display(1,"1","EDA080"); error_is(VE_PROTOCOL);
    begun(); stored(1);
    char hex32[65]; memset(hex32,'4',64); hex32[64]=0; /* 32 ASCII 'D' */
    display(1,"1",hex32); take(VISION_EVT_DISPLAY);
    CHECK_EQ(strlen(event.display.name_utf8),32);

    /* Transport failure and boot without READY do not unlock commands. */
    fresh(); io.reject=1; CHECK_EQ(vision_boot(&v,0),0); error_is(VE_TX_FAIL);
    fresh(); CHECK_EQ(vision_boot(&v,0),1);
    clock_ms=10000; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    clock_ms=11200; error_is(VE_TIMEOUT);

    /* A wrong/oversized SEQ field is rejected, not truncated to four digits. */
    char badhead[]="V1,M,00001,READY,IDLE";
    char raw[128];
    uint16_t crc=proto_crc16((const uint8_t *)badhead,(uint32_t)strlen(badhead));
    snprintf(raw,sizeof(raw),"@%s*%04X",badhead,(unsigned)crc);
    proto_frame_t frame;
    CHECK_EQ(proto_parse(raw,&frame),PROTO_ERR_FORMAT);

    /* CRC error does not become a result; following valid frame still works. */
    begun(); scan(1);
    const char *bad="@V1,M,000B,RESULT2,1,1,OK,1,A,100,201,-300,950*9851\r\n";
    vision_feed(&v,(const uint8_t *)bad,(uint16_t)strlen(bad),0);
    CHECK_EQ(vision_poll(&v,0,&event),0);
    result(1,"OK","1","A","100","950"); take(VISION_EVT_RESULT);

    /* Free/blocked outcomes never become automatic rescan via an idle HB. */
    static const char *const statuses[]={
        "LOW_CONF","NO_OBJECT","CONFLICT","BOX_FULL","UNCALIBRATED","OUT_OF_RANGE"
    };
    for (unsigned i=0;i<sizeof(statuses)/sizeof(statuses[0]);++i) {
        begun(); scan(1); result(1,statuses[i],"0","-","100","0");
        take(VISION_EVT_RESULT); reply("HB",hb,1);
        CHECK_EQ(vision_scan(&v,1,2,13000,0),0);
        CHECK_EQ(vision_abort(&v,0),1);
        ack_seq(last_seq(),"ABORTED"); take(VISION_EVT_ABORTED);
        CHECK_EQ(vision_begin(&v,2,0),0);
    }
    /* Pending replies cannot start a new command before App consumes events. */
    begun(); scan(1); result(1,"OK","1","A","100","950");
    CHECK_EQ(vision_done(&v,1,1,1,1,0),0);
    take(VISION_EVT_RESULT); CHECK_EQ(vision_done(&v,1,1,1,1,0),1);

    /* Prior error/late result never turns UNKNOWN back into success. */
    begun(); scan(1);
    const char *remote_error[]={"0","TASK_TIMEOUT"};
    reply("ERROR",remote_error,2); result(1,"OK","1","A","100","950");
    error_is(VE_REMOTE); CHECK_EQ(vision_poll(&v,0,&event),0);

    /* Queue saturation is a defensive fixture: real single-flight requests
     * normally keep at most one business event outstanding. Saturation must
     * latch an error outside that same queue, never overwrite older payloads. */
    fresh(); CHECK_EQ(vision_boot(&v,0),1);
    v.qcount=VISION_EVENT_CAP; v.queue[0].type=VISION_EVT_RESULT;
    ready(); error_is(VE_EVT_OVERFLOW);
    CHECK_EQ(v.queue[0].type,VISION_EVT_RESULT);
    CHECK_EQ(vision_poll(&v,0,&event),0);

    /* Config bounds and TX failure during retry are observable. */
    fresh(); vision_config_t cfg=vision_default_config(); cfg.scan_ms=0;
    vision_client_init(&v,&transport,&cfg); error_is(VE_PROTOCOL);
    begun(); scan(1); io.reject=1; clock_ms=3500;
    error_is(VE_TX_FAIL);

    /* ACK retransmit and local reset preserve monotonically advancing SEQ. */
    fresh(); CHECK_EQ(vision_boot(&v,0),1); ready(); take(VISION_EVT_READY);
    CHECK_EQ(vision_begin(&v,1,0),1);
    request=last_seq(); before=io.len; strcpy(original,strrchr(io.tx,'@'));
    clock_ms=500; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
    CHECK(strcmp(io.tx+before,original)==0);
    ack_seq(request,"BEGIN"); take(VISION_EVT_BEGIN_ACK);
    vision_client_reset(&v);
    CHECK_EQ(vision_boot(&v,clock_ms),1); CHECK(last_seq()>request);

    /* Oversized field is rejected, not accepted with a truncated prefix. */
    char longname[71]; memset(longname,'4',70); longname[70]=0;
    const char *longfields[]={"1","1","1","1","1",longname};
    CHECK(proto_build(raw,sizeof(raw),'M',44,"DISPLAY2",longfields,6)>0);
    CHECK_EQ(proto_parse(raw,&frame),PROTO_ERR_OVERFLOW);

    /* 2.2.2: no standalone READY, no old version or unapproved bench identity. */
    fresh(); CHECK_EQ(vision_boot(&v,0),1);
    CHECK(strstr(io.tx,",SYNC*") != NULL);
    const char *idle[]={"IDLE"}; reply("READY",idle,1);
    CHECK_EQ(vision_poll(&v,0,&event),0);
    const char *oldhello[]={"SORT2","2.2.1"}; reply("HELLO",oldhello,2);
    error_is(VE_PROTOCOL);
    fresh(); CHECK_EQ(vision_boot(&v,0),1);
    const char *benchhello[]={"SORT2-BENCH","2.2.2"}; reply("HELLO",benchhello,2);
#if VISION_ALLOW_BENCH
    reply("READY",idle,1); ack_seq(last_seq(),"SYNC"); take(VISION_EVT_READY);
#else
    error_is(VE_PROTOCOL);
#endif
    /* Unsolicited boot frames do not release the outstanding SYNC request. */
    fresh(); CHECK_EQ(vision_boot(&v,0),1);
    const char *newhello[]={"SORT2","2.2.2"}; reply("HELLO",newhello,2);
    reply("READY",idle,1); CHECK_EQ(vision_poll(&v,0,&event),0);
    ack_seq((uint16_t)(last_seq()+1u),"SYNC"); CHECK_EQ(vision_poll(&v,0,&event),0);
    ack_seq(last_seq(),"SYNC"); take(VISION_EVT_READY);
    CHECK_EQ(vision_begin(&v,1,0),1);

    /* Every top-view rejection can be explicitly released; transport retries
     * keep the same bytes and do not enable a new scan before its ACK. */
    const char *rejects[]={"LOW_CONF","NO_OBJECT","CONFLICT","BOX_FULL",
        "UNCALIBRATED","OUT_OF_RANGE","NO_SAFE_PICK","SCAN_TIMEOUT",
        "SEG_MODEL_REQUIRED","CLASS_ROUTES_REQUIRED","PICK_SETUP_REQUIRED",
        "BACKGROUND_REQUIRED","BAD_SEG_MASK","BAD_SEG_INPUT_FORMAT",
        "BAD_CALIBRATION","BAD_FRAME"};
    for (unsigned i=0; i<sizeof(rejects)/sizeof(rejects[0]); ++i) {
        begun(); scan(1); result(1,rejects[i],"0","-","0","0");
        take(VISION_EVT_RESULT);
        CHECK_EQ(vision_scan(&v,1,2,13000,0),0);
        CHECK_EQ(vision_done(&v,1,1,1,0,0),0);
        CHECK_EQ(vision_done(&v,1,1,0,0,0),1);
        request=last_seq(); before=io.len; strcpy(original,strrchr(io.tx,'@'));
        clock_ms=1500; CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
        CHECK(strcmp(io.tx+before,original)==0);
        ack_seq((uint16_t)(request-1u),"RELEASED");
        CHECK_EQ(vision_poll(&v,clock_ms,&event),0);
        ack_seq(request,"RELEASED"); take(VISION_EVT_RELEASED);
        CHECK_EQ(v.total,0);
        CHECK_EQ(vision_scan(&v,1,1,15000,clock_ms),0);
        CHECK_EQ(vision_scan(&v,1,2,15000,clock_ms),1);
    }
    /* A fully used request space is latched, including across local reset. */
    begun(); v.link.next_seq=65535u; scan(1);
    CHECK_EQ(last_seq(),65535u); CHECK_EQ(v.link.next_seq,0);
    result(1,"LOW_CONF","0","-","0","0"); take(VISION_EVT_RESULT);
    CHECK_EQ(vision_done(&v,1,1,0,0,0),0); error_is(VE_TX_FAIL);
    vision_client_reset(&v); CHECK_EQ(v.link.next_seq,0);
    CHECK_EQ(vision_boot(&v,0),0); error_is(VE_TX_FAIL);
    return 0;
}
