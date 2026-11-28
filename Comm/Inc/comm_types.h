#ifndef SMARTSORTER_COMM_TYPES_H
#define SMARTSORTER_COMM_TYPES_H
#include <stdint.h>
#define VISION_NAME_MAX 32u
#define VISION_NAME_CAP (VISION_NAME_MAX + 1u)
typedef enum {
    VS_OK, VS_NEED_VIEW, VS_NO_OBJECT, VS_LOW_CONF, VS_CONFLICT,
    VS_BOX_FULL, VS_UNCALIBRATED, VS_OUT_OF_RANGE,
    VS_NO_SAFE_PICK, VS_SCAN_TIMEOUT, VS_SEG_MODEL_REQUIRED,
    VS_CLASS_ROUTES_REQUIRED, VS_PICK_SETUP_REQUIRED, VS_BACKGROUND_REQUIRED,
    VS_BAD_SEG_MASK, VS_BAD_SEG_INPUT_FORMAT, VS_BAD_CALIBRATION, VS_BAD_FRAME,
    VS_ROUND_COMPLETE
} vision_status_t;
typedef enum {
    VE_NONE, VE_TIMEOUT, VE_BUDGET, VE_RESTARTED, VE_PROTOCOL,
    VE_EVT_OVERFLOW, VE_TX_FAIL, VE_REMOTE, VE_RECOVERY_UNCONFIRMED
} vision_err_t;
typedef struct {
    uint16_t job, oid;
    vision_status_t status;
    uint8_t box, mark;
    int16_t x10, y10, yaw10;
    uint16_t confidence;
} vision_result_t;
typedef struct {
    uint16_t job, oid;
    uint8_t box, image_id;
    uint16_t total;
    char name_utf8[VISION_NAME_CAP];
} vision_display_t;
#endif
