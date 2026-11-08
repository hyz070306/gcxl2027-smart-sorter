/* Compile the actual App with fake UART/time/mechanics. Including the source
 * gives this test read-only access to its private state without a production
 * debug API. Fixture-only mutations below deliberately emulate stale actions. */
#include <stdlib.h>
#include "../App/Src/app_main.c"

static uint32_t clock_ms;
static uint8_t start_button, motion_done, drop_level;
static unsigned picks, drops, aborts, done_frames, shown_frames, checks;
static uint16_t remote_seq;
static char rx[4096];
static size_t rx_len, rx_pos;
struct bsp_uart_s { int unused; };
static struct bsp_uart_s uart;

#define EXPECT(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "app_identity:%d: %s\n", __LINE__, #x); exit(1); \
} } while (0)

void bsp_time_init(void) {}
uint32_t bsp_now_ms(void) { return clock_ms; }
void bsp_uart_init_all(void) {}
bsp_uart_t *bsp_uart_vision(void) { return &uart; }
bsp_uart_t *bsp_uart_screen(void) { return &uart; }
int bsp_uart_write(bsp_uart_t *u, const uint8_t *buf, uint16_t len)
{
    (void)u;
    char line[PROTO_LINE_MAX]; proto_frame_t fr;
    EXPECT(len < sizeof(line));
    memcpy(line, buf, len); line[len] = '\0';
    EXPECT(proto_parse(line, &fr) == PROTO_OK);
    if (fr.id == MSG_DONE) { ++done_frames; EXPECT(!strcmp(fr.f[2], "3")); }
    if (fr.id == MSG_SHOWN) ++shown_frames;
    return len;
}
uint16_t bsp_uart_read(bsp_uart_t *u, uint8_t *buf, uint16_t cap)
{
    (void)u;
    size_t n = rx_len - rx_pos;
    if (n > cap) n = cap;
    memcpy(buf, rx + rx_pos, n); rx_pos += n;
    return (uint16_t)n;
}
uint32_t bsp_uart_err_count(bsp_uart_t *u) { (void)u; return 0; }
void bsp_servo_init(void) {}
void bsp_servo_set(uint8_t i, uint16_t p) { (void)i; (void)p; }
void bsp_motor_init(void) {}
void bsp_motor_stop(uint8_t i) { (void)i; }
void bsp_stepper_init(void) {}
void bsp_stepper_stop(void) {}
void bsp_sensor_init(void) {}
void bsp_sensor_inject_start(void) { start_button = 1; }
uint8_t bsp_sensor_start_pressed(void)
{ uint8_t v = start_button; start_button = 0; return v; }
uint8_t bsp_sensor_batt_ok(void) { return 1; }
uint8_t bsp_sensor_drop_ok(void) { return drop_level; }
void bsp_light_init(void) {}
void bsp_light_on(void) {}
void bsp_light_off(void) {}
void bsp_motion_init(void) {}
void bsp_motion_home(void) { motion_done = 0; }
void bsp_motion_goto(int16_t x, int16_t y)
{ (void)x; (void)y; ++picks; motion_done = 0; }
void bsp_motion_drop_to_box(uint8_t box)
{ EXPECT(box == 3); ++drops; motion_done = 0; }
void bsp_motion_abort(void) { ++aborts; motion_done = 0; }
void bsp_motion_tick(uint32_t now) { (void)now; }
uint8_t bsp_motion_done(void) { return motion_done; }

static void poll(void) { clock_ms += APP_LOOP_MS; app_poll(); }
static void send_frame(const char *type, const char *const *f, uint8_t nf)
{
    int n = proto_build(rx, sizeof(rx), 'M', ++remote_seq, type, f, nf);
    EXPECT(n > 0); rx_pos = 0; rx_len = (size_t)n;
    poll(); EXPECT(rx_pos == rx_len);
}
static void result(const char *job, const char *oid, const char *box, const char *x)
{
    const char *f[] = {job, oid, "OK", box, "C", x, "200", "0", "950"};
    send_frame("RESULT2", f, 9);
}
static void display(const char *oid, const char *box, const char *total,
                    const char *name)
{
    const char *f[] = {"1", oid, box, "3", total, name};
    send_frame("DISPLAY2", f, 6);
}
static void begin(void)
{
    clock_ms = 0; picks = drops = aborts = done_frames = shown_frames = 0;
    rx_len = rx_pos = 0; remote_seq = 100; start_button = 0;
    motion_done = 0; drop_level = 1; app_init();
    poll(); EXPECT(g_sm.st == SM_HOME);
    motion_done = 1; poll(); EXPECT(g_sm.st == SM_READY);
    uint32_t touched = g_sm.last_act_ms;
    poll(); EXPECT(g_sm.last_act_ms == touched); /* Done level consumed once. */
    start_button = 1; poll(); poll(); EXPECT(g_sm.st == SM_WAIT_RESULT);
}
static void place(void)
{
    result("1", "1", "3", "100");
    EXPECT(g_sm.st == SM_PICK && picks == 1);
    EXPECT(g_motion.job == 1 && g_motion.oid == 1 && g_motion.phase == SM_PICK);
    motion_done = 1; poll(); EXPECT(g_sm.st == SM_PLACE);
    poll(); EXPECT(drops == 1 && g_drop.job == 1 && g_drop.oid == 1);
    motion_done = 1; poll(); EXPECT(g_sm.st == SM_VERIFY);
}
int main(void)
{
    begin();
    result("1", "2", "3", "100");
    result("2", "1", "3", "100");
    result("invalid", "1", "3", "100");
    result("1", "1", "259", "100"); /* Must not wrap to box 3. */
    result("1", "1", "3", "invalid");
    EXPECT(g_sm.st == SM_WAIT_RESULT && picks == 0 && g_sm.bm.feat_used == 0);
    EXPECT(g_sm.rejected_events == 5);
    const char *err[] = {"60000", "OLD_ERROR"};
    send_frame("ERROR", err, 2); EXPECT(g_sm.st == SM_WAIT_RESULT);
    place();
#if !BSP_STUB_MOTION
    /* A stuck high from the previous drop is not evidence for this item. */
    for (unsigned i = 0; i < 10; ++i) poll();
    EXPECT(g_sm.verify_result == 0 && g_sm.placed == 0 && done_frames == 0);
    drop_level = 0; poll(); EXPECT(g_sm.verify_result == 0);
    drop_level = 1; poll(); EXPECT(g_sm.verify_result == 1);
#else
    EXPECT(g_sm.verify_result == 1); /* Explicit simulation only. */
#endif
    poll(); EXPECT(g_sm.st == SM_DISPLAY && done_frames == 1);
    EXPECT(g_sm.placed == 1 && g_sm.success == 0 && boxmap_count(&g_sm.bm, 3) == 1);
    poll(); poll(); EXPECT(done_frames == 1);
    display("2", "3", "1", "43"); EXPECT(g_sm.st == SM_DISPLAY);
    char name[65]; memset(name, '4', 64); name[64] = '\0';
    display("1", "3", "1", name);
    EXPECT(strlen(g_disp.name) == 32 && g_disp.total == 1);
#if !BSP_STUB_MOTION
    EXPECT(g_sm.st == SM_SHOW);
    sm_on_shown(&g_sm, 1, 1, clock_ms); /* Emulate tagged screen completion. */
#endif
    poll(); poll(); EXPECT(g_sm.st == SM_WAIT_RESULT && g_sm.oid == 2);
    result("1", "1", "2", "100");
    EXPECT(g_sm.st == SM_WAIT_RESULT && g_sm.box == 0 && picks == 1);
    EXPECT(boxmap_box_of(&g_sm.bm, 2) == 3 && g_sm.placed == 1);

    for (unsigned bad = 0; bad < 2; ++bad) {
        begin(); place();
#if !BSP_STUB_MOTION
        drop_level = 0; poll(); drop_level = 1; poll();
#endif
        poll();
        display("1", bad ? "3" : "2", bad ? "2" : "1", "43");
        EXPECT(g_sm.st == SM_FAULT && g_sm.err == SM_ERR_DISPLAY);
        EXPECT(g_sm.placed == 1 && boxmap_count(&g_sm.bm, 3) == 1);
        EXPECT(aborts == 1 && !g_motion.pending && !g_drop.pending);
    }
#if !BSP_STUB_MOTION
    begin(); place();
    for (unsigned i = 0; i < T_VERIFY_MS / APP_LOOP_MS + 3; ++i) poll();
    EXPECT(g_sm.st == SM_FAULT && g_sm.err == SM_ERR_VERIFY);
    EXPECT(drops == 1 && done_frames == 0 && g_sm.placed == 0);
#endif
    /* A completion belongs to its launch identity, not the live state. */
    begin(); result("1", "1", "3", "100");
    g_sm.oid = 2; /* Fault injection: pending old PICK finishes after item change. */
    motion_done = 1; poll();
    EXPECT(g_sm.st == SM_PICK && drops == 0 && g_sm.rejected_events == 1);
    printf("app_identity: PASS (stub=%d, %u checks)\n", BSP_STUB_MOTION, checks);
    return 0;
}
