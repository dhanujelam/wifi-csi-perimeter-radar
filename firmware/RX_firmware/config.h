#pragma once
#include <stdint.h>

#define WIFI_CHANNEL 1

constexpr int NODE_COUNT = 3;
constexpr int BEAM_COUNT = 2;

static const uint8_t TX_MACS[NODE_COUNT][6] = {
    {0x00, 0x70, 0x07, 0xE3, 0x1A, 0x30},
    {0x8C, 0x94, 0xDF, 0x45, 0x9C, 0xC0},
    {0x04, 0xB2, 0x47, 0x54, 0xBD, 0x18},
};

constexpr int CSI_BUF_LEN = 128;
constexpr int N_BINS = 52;
constexpr int RING_SIZE = 16;
constexpr int HISTORY_LEN = 80;

constexpr float DEFAULT_DISTORTION_FLOOR = 0.15f;
constexpr float DEFAULT_MOTION_FLOOR = 0.15f;
constexpr float DEFAULT_LEVEL_FLOOR_DB = 1.0f;
constexpr float DEFAULT_LARGE_SCORE = 3.0f;
constexpr float DEFAULT_LARGE_DROP_DB = 9.0f;
constexpr int SENSITIVITY_LEVELS = 3;
constexpr int DEFAULT_SENSITIVITY = 1;
static const float SENSITIVITY_SCALE[SENSITIVITY_LEVELS] = {6.5f, 4.5f, 3.0f};
static const char* const SENSITIVITY_NAME[SENSITIVITY_LEVELS] = {"LOW", "NORMAL", "HIGH"};

constexpr float FAST_ALPHA = 0.50f;
constexpr float SLOW_ALPHA = 0.05f;
constexpr float METRIC_ALPHA = 0.50f;
constexpr float RSSI_ALPHA = 0.25f;
constexpr float DRIFT_ALPHA = 0.004f;
constexpr float MIN_FRAME_ENERGY = 1.0f;
constexpr float GLITCH_DISTANCE = 3.5f;
constexpr int GLITCH_MAX_RUN = 2;

constexpr float NOISE_SIGMAS = 4.0f;
constexpr float NOISE_PEAK_MARGIN = 1.25f;
constexpr float MOTION_ASSIST_SCORE = 0.75f;
constexpr float RELEASE_SCORE = 0.70f;
constexpr float DRIFT_MAX_SCORE = 0.5f;
constexpr float STILL_MOTION_SCORE = 0.18f;
constexpr int WARMUP_FRAMES = 12;
constexpr int DEBOUNCE_ON_FRAMES = 2;
constexpr int DEBOUNCE_OFF_FRAMES = 8;

constexpr uint16_t NODE_READY_PPS = 10;
constexpr uint32_t NODE_DEAD_MS = 1000;
constexpr uint32_t NODES_STABLE_MS = 1000;
constexpr uint32_t COUNTDOWN_MS = 3000;
constexpr uint32_t BASELINE_MS = 3000;
constexpr uint32_t NOISE_LEARN_MS = 5000;
constexpr int MIN_BASELINE_FRAMES = 20;
constexpr int MAX_CALIBRATION_RETRIES = 10;
constexpr float CALIBRATION_MAX_SWING = 0.5f;
constexpr float CALIBRATION_MAX_LEVEL_SWING_DB = 2.0f;

constexpr uint32_t EVENT_MIN_MS = 1000;
constexpr uint32_t EVENT_CLEAR_MS = 700;
constexpr uint32_t LARGE_PERSIST_MS = 400;
constexpr uint32_t DRIFT_AFTER_CLEAR_MS = 5000;
constexpr uint32_t ADAPT_AFTER_STILL_MS = 30000;
constexpr uint32_t BUTTON_GRACE_MS = 1500;

constexpr uint32_t FUSION_PERIOD_MS = 50;
constexpr uint32_t DISPLAY_PERIOD_MS = 66;
constexpr uint32_t LED_PERIOD_MS = 20;
constexpr uint32_t TELEMETRY_PERIOD_MS = 100;
constexpr uint32_t HISTORY_PERIOD_MS = 100;
constexpr uint32_t SPLASH_MS = 1400;

constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;
constexpr uint32_t BUTTON_HOLD_MS = 1000;

#define TFT_USE_HARDWARE_SPI 1
constexpr uint32_t TFT_SPI_HZ = 16000000;

#define PIN_BTN_MODE 25
#define PIN_BTN_TARE 26
#define PIN_RGB_R 33
#define PIN_RGB_G 21
#define PIN_RGB_B 19
#define TFT_CS 5
#define TFT_DC 27
#define TFT_RST 4
#define TFT_SCK 18
#define TFT_MOSI 23
