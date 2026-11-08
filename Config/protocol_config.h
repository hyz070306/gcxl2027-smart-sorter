#ifndef SMARTSORTER_CONFIG_PROTOCOL_CONFIG_H
#define SMARTSORTER_CONFIG_PROTOCOL_CONFIG_H
/* SORT2 wire limits. Name is UTF-8 encoded as hex (32 bytes -> 64 chars). */
#define PROTO_LINE_MAX 256
#define PROTO_FIELD_MAX 12
#define PROTO_FIELD_LEN 65
#define PROTO_RING_SIZE 512
#define LINK_DEDUP_WINDOW 64
#endif
