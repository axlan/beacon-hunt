#include "match.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AD_SHORT_NAME 0x08
#define AD_FULL_NAME 0x09
#define AD_MANUFACTURER 0xFF

// Reads `n` bytes in hex, skipping `sep`. Returns what follows, or NULL.
static const char *hex(const char *s, char sep, uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (i && *s == sep) s++;
        if (!isxdigit((unsigned char)s[0]) || !isxdigit((unsigned char)s[1])) return NULL;
        const char pair[3] = {s[0], s[1], 0};
        out[i] = (uint8_t)strtoul(pair, NULL, 16);
        s += 2;
    }
    return s;
}

static bool parse_ibeacon(const char *s, match_t *out)
{
    s = hex(s, '-', out->ibeacon, 16);
    out->ibeacon_len = 16;
    while (s && *s == '/' && out->ibeacon_len < 20) {
        char *end;
        if (!isdigit((unsigned char)s[1])) return false;
        unsigned long v = strtoul(s + 1, &end, 10);
        if (v > 0xFFFF) return false;
        out->ibeacon[out->ibeacon_len++] = v >> 8;
        out->ibeacon[out->ibeacon_len++] = v & 0xFF;
        s = end;
    }
    return s && !*s;
}

bool match_parse(const beacon_t *b, match_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!!b->mac + !!b->name + !!b->ibeacon != 1) return false;
    bool ok;
    if (b->mac) {
        const char *end = hex(b->mac, ':', out->mac, 6);
        ok = end && !*end;
        out->by = MATCH_MAC;
    } else if (b->name) {
        ok = b->name[0] != 0;
        out->name = b->name;
        out->by = MATCH_NAME;
    } else {
        ok = parse_ibeacon(b->ibeacon, out);
        out->by = MATCH_IBEACON;
    }
    if (!ok) out->by = MATCH_NOTHING;
    return ok;
}

void mac_format(const uint8_t m[6], char out[MAC_TEXT_SIZE])
{
    snprintf(out, MAC_TEXT_SIZE, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

void ibeacon_format(const uint8_t u[20], char out[IBEACON_TEXT_SIZE])
{
    snprintf(out, IBEACON_TEXT_SIZE,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x/%d/%d", u[0], u[1], u[2], u[3],
             u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15], u[16] << 8 | u[17],
             u[18] << 8 | u[19]);
}

// The next field of an advertisement: a length, a type and the data.
static bool next_field(const uint8_t **p, size_t *left, uint8_t *type, const uint8_t **data, size_t *len)
{
    if (*left < 2 || (*p)[0] < 1 || (size_t)(*p)[0] + 1 > *left) return false;
    *type = (*p)[1];
    *data = *p + 2;
    *len = (*p)[0] - 1;
    *left -= *len + 2;
    *p += *len + 2;
    return true;
}

bool adv_name(const uint8_t *adv, size_t len, char *out, size_t cap)
{
    uint8_t type;
    const uint8_t *data;
    size_t n;
    out[0] = 0;
    while (next_field(&adv, &len, &type, &data, &n)) {
        if (type != AD_FULL_NAME && type != AD_SHORT_NAME) continue;
        if (n > cap - 1) n = cap - 1;
        memcpy(out, data, n);
        out[n] = 0;
        return n > 0;
    }
    return false;
}

const uint8_t *adv_ibeacon(const uint8_t *adv, size_t len)
{
    static const uint8_t PREFIX[] = {0x4C, 0x00, 0x02, 0x15};
    uint8_t type;
    const uint8_t *data;
    size_t n;
    while (next_field(&adv, &len, &type, &data, &n)) {
        if (type == AD_MANUFACTURER && n >= 24 && !memcmp(data, PREFIX, sizeof(PREFIX))) return data + 4;
    }
    return NULL;
}

bool match_adv(const match_t *m, const uint8_t mac[6], const uint8_t *adv, size_t len)
{
    if (m->by == MATCH_MAC) return !memcmp(mac, m->mac, 6);
    if (m->by == MATCH_NAME) {
        char name[32];  // an advertisement has 31 bytes
        return adv_name(adv, len, name, sizeof(name)) && !strcmp(name, m->name);
    }
    if (m->by == MATCH_IBEACON) {
        const uint8_t *id = adv_ibeacon(adv, len);
        return id && !memcmp(id, m->ibeacon, m->ibeacon_len);
    }
    return false;
}
