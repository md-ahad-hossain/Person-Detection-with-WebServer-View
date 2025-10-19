// Copyright 2020-2021 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "sdkconfig.h"

// Enable this to do inference on embedded images
// #define CLI_ONLY_INFERENCE 1

// Enable this to get cpu stats
#define COLLECT_CPU_STATS 1

#if !defined(CLI_ONLY_INFERENCE)
// Enable display support if BSP is enabled in menuconfig
#if (CONFIG_TFLITE_USE_BSP)
#define DISPLAY_SUPPORT 1
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif
extern void run_inference(void *ptr);

// NEW: shared detection bbox structure for optional bounding-box overlay.
// If a future model provides bounding box coordinates, set this struct (from
// inference code) and web_stream.c will draw the box on the streamed frames.
typedef struct {
  volatile bool has_bbox;   // true when bbox fields are valid
  volatile int x_min;       // left (pixel)
  volatile int y_min;       // top (pixel)
  volatile int x_max;       // right (pixel)
  volatile int y_max;       // bottom (pixel)
  volatile float score;     // optional confidence score
} detection_bbox_t;

// Declare the global shared bbox (define it in web_stream.c)
extern volatile detection_bbox_t g_detection_bbox;

#ifdef __cplusplus
}
#endif
