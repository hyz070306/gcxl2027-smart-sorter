#include "screen_client.h"
#include "test_util.h"
#include <string.h>

typedef struct {
    uint8_t bytes[96];
    uint16_t length;
    unsigned writes;
    int fail;
} fake_screen_t;

static int capture(const uint8_t *bytes, uint16_t length, void *user)
{
    fake_screen_t *fake = user;
    if (fake->fail || length > sizeof(fake->bytes)) return -1;
    memcpy(fake->bytes, bytes, length);
    fake->length = length;
    ++fake->writes;
    return 0;
}

int test_screen_client(void)
{
    static const uint8_t ack[] = {1, 255, 255, 255};
    static const uint8_t duplicate[] = {1, 255, 255, 255, 1, 255, 255, 255};
    static const uint8_t denied[] = {0x1a, 255, 255, 255};
    static const char *const expected[] = {
        "tName.txt=\"Cube\"", "nIndex.val=3", "nTotal.val=4", "pItem.pic=2"
    };
    fake_screen_t fake = {0};
    comm_io_t io = {capture, &fake};
    screen_client_t screen;
    screen_item_t item = {7, 9, 3, 4, 2, "Cube"};
    screen_init(&screen, io);
    CHECK_EQ(screen_show(&screen, &item, 50), 0);
    item.oid = 10;
    strcpy(item.name, "Changed");
    CHECK_EQ(screen_show(&screen, &item, 50), -1);
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t tick = 10 * i;
        screen_poll(&screen, tick);
        screen_poll(&screen, tick + 1);
        CHECK_EQ(fake.writes, i + 1);
        size_t length = strlen(expected[i]);
        CHECK(fake.length == length + 3 &&
              memcmp(fake.bytes, expected[i], length) == 0 &&
              memcmp(fake.bytes + length, ack + 1, 3) == 0);
        screen_feed(&screen, ack, 2, tick + 2);
        CHECK_EQ(screen_result(&screen, NULL, NULL), SCREEN_BUSY);
        if (i == 0) {
            /* Complete ACK plus an unsolicited extra ACK in the same read. */
            screen_feed(&screen, duplicate + 2, sizeof(duplicate) - 2, tick + 3);
        } else {
            screen_feed(&screen, ack + 2, 2, tick + 3);
        }
    }
    uint16_t job = 0, oid = 0;
    CHECK_EQ(screen_result(&screen, &job, &oid), SCREEN_APPLIED);
    CHECK_EQ(job, 7);
    CHECK_EQ(oid, 9);
    CHECK_EQ(screen_result(&screen, NULL, NULL), SCREEN_IDLE);

    CHECK_EQ(screen_show(&screen, &item, 50), 0);
    screen_poll(&screen, UINT32_MAX - 10u);
    screen_feed(&screen, ack, sizeof(ack), 40);
    CHECK_EQ(screen_result(&screen, NULL, NULL), SCREEN_TIMEOUT);
    CHECK_EQ(screen_show(&screen, &item, 50), -1);

    screen_init(&screen, io);
    CHECK_EQ(screen_show(&screen, &item, 50), 0);
    screen_poll(&screen, 1);
    screen_feed(&screen, denied, sizeof(denied), 2);
    CHECK_EQ(screen_result(&screen, NULL, NULL), SCREEN_REPLY_ERROR);

    screen_init(&screen, io);
    strcpy(item.name, "Invalid\"Text");
    CHECK_EQ(screen_show(&screen, &item, 50), -1);
    strcpy(item.name, "Cube");
    fake.fail = 1;
    CHECK_EQ(screen_show(&screen, &item, 50), 0);
    screen_poll(&screen, 1);
    CHECK_EQ(screen_result(&screen, NULL, NULL), SCREEN_TX_ERROR);
    return 0;
}
