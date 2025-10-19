#ifndef WIFI_H_
#define WIFI_H_

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Initialize Wi‑Fi in station mode and connect to given SSID/password.
// Returns ESP_OK on success, ESP_FAIL on failure.
esp_err_t wifi_init_sta(const char* ssid, const char* pass);

#ifdef __cplusplus
}
#endif

#endif // WIFI_H_