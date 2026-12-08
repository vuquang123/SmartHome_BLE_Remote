#ifndef BLE_ADV_SCANNER_H
#define BLE_ADV_SCANNER_H

#include <stdint.h>
#include "esp_err.h"
#include "uart_frame_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Command extracted from a valid BLE Manufacturer Specific Data advertisement.
 */
typedef struct {
    uint8_t addr[6];
    int8_t  rssi;
    uint8_t seq;
    uint8_t cmd;
    uint8_t param_len;
    uint8_t params[FRAME_MAX_DATA_LEN - 1U];
} BleAdvCommand_t;

typedef void (*ble_adv_cmd_cb_t)(const BleAdvCommand_t *cmd, void *ctx);

/**
 * @brief Initialize NimBLE stack in BLE Observer/Scanner mode (connectionless).
 *
 * Parses AD Type 0xFF (Manufacturer Specific Data) formatted as:
 *   [0xFF, 0xFF, 'S', 'H', 'N', 'h', 'o', 'm', '5', SEQ, CMD, PARAM_LEN, PARAMS...]
 */
esp_err_t ble_adv_scanner_init(ble_adv_cmd_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* BLE_ADV_SCANNER_H */
