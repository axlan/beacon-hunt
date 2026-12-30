// Recognizes a beacon in Bluetooth advertisements. Pure C, host-tested.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// A beacon to search for. Give one of `mac`, `name` and `ibeacon`.
typedef struct {
    const char *label;        // for the logs and commands
    const char *const *icon;  // see icons.h
    const char *mac;          // "aa:bb:cc:dd:ee:ff"
    const char *name;         // the advertised name, in full
    const char *ibeacon;      // "uuid", "uuid/major" or "uuid/major/minor"
} beacon_t;

typedef struct {
    enum { MATCH_NOTHING, MATCH_MAC, MATCH_NAME, MATCH_IBEACON } by;
    uint8_t mac[6];
    const char *name;
    uint8_t ibeacon[20];  // UUID, major and minor, as they are sent
    size_t ibeacon_len;   // how much of it counts
} match_t;

// False if the beacon does not have exactly one valid ID.
bool match_parse(const beacon_t *b, match_t *out);

// The reverse: text that a beacon_t takes as `mac` or `ibeacon`.
#define MAC_TEXT_SIZE sizeof("aa:bb:cc:dd:ee:ff")
#define IBEACON_TEXT_SIZE sizeof("00112233-4455-6677-8899-aabbccddeeff/65535/65535")
void mac_format(const uint8_t mac[6], char out[MAC_TEXT_SIZE]);
void ibeacon_format(const uint8_t id[20], char out[IBEACON_TEXT_SIZE]);

// `mac` is in the order it is written. `adv` is the advertisement's payload, or
// that of a scan response. Trusts nothing in it.
bool match_adv(const match_t *m, const uint8_t mac[6], const uint8_t *adv, size_t len);

// Copies the name in an advertisement. False, and an empty string, without one.
bool adv_name(const uint8_t *adv, size_t len, char *out, size_t cap);

// The 20 bytes of UUID, major and minor of an iBeacon, or NULL.
const uint8_t *adv_ibeacon(const uint8_t *adv, size_t len);
