#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beacons.h"
#include "draw.h"
#include "heat.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s failed: %s\n", __FILE__, __LINE__, __func__, #c); exit(1); } } while (0)
#define RUN(t) do { t(); printf("ok %s\n", #t); } while (0)

#define UUID "7b44b47b-52a1-5381-90c2-f09b6838c5d4"
static const uint8_t MAC[6] = {0xAA, 0xBB, 0xCC, 0, 1, 2};
static const uint8_t IBEACON[] = "\x02\x01\x06\x1a\xff\x4c\x00\x02\x15"
                                 "\x7b\x44\xb4\x7b\x52\xa1\x53\x81\x90\xc2\xf0\x9b\x68\x38\xc5\xd4"
                                 "\x00\x01\x01\x04\xc5";
static const uint8_t NAMED[] = "\x02\x01\x06\x05\x09HUNT";

// The list that is compiled into the toy.
static void every_beacon_is_valid(void)
{
    CHECK(BEACON_COUNT > 0);
    for (int i = 0; i < BEACON_COUNT; i++) {
        match_t m;
        printf("  %s\n", BEACONS[i].label);
        CHECK(match_parse(&BEACONS[i], &m));
        for (int y = 0; y < ICON_SIZE; y++) CHECK(strlen(BEACONS[i].icon[y]) == ICON_SIZE);
    }
}

static bool matches(beacon_t b, const uint8_t *adv, size_t len)
{
    match_t m;
    CHECK(match_parse(&b, &m));
    return match_adv(&m, MAC, adv, len);
}

static void finds_beacons(void)
{
    size_t ib = sizeof(IBEACON) - 1, nm = sizeof(NAMED) - 1;
    CHECK(matches((beacon_t){.mac = "aa:BB:cc:00:01:02"}, NULL, 0));
    CHECK(!matches((beacon_t){.mac = "aa:bb:cc:00:01:03"}, NULL, 0));
    CHECK(matches((beacon_t){.name = "HUNT"}, NAMED, nm));
    CHECK(!matches((beacon_t){.name = "HUN"}, NAMED, nm) && !matches((beacon_t){.name = "HUNT2"}, NAMED, nm));
    CHECK(!matches((beacon_t){.name = "HUNT"}, IBEACON, ib));
    CHECK(matches((beacon_t){.ibeacon = UUID}, IBEACON, ib));
    CHECK(matches((beacon_t){.ibeacon = UUID "/1"}, IBEACON, ib));
    CHECK(matches((beacon_t){.ibeacon = UUID "/1/260"}, IBEACON, ib));
    CHECK(!matches((beacon_t){.ibeacon = UUID "/1/4"}, IBEACON, ib));
    CHECK(!matches((beacon_t){.ibeacon = UUID "/2"}, IBEACON, ib));
}

static void refuses_bad_ids(void)
{
    const beacon_t bad[] = {
        {0}, {.name = ""}, {.name = "a", .mac = "aa:bb:cc:00:01:02"}, {.mac = "aa:bb:cc:00:01"},
        {.mac = "aa:bb:cc:00:01:02:03"}, {.mac = "aa:bb:cc:00:01:0g"}, {.ibeacon = "7b44b47b"}, {.ibeacon = UUID "/"},
        {.ibeacon = UUID "/65536"}, {.ibeacon = UUID "/1/2/3"}, {.ibeacon = UUID "/-1"}, {.ibeacon = UUID "x"},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        match_t m;
        CHECK(!match_parse(&bad[i], &m) && !match_adv(&m, MAC, NAMED, sizeof(NAMED) - 1));
    }
}

// What `nearby` shows can be copied into the list of beacons.
static void formats_ids(void)
{
    match_t m;
    char mac[MAC_TEXT_SIZE], ibeacon[IBEACON_TEXT_SIZE];
    mac_format(MAC, mac);
    CHECK(!strcmp(mac, "aa:bb:cc:00:01:02"));
    CHECK(match_parse(&(beacon_t){.mac = mac}, &m) && !memcmp(m.mac, MAC, 6));

    uint8_t id[20];
    memcpy(id, IBEACON + 9, sizeof(id));
    ibeacon_format(id, ibeacon);
    CHECK(!strcmp(ibeacon, UUID "/1/260"));
    CHECK(match_parse(&(beacon_t){.ibeacon = ibeacon}, &m) && m.ibeacon_len == 20 && !memcmp(m.ibeacon, id, 20));
    memset(id + 16, 0xFF, 4);  // the longest text
    ibeacon_format(id, ibeacon);
    CHECK(!strcmp(ibeacon, UUID "/65535/65535"));
    CHECK(match_parse(&(beacon_t){.ibeacon = ibeacon}, &m) && !memcmp(m.ibeacon, id, 20));
}

static void survives_noise(void)
{
    match_t name, ib;
    match_parse(&(beacon_t){.name = "HUNT"}, &name);
    match_parse(&(beacon_t){.ibeacon = UUID}, &ib);
    srand(1);
    for (int i = 0; i < 200000; i++) {
        size_t len = rand() % 32;
        uint8_t *p = malloc(len ? len : 1);  // so that the sanitizer sees every overrun
        for (size_t j = 0; j < len; j++) p[j] = rand() % 4 ? rand() % 32 : rand();
        match_adv(&name, MAC, p, len);
        match_adv(&ib, MAC, p, len);
        free(p);
    }
    for (size_t len = 0; len < sizeof(IBEACON) - 2; len++) CHECK(!match_adv(&ib, MAC, IBEACON, len));
}

static void smooths_the_signal(void)
{
    heat_t h = {0};
    CHECK(heat_level(&h, 0, 5000, -95, -45) < 0);
    heat_sample(&h, -70, 1000, 1000);
    float l = heat_level(&h, 1000, 5000, -95, -45);
    CHECK(l > 0.49f && l < 0.51f);
    heat_sample(&h, -90, 1100, 1000);  // one bad reading hardly shows
    CHECK(h.rssi > -73);
    for (int t = 1200; t < 6000; t += 100) heat_sample(&h, -45, t, 1000);
    CHECK(heat_level(&h, 6000, 5000, -95, -45) > 0.97f);
    CHECK(heat_level(&h, 11500, 5000, -95, -45) < 0);  // lost
    heat_sample(&h, -95, 11600, 1000);                 // and found again, without the old value
    CHECK(heat_level(&h, 11600, 5000, -95, -45) == 0);
    // Across the wrap of the clock, and with useless settings.
    h = (heat_t){0};
    heat_sample(&h, -60, UINT32_MAX - 10, 1000);
    heat_sample(&h, -60, 20, 1000);
    CHECK(heat_level(&h, 30, 5000, -45, -95) == 0 && h.rssi == -60);
}

static void fills_the_bar(void)
{
    uint8_t b[84];
    int before = -1;
    for (int i = 0; i <= 1000; i++) {
        bar_fill(b, 84, i / 1000.f, 200, 0);
        int sum = 0;
        for (int j = 0; j < 84; j++) sum += b[j];
        CHECK(sum >= before && b[0] == 200);  // only ever grows
        before = sum;
    }
    CHECK(b[83] == 200);
    bar_fill(b, 84, 0.5f, 200, 0);
    CHECK(b[41] == 200 && !b[42]);
    for (uint32_t t = 0; t < 5000; t += 40) {
        bar_fill(b, 84, -1, 200, t);
        int lit = 0;
        for (int j = 0; j < 84; j++) lit += b[j] > 0;
        CHECK(lit == 1);
    }
}

static void draws(void)
{
    screen_t s = {0};
    const char *dot[16];
    for (int i = 0; i < 16; i++) dot[i] = i ? "................" : "#...............";
    draw_icon(s, dot, 32, 8, 4);
    CHECK(s[128 + 32] == 0x0F && s[128 + 35] == 0x0F && !s[128 + 36] && !s[128 + 31] && !s[32]);
    draw_icon(s, BEACONS[0].icon, 120, 60, 4);  // runs off the screen
    draw_icon(s, BEACONS[0].icon, -10, -10, 4);
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) {  // any argument: show the icons as on the display
        for (int i = 0; i < BEACON_COUNT; i++) {
            puts(BEACONS[i].label);
            for (int y = 0; y < ICON_SIZE; y++) {
                for (int x = 0; x < ICON_SIZE; x++) fputs(BEACONS[i].icon[y][x] == '#' ? "██" : "  ", stdout);
                puts("");
            }
        }
        return 0;
    }
    RUN(every_beacon_is_valid);
    RUN(finds_beacons);
    RUN(refuses_bad_ids);
    RUN(formats_ids);
    RUN(survives_noise);
    RUN(smooths_the_signal);
    RUN(fills_the_bar);
    RUN(draws);
    return 0;
}
