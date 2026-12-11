#include "devices.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "devices";

#define NVS_NS   "kmbt"
#define NVS_KEY  "devs"
#define LIST_VER 1

typedef struct {
    uint8_t ver;
    dev_rec_t rec[DEV_MAX];
} dev_list_t;

static dev_list_t s_list;
static SemaphoreHandle_t s_mtx;

static void save_locked(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed");
        return;
    }
    s_list.ver = LIST_VER;
    if (nvs_set_blob(h, NVS_KEY, &s_list, sizeof(s_list)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

void devices_init(void) {
    s_mtx = xSemaphoreCreateMutex();
    memset(&s_list, 0, sizeof(s_list));
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return; // first boot: namespace missing
    size_t len = sizeof(s_list);
    if (nvs_get_blob(h, NVS_KEY, &s_list, &len) != ESP_OK || len != sizeof(s_list) || s_list.ver != LIST_VER) {
        memset(&s_list, 0, sizeof(s_list));
    }
    nvs_close(h);
    for (int i = 0; i < DEV_MAX; i++) {
        s_list.rec[i].name[DEV_NAME_LEN - 1] = 0;
        if (s_list.rec[i].used)
            ESP_LOGI(TAG, "slot %d: %02x:%02x:%02x:%02x:%02x:%02x transport %u '%s'", i, s_list.rec[i].bda[0],
                     s_list.rec[i].bda[1], s_list.rec[i].bda[2], s_list.rec[i].bda[3], s_list.rec[i].bda[4],
                     s_list.rec[i].bda[5], s_list.rec[i].transport, s_list.rec[i].name);
    }
}

static int find_locked(const uint8_t bda[6]) {
    for (int i = 0; i < DEV_MAX; i++)
        if (s_list.rec[i].used && memcmp(s_list.rec[i].bda, bda, 6) == 0) return i;
    return -1;
}

bool devices_get(int slot, dev_rec_t *out) {
    if (slot < 0 || slot >= DEV_MAX) return false;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    bool ok = s_list.rec[slot].used;
    if (ok) *out = s_list.rec[slot];
    xSemaphoreGive(s_mtx);
    return ok;
}

int devices_find(const uint8_t bda[6]) {
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    int s = find_locked(bda);
    xSemaphoreGive(s_mtx);
    return s;
}

int devices_add(const uint8_t bda[6], uint8_t transport, int addr_type, const char *name) {
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    int s = find_locked(bda);
    if (s < 0) {
        for (int i = 0; i < DEV_MAX; i++)
            if (!s_list.rec[i].used) { s = i; break; }
        if (s < 0) {
            xSemaphoreGive(s_mtx);
            return -1;
        }
        memset(&s_list.rec[s], 0, sizeof(dev_rec_t));
    }
    dev_rec_t n = s_list.rec[s];
    n.used = 1;
    memcpy(n.bda, bda, 6);
    n.transport = transport;
    if (addr_type >= 0) n.addr_type = (uint8_t)addr_type;
    if (name && name[0]) {
        memset(n.name, 0, sizeof(n.name));
        strncpy(n.name, name, DEV_NAME_LEN - 1);
    }
    if (memcmp(&n, &s_list.rec[s], sizeof(n)) != 0) { // only write flash on a real change
        s_list.rec[s] = n;
        save_locked();
    }
    xSemaphoreGive(s_mtx);
    return s;
}

void devices_clear(void) {
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    memset(&s_list, 0, sizeof(s_list));
    save_locked();
    xSemaphoreGive(s_mtx);
}

void devices_remove(int slot) {
    if (slot < 0 || slot >= DEV_MAX) return;
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    memset(&s_list.rec[slot], 0, sizeof(s_list.rec[slot]));
    save_locked();
    xSemaphoreGive(s_mtx);
}

int devices_count(void) {
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    int n = 0;
    for (int i = 0; i < DEV_MAX; i++) n += s_list.rec[i].used ? 1 : 0;
    xSemaphoreGive(s_mtx);
    return n;
}
