// New: web_stream.c
// Streams MJPEG at /stream. It WILL ONLY DRAW bbox if g_detection_bbox.has_bbox == true.
// Otherwise it streams camera frames unchanged (except JPEG encoding when needed).

#include "web_stream.h"
#include "esp_http_server.h"
#include "esp_camera.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char* TAG = "web_stream";
static httpd_handle_t s_stream_httpd = NULL;

#include "esp_main.h"

// Define the global bbox declared in esp_main.h
volatile detection_bbox_t g_detection_bbox = { .has_bbox = false, .x_min = 0, .y_min = 0, .x_max = 0, .y_max = 0, .score = 0.0f };

#define RGB565_GREEN (0x07E0) // 16-bit green for RGB565

// Draw a rectangle border on RGB565 buffer in-place (2 bytes per pixel, little-endian)
static void draw_rect_rgb565(uint8_t *fbbuf, int fb_w, int fb_h,
                             int x_min, int y_min, int x_max, int y_max, int thickness)
{
    if (!fbbuf) return;
    if (x_min < 0) x_min = 0;
    if (y_min < 0) y_min = 0;
    if (x_max >= fb_w) x_max = fb_w - 1;
    if (y_max >= fb_h) y_max = fb_h - 1;

    for (int t = 0; t < thickness; ++t) {
        int ymin = y_min + t;
        int ymax = y_max - t;
        int xmin = x_min + t;
        int xmax = x_max - t;
        // top and bottom lines
        for (int x = xmin; x <= xmax; ++x) {
            int idx_top = (ymin * fb_w + x) * 2;
            int idx_bot = (ymax * fb_w + x) * 2;
            fbbuf[idx_top] = (uint8_t)(RGB565_GREEN & 0xFF);
            fbbuf[idx_top + 1] = (uint8_t)((RGB565_GREEN >> 8) & 0xFF);
            fbbuf[idx_bot] = (uint8_t)(RGB565_GREEN & 0xFF);
            fbbuf[idx_bot + 1] = (uint8_t)((RGB565_GREEN >> 8) & 0xFF);
        }
        // left and right lines
        for (int y = ymin; y <= ymax; ++y) {
            int idx_left = (y * fb_w + xmin) * 2;
            int idx_right = (y * fb_w + xmax) * 2;
            fbbuf[idx_left] = (uint8_t)(RGB565_GREEN & 0xFF);
            fbbuf[idx_left + 1] = (uint8_t)((RGB565_GREEN >> 8) & 0xFF);
            fbbuf[idx_right] = (uint8_t)(RGB565_GREEN & 0xFF);
            fbbuf[idx_right + 1] = (uint8_t)((RGB565_GREEN >> 8) & 0xFF);
        }
    }
}

static esp_err_t stream_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "multipart/x-mixed-replace; boundary=frame");
    while (true) {
        camera_fb_t * fb = esp_camera_fb_get();
        if (!fb) {
            ESP_LOGE(TAG, "Camera capture failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        // If camera already returns JPEG, stream it directly (cannot overlay without decoding)
        if (fb->format == PIXFORMAT_JPEG) {
            httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
            httpd_resp_send_chunk(req, "Content-Type: image/jpeg\r\n\r\n", strlen("Content-Type: image/jpeg\r\n\r\n"));
            httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
            httpd_resp_send_chunk(req, "\r\n", 2);
            esp_camera_fb_return(fb);
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // If the camera returns RGB565 we can draw colored bbox if available
        if (fb->format == PIXFORMAT_RGB565) {
            if (g_detection_bbox.has_bbox) {
                // use bbox coordinates provided by inference
                draw_rect_rgb565(fb->buf, fb->width, fb->height,
                                 g_detection_bbox.x_min,
                                 g_detection_bbox.y_min,
                                 g_detection_bbox.x_max,
                                 g_detection_bbox.y_max,
                                 2 /* thickness */);
            }
            // encode to jpeg for streaming
            size_t jpg_buf_len = 0;
            uint8_t * jpg_buf = NULL;
            if (!frame2jpg(fb->buf, fb->len, fb->width, fb->height, fb->format, 80, &jpg_buf, &jpg_buf_len)) {
                // encoding failed -> send raw (may not render in browser)
                httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
                httpd_resp_send_chunk(req, "Content-Type: image/x-raw\r\n\r\n", strlen("Content-Type: image/x-raw\r\n\r\n"));
                httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
                httpd_resp_send_chunk(req, "\r\n", 2);
            } else {
                httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
                httpd_resp_send_chunk(req, "Content-Type: image/jpeg\r\n\r\n", strlen("Content-Type: image/jpeg\r\n\r\n"));
                httpd_resp_send_chunk(req, (const char *)jpg_buf, jpg_buf_len);
                httpd_resp_send_chunk(req, "\r\n", 2);
                free(jpg_buf);
            }
            esp_camera_fb_return(fb);
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // If grayscale: we do NOT draw a colored box; optionally draw a bright grayscale border if has_bbox
        if (fb->format == PIXFORMAT_GRAYSCALE) {
            if (g_detection_bbox.has_bbox) {
                int w = fb->width;
                int h = fb->height;
                int x_min = g_detection_bbox.x_min;
                int y_min = g_detection_bbox.y_min;
                int x_max = g_detection_bbox.x_max;
                int y_max = g_detection_bbox.y_max;
                // clamp
                if (x_min < 0) x_min = 0;
                if (y_min < 0) y_min = 0;
                if (x_max >= w) x_max = w-1;
                if (y_max >= h) y_max = h-1;
                for (int x = x_min; x <= x_max; ++x) {
                    if (y_min >= 0 && y_min < h) fb->buf[y_min * w + x] = 255;
                    if (y_max >= 0 && y_max < h) fb->buf[y_max * w + x] = 255;
                }
                for (int y = y_min; y <= y_max; ++y) {
                    if (x_min >= 0 && x_min < w) fb->buf[y * w + x_min] = 255;
                    if (x_max >= 0 && x_max < w) fb->buf[y * w + x_max] = 255;
                }
            }
            // encode to jpeg
            size_t jpg_buf_len = 0;
            uint8_t * jpg_buf = NULL;
            if (!frame2jpg(fb->buf, fb->len, fb->width, fb->height, fb->format, 80, &jpg_buf, &jpg_buf_len)) {
                httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
                httpd_resp_send_chunk(req, "Content-Type: image/x-raw\r\n\r\n", strlen("Content-Type: image/x-raw\r\n\r\n"));
                httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
                httpd_resp_send_chunk(req, "\r\n", 2);
            } else {
                httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
                httpd_resp_send_chunk(req, "Content-Type: image/jpeg\r\n\r\n", strlen("Content-Type: image/jpeg\r\n\r\n"));
                httpd_resp_send_chunk(req, (const char *)jpg_buf, jpg_buf_len);
                httpd_resp_send_chunk(req, "\r\n", 2);
                free(jpg_buf);
            }
            esp_camera_fb_return(fb);
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // fallback: stream raw buffer
        httpd_resp_send_chunk(req, "--frame\r\n", strlen("--frame\r\n"));
        httpd_resp_send_chunk(req, "Content-Type: image/x-raw\r\n\r\n", strlen("Content-Type: image/x-raw\r\n\r\n"));
        httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
        httpd_resp_send_chunk(req, "\r\n", 2);
        esp_camera_fb_return(fb);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return ESP_OK;
}

esp_err_t start_webserver(void)
{
    if (s_stream_httpd) return ESP_ERR_INVALID_STATE;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    if (httpd_start(&s_stream_httpd, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start httpd");
        return ESP_FAIL;
    }
    httpd_uri_t stream_uri = {
        .uri = "/stream",
        .method = HTTP_GET,
        .handler = stream_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(s_stream_httpd, &stream_uri);
    ESP_LOGI(TAG, "Webserver started. Open http://<ESP_IP>/stream");
    return ESP_OK;
}

esp_err_t stop_webserver(void)
{
    if (!s_stream_httpd) return ESP_ERR_INVALID_STATE;
    httpd_stop(s_stream_httpd);
    s_stream_httpd = NULL;
    return ESP_OK;
}