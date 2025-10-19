#ifndef WEB_STREAM_H_
#define WEB_STREAM_H_

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t start_webserver(void);
esp_err_t stop_webserver(void);

#ifdef __cplusplus
}
#endif

#endif // WEB_STREAM_H_