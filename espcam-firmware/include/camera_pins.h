// camera_pins.h — pinouts for head_counter Eyes.
// HIWONDER_S3 (ACTIVE): Hiwonder ESP32 S3-Cam DIP-16 + carrier v1.0, GC2145.
//   Provenance: Hiwonder FaceDetection.zip/camera_setting.h CAMERA_MODEL_ESP32S3_EYE
//   (docs.hiwonder.com/projects/ESP32-S3). XCLK 15MHz per their header.
// AI_THINKER (PARKED): classic ESP32-CAM DIP-16 for user's 2x non-S3 boards.
#pragma once

#if defined(CAMERA_MODEL_HIWONDER_S3)
#define PWDN_GPIO_NUM     -1
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM     15
#define SIOD_GPIO_NUM      4
#define SIOC_GPIO_NUM      5
#define Y2_GPIO_NUM       11
#define Y3_GPIO_NUM        9
#define Y4_GPIO_NUM        8
#define Y5_GPIO_NUM       10
#define Y6_GPIO_NUM       12
#define Y7_GPIO_NUM       18
#define Y8_GPIO_NUM       17
#define Y9_GPIO_NUM       16
#define VSYNC_GPIO_NUM     6
#define HREF_GPIO_NUM      7
#define PCLK_GPIO_NUM     13
#define LED_GPIO_NUM      -1   // carrier has no camera flash LED; user button only
#define XCLK_FREQ_HZ 15000000

#elif defined(CAMERA_MODEL_AI_THINKER)
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22
#define LED_GPIO_NUM       4
#define XCLK_FREQ_HZ 20000000

#else
#error "Camera model not selected. Define CAMERA_MODEL_HIWONDER_S3 in platformio.ini build_flags."
#endif
