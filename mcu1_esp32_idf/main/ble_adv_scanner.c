#include "ble_adv_scanner.h"

#include <string.h>
#include "esp_log.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"

static const char *TAG = "BLE_ADV_SCAN";

#define MAX_TRACKED_ADVERTISERS 8
#define BLE_AD_TYPE_MFG_DATA    0xFFU

static const char s_group_id[] = "Nhom5";
enum {
    MFG_GROUP_OFFSET = 4,
    MFG_GROUP_LEN = sizeof(s_group_id) - 1,
    MFG_SEQ = MFG_GROUP_OFFSET + MFG_GROUP_LEN,
    MFG_CMD,
    MFG_PARAM_LEN,
    MFG_PARAMS
};

typedef struct {
    bool valid;
    uint8_t addr[6];
    uint8_t last_seq;
} TrackedAdv_t;

static ble_adv_cmd_cb_t s_cmd_cb = NULL;
static void *s_cmd_ctx = NULL;
static TrackedAdv_t s_tracked[MAX_TRACKED_ADVERTISERS];
static uint8_t s_next_slot = 0U;

static void ble_adv_start_scan(void);

static bool is_duplicate_seq(const uint8_t addr[6], uint8_t seq)
{
    for (int i = 0; i < MAX_TRACKED_ADVERTISERS; i++) {
        if (s_tracked[i].valid && memcmp(s_tracked[i].addr, addr, 6) == 0) {
            if (s_tracked[i].last_seq == seq) {
                return true;
            }
            s_tracked[i].last_seq = seq;
            return false;
        }
    }

    s_tracked[s_next_slot].valid = true;
    memcpy(s_tracked[s_next_slot].addr, addr, 6);
    s_tracked[s_next_slot].last_seq = seq;
    s_next_slot = (uint8_t)((s_next_slot + 1U) % MAX_TRACKED_ADVERTISERS);
    return false;
}

static bool parse_smart_home_mfg_ad(const uint8_t *adv_data, uint8_t adv_len,
                                    const struct ble_gap_disc_desc *disc,
                                    BleAdvCommand_t *out_cmd)
{
    uint8_t offset = 0U;

    while (offset < adv_len) {
        uint8_t ad_len = adv_data[offset];
        if (ad_len == 0U || (uint16_t)offset + 1U + (uint16_t)ad_len > adv_len) {
            break;
        }

        uint8_t ad_type = adv_data[offset + 1U];
        const uint8_t *payload = &adv_data[offset + 2U];
        uint8_t payload_len = (uint8_t)(ad_len - 1U);

        if (ad_type == BLE_AD_TYPE_MFG_DATA && payload_len >= MFG_PARAMS) {
            if (payload[0] == BLE_ADV_COMPANY_ID_LO &&
                payload[1] == BLE_ADV_COMPANY_ID_HI &&
                payload[2] == BLE_ADV_MAGIC_0 &&
                payload[3] == BLE_ADV_MAGIC_1 &&
                memcmp(&payload[MFG_GROUP_OFFSET], s_group_id, MFG_GROUP_LEN) == 0) {

                uint8_t seq = payload[MFG_SEQ];
                uint8_t cmd = payload[MFG_CMD];
                uint8_t param_len = payload[MFG_PARAM_LEN];

                if (MFG_PARAMS + param_len == payload_len &&
                    param_len <= (FRAME_MAX_DATA_LEN - 1U)) {
                    memset(out_cmd, 0, sizeof(*out_cmd));
                    memcpy(out_cmd->addr, disc->addr.val, 6);
                    out_cmd->rssi = disc->rssi;
                    out_cmd->seq = seq;
                    out_cmd->cmd = cmd;
                    out_cmd->param_len = param_len;
                    if (param_len > 0U) {
                        memcpy(out_cmd->params, &payload[MFG_PARAMS], param_len);
                    }
                    return true;
                }
            }
        }

        offset = (uint8_t)(offset + 1U + ad_len);
    }

    return false;
}

static int ble_adv_gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_DISC: {
        BleAdvCommand_t adv_cmd;
        if (parse_smart_home_mfg_ad(event->disc.data, event->disc.length_data,
                                    &event->disc, &adv_cmd)) {
            if (!is_duplicate_seq(adv_cmd.addr, adv_cmd.seq)) {
                ESP_LOGI(TAG,
                         "BLE Adv from %02X:%02X:%02X:%02X:%02X:%02X (RSSI=%d) -> "
                         "SEQ=%u CMD=0x%02X (%s) PARAM_LEN=%u",
                         adv_cmd.addr[5], adv_cmd.addr[4], adv_cmd.addr[3],
                         adv_cmd.addr[2], adv_cmd.addr[1], adv_cmd.addr[0],
                         adv_cmd.rssi, adv_cmd.seq, adv_cmd.cmd,
                         frame_cmd_name(adv_cmd.cmd), adv_cmd.param_len);

                if (s_cmd_cb != NULL) {
                    s_cmd_cb(&adv_cmd, s_cmd_ctx);
                }
            }
        }
        return 0;
    }

    case BLE_GAP_EVENT_DISC_COMPLETE:
        ESP_LOGW(TAG, "Discovery ended (reason=%d), restarting scan...",
                 event->disc_complete.reason);
        ble_adv_start_scan();
        return 0;

    default:
        return 0;
    }
}

static void ble_adv_start_scan(void)
{
    uint8_t own_addr_type = BLE_OWN_ADDR_PUBLIC;
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: rc=%d", rc);
        return;
    }

    struct ble_gap_disc_params disc_params;
    memset(&disc_params, 0, sizeof(disc_params));

    /*
     * CRITICAL: Do NOT enable controller duplicate filtering so updated
     * Manufacturer Specific Data from the same smartphone MAC is delivered
     * immediately; we deduplicate by SEQ in software instead.
     */
    disc_params.filter_duplicates = 0;
    disc_params.passive = 0;
    disc_params.itvl = 0x0050;   /* 50 ms scan interval (units of 0.625 ms) */
    disc_params.window = 0x0030; /* 30 ms scan window   (units of 0.625 ms) */
    disc_params.filter_policy = 0;
    disc_params.limited = 0;

    rc = ble_gap_disc(own_addr_type, BLE_HS_FOREVER, &disc_params,
                      ble_adv_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc failed: rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "BLE advertising scanner started (Company=0xFFFF, Magic='SH', Group='%s')",
                 s_group_id);
    }
}

static void ble_adv_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE host reset: reason=%d", reason);
}

static void ble_adv_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_util_ensure_addr failed: rc=%d", rc);
        return;
    }
    ble_adv_start_scan();
}

static void ble_adv_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t ble_adv_scanner_init(ble_adv_cmd_cb_t cb, void *ctx)
{
    s_cmd_cb = cb;
    s_cmd_ctx = ctx;
    memset(s_tracked, 0, sizeof(s_tracked));
    s_next_slot = 0U;

    esp_err_t ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ble_hs_cfg.reset_cb = ble_adv_on_reset;
    ble_hs_cfg.sync_cb = ble_adv_on_sync;

#if CONFIG_BT_NIMBLE_GAP_SERVICE
    ble_svc_gap_device_name_set("ESP32-SH-Bridge");
#endif

    nimble_port_freertos_init(ble_adv_host_task);
    return ESP_OK;
}
