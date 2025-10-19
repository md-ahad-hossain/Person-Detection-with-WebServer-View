/* Copyright 2019 The TensorFlow Authors. All Rights Reserved.

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
==============================================================================*/

#include "main_functions.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_main.h"

#if CLI_ONLY_INFERENCE
#include "esp_cli.h"
#endif

// Add wifi header
#include "wifi.h"

void tf_main(void) {
  setup();
#if CLI_ONLY_INFERENCE
  esp_cli_start();
  vTaskDelay(portMAX_DELAY);
#else
  while (true) {
    loop();
  }
#endif
}

extern "C" void app_main() {
  // Option A: use SDKCONFIG (menuconfig) defines (if you've added them)
  // wifi_init_sta(CONFIG_WIFI_SSID, CONFIG_WIFI_PASSWORD);

  // Option B: hardcode (only for testing — do NOT commit creds)
  const char* ssid = "your_ssid";
  const char* pass = "your_password";

  // Initialize Wi‑Fi and connect BEFORE starting tf_main (because setup() may start webserver)
  if (wifi_init_sta(ssid, pass) != ESP_OK) {
      ESP_LOGE("app_main", "WiFi init failed, continuing without network (webserver will not work).");
      // You can choose to fallback to AP mode or still continue without webserver.
  } else {
      ESP_LOGI("app_main", "WiFi connected.");
  }

  // Now create TensorFlow task (setup() will run and may call start_webserver())
  xTaskCreate((TaskFunction_t)&tf_main, "tf_main", 4 * 1024, NULL, 8, NULL);
  vTaskDelete(NULL);
}
