#include "scan.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "clock.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

static const char *TAG = "scan";

#define NEARBY_MAX 24
#define NEARBY_MS 10000

typedef struct {
    uint8_t mac[6];
    int8_t rssi;
    bool has_ibeacon;
    uint8_t ibeacon[20];
    char name[32];
    uint32_t at;  // 0: free
} nearby_t;

static SemaphoreHandle_t s_lock;  // guards the next four
static match_t s_match;
static uint8_t s_mac[6];  // the last sender that matched
static bool s_mac_known;
static nearby_t s_nearby[NEARBY_MAX];
// The latest unread reading in dBm, 0: none. Written under the lock, so that
// none of the previous beacon can follow a selection.
static atomic_int s_reading;

static void remember(const uint8_t mac[6], int8_t rssi, const uint8_t *adv, size_t len)
{
    nearby_t *e = &s_nearby[0];
    for (int i = 0; i < NEARBY_MAX; i++) {
        if (s_nearby[i].at && !memcmp(s_nearby[i].mac, mac, 6)) {
            e = &s_nearby[i];
            break;
        }
        if (s_nearby[i].at < e->at) e = &s_nearby[i];  // the oldest makes room
    }
    if (!e->at || memcmp(e->mac, mac, 6)) {
        memset(e, 0, sizeof(*e));
        memcpy(e->mac, mac, 6);
    }
    e->rssi = rssi;
    e->at = now_ms() | 1;
    // The name can be in the advertisement or in the scan response.
    char name[sizeof(e->name)];
    if (adv_name(adv, len, name, sizeof(name))) strcpy(e->name, name);
    const uint8_t *id = adv_ibeacon(adv, len);
    if (id) {
        memcpy(e->ibeacon, id, sizeof(e->ibeacon));
        e->has_ibeacon = true;
    }
}

static void start(void);

static int on_gap(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) start();
    if (event->type != BLE_GAP_EVENT_DISC) return 0;
    const struct ble_gap_disc_desc *d = &event->disc;
    if (d->rssi >= 0) return 0;  // 127: not measured
    uint8_t mac[6];
    for (int i = 0; i < 6; i++) mac[i] = d->addr.val[5 - i];

    xSemaphoreTake(s_lock, portMAX_DELAY);
    remember(mac, d->rssi, d->data, d->length_data);
    // A name may only be in every other packet. Once it is known who sends it,
    // all of them count.
    bool found = match_adv(&s_match, mac, d->data, d->length_data);
    if (found) {
        memcpy(s_mac, mac, 6);
        s_mac_known = true;
    } else {
        found = s_mac_known && !memcmp(s_mac, mac, 6);
    }
    if (found) s_reading = d->rssi;
    xSemaphoreGive(s_lock);
    return 0;
}

static void start(void)
{
    uint8_t own;
    int rc = ble_hs_id_infer_auto(0, &own);
    struct ble_gap_disc_params p = {
        // 20 of every 30 ms. WiFi shares the radio: listening all the time makes
        // the setup network unusable, and half the time hears clearly less.
        .itvl = 48,
        .window = 32,
    };
    if (!rc) rc = ble_gap_disc(own, BLE_HS_FOREVER, &p, on_gap, NULL);
    if (rc && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "cannot scan: %d", rc);
}

static void on_reset(int reason) { ESP_LOGW(TAG, "Bluetooth restarts: %d", reason); }

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t ble_scan_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "Bluetooth");
    ble_hs_cfg.sync_cb = start;
    ble_hs_cfg.reset_cb = on_reset;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

esp_err_t ble_scan_select(const beacon_t *b)
{
    match_t m;
    bool ok = match_parse(b, &m);
    if (!ok) ESP_LOGE(TAG, "beacon '%s' needs exactly one valid mac, name or ibeacon", b->label);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_match = m;
    s_mac_known = false;
    s_reading = 0;  // that of the previous beacon
    xSemaphoreGive(s_lock);
    return ok ? ESP_OK : ESP_ERR_INVALID_ARG;
}

bool ble_scan_next(int *rssi)
{
    int r = atomic_exchange(&s_reading, 0);
    if (!r) return false;
    *rssi = r;
    return true;
}

void ble_scan_nearby(cJSON *array)
{
    nearby_t *copy = malloc(sizeof(s_nearby));
    if (!copy) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(copy, s_nearby, sizeof(s_nearby));
    xSemaphoreGive(s_lock);
    for (int i = 0; i < NEARBY_MAX; i++) {
        const nearby_t *e = &copy[i];
        if (!e->at || now_ms() - e->at > NEARBY_MS) continue;
        cJSON *o = cJSON_CreateObject();
        char mac[MAC_TEXT_SIZE];
        mac_format(e->mac, mac);
        cJSON_AddStringToObject(o, "mac", mac);
        cJSON_AddNumberToObject(o, "rssi", e->rssi);
        if (e->name[0]) cJSON_AddStringToObject(o, "name", e->name);
        if (e->has_ibeacon) {
            char ibeacon[IBEACON_TEXT_SIZE];
            ibeacon_format(e->ibeacon, ibeacon);
            cJSON_AddStringToObject(o, "ibeacon", ibeacon);
        }
        cJSON_AddItemToArray(array, o);
    }
    free(copy);
}
