#include "rgb.h"
#include <Arduino.h>
#include <math.h>

static constexpr uint32_t PWM_HZ = 5000;
static constexpr uint8_t PWM_BITS = 10;
static constexpr uint32_t BLINK_MS = 80;
static constexpr uint32_t ALTERNATE_MS = 400;
static constexpr uint32_t LINKLOST_PERIOD_MS = 2000;
static constexpr uint32_t LINKLOST_ON_MS = 200;

struct Color {
    float g, b;
};

static const Color GREEN = {1.0f, 0.0f};
static const Color BLUE = {0.0f, 1.0f};
static const Color CYAN = {0.7f, 0.8f};

static uint32_t blinkUntilMs = 0;

static uint32_t dutyFor(float level) {
    level = fminf(1.0f, fmaxf(0.0f, level));
    return (uint32_t)(powf(level, 2.2f) * 1023.0f + 0.5f);
}

static void show(const Color& color, float brightness) {
    ledcWrite(PIN_RGB_G, dutyFor(color.g * brightness));
    ledcWrite(PIN_RGB_B, dutyFor(color.b * brightness));
}

static float pulse(uint32_t nowMs, uint32_t periodMs, float low, float high) {
    float wave = 0.5f - 0.5f * cosf(6.2831853f * (nowMs % periodMs) / periodMs);
    return low + (high - low) * wave;
}

static void showLargeAlert(uint32_t nowMs) {
    bool first = (nowMs / ALTERNATE_MS) % 2 == 0;
    show(first ? BLUE : GREEN, 1.0f);
}

void rgbBegin() {
    pinMode(PIN_RGB_R, INPUT);
    ledcAttach(PIN_RGB_G, PWM_HZ, PWM_BITS);
    ledcAttach(PIN_RGB_B, PWM_HZ, PWM_BITS);
}

void rgbButtonBlink(uint32_t nowMs) {
    blinkUntilMs = nowMs + BLINK_MS;
}

void rgbTick(const SysView& view, uint32_t nowMs) {
    if ((int32_t)(blinkUntilMs - nowMs) > 0) {
        show(CYAN, 0.6f);
        return;
    }
    switch (view.state) {
        case ST_WAIT:
        case ST_LEARN:
            show(CYAN, pulse(nowMs, 1600, 0.15f, 0.6f));
            break;
        case ST_COUNTDOWN:
            show(CYAN, 0.6f);
            break;
        case ST_DETECTED:
            show(BLUE, view.acked ? 0.4f : pulse(nowMs, 1000, 0.5f, 1.0f));
            break;
        case ST_LARGE:
            if (view.acked) show(BLUE, 0.4f);
            else showLargeAlert(nowMs);
            break;
        case ST_LINKLOST:
            show(BLUE, nowMs % LINKLOST_PERIOD_MS < LINKLOST_ON_MS ? 0.5f : 0.0f);
            break;
        default:
            show(GREEN, pulse(nowMs, 4000, 0.25f, 0.5f));
            break;
    }
}
