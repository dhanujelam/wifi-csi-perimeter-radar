#include "tft_ui.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <SPI.h>
#include <math.h>

static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static constexpr uint16_t INK = rgb(8, 14, 18);
static constexpr uint16_t PANEL = rgb(24, 36, 44);
static constexpr uint16_t RULE = rgb(52, 70, 80);
static constexpr uint16_t MUTED = rgb(140, 160, 170);
static constexpr uint16_t PAPER = rgb(240, 246, 244);
static constexpr uint16_t SAFE = rgb(56, 224, 140);
static constexpr uint16_t WARN = rgb(255, 180, 24);
static constexpr uint16_t DANGER = rgb(224, 32, 32);

static constexpr int SCREEN_W = 160;
static constexpr int SCREEN_H = 128;
static constexpr int PAGE_COUNT = 2;
static constexpr float SPECTRUM_FULL_SCALE = 30.0f;

#if TFT_USE_HARDWARE_SPI
static Adafruit_ST7735 panel(&SPI, TFT_CS, TFT_DC, TFT_RST);
#else
static Adafruit_ST7735 panel(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCK, TFT_RST);
#endif
static GFXcanvas16 canvas(SCREEN_W, SCREEN_H);
static uint8_t page = 0;

enum Align { LEFT, CENTER, RIGHT };

static void text(const char* value, int x, int baseline, uint16_t color, const GFXfont* font = nullptr, Align align = LEFT, uint8_t size = 1) {
    int16_t bx, by;
    uint16_t w, h;
    canvas.setFont(font);
    canvas.setTextSize(size);
    canvas.getTextBounds(value, 0, 0, &bx, &by, &w, &h);
    int left = align == LEFT ? x : align == CENTER ? x - bx - w / 2 : x - bx - w;
    canvas.setCursor(left, font ? baseline : baseline - 7 * size);
    canvas.setTextColor(color);
    canvas.print(value);
}

static uint16_t beamColor(const BeamView& beam) {
    if (!beam.alive) return RULE;
    return beam.disturbed ? WARN : SAFE;
}

static void drawBeam(int x0, int y0, int x1, int y1, float score, uint16_t color, uint32_t nowMs, bool alive) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    float amplitude = alive ? fminf(score, 4.0f) * 1.8f : 0.0f;
    int previousX = x0;
    int previousY = y0;
    for (int step = 2; step <= length; step += 2) {
        float u = step / length;
        float wave = amplitude * sinf(u * 3.14159f) * sinf(step * 0.42f - nowMs * 0.012f);
        int x = x0 + (int)lroundf(u * dx - wave * dy / length);
        int y = y0 + (int)lroundf(u * dy + wave * dx / length);
        bool gap = !alive && (step / 4) % 2;
        if (!gap) {
            canvas.drawLine(previousX, previousY, x, y, color);
            canvas.drawLine(previousX, previousY + 1, x, y + 1, color);
        }
        previousX = x;
        previousY = y;
    }
}

static void drawNode(int x, int y, int number, uint16_t color) {
    char label[4];
    snprintf(label, sizeof(label), "%d", number);
    canvas.fillCircle(x, y, 9, color);
    text(label, x + 1, y + 4, INK, nullptr, CENTER);
}

static void drawRemote(int x, int y, uint16_t color) {
    canvas.fillRoundRect(x - 9, y - 12, 18, 24, 3, color);
    canvas.fillRect(x - 6, y - 9, 12, 10, INK);
    canvas.fillCircle(x, y + 6, 2, INK);
}

static void drawHeader(const char* title, const SysView& view) {
    char right[20];
    if (view.noisyCalibration) snprintf(right, sizeof(right), "Noisy room");
    else snprintf(right, sizeof(right), "Events %u", view.events);
    text(title, 5, 11, MUTED);
    text(right, 155, 11, view.noisyCalibration ? WARN : MUTED, nullptr, RIGHT);
}

static const char* stateWord(const SysView& view) {
    switch (view.state) {
        case ST_DETECTED: return "Human";
        case ST_LARGE: return "Elephant";
        case ST_LINKLOST: return "No signal";
        default: return "Clear";
    }
}

static uint16_t stateColor(const SysView& view) {
    switch (view.state) {
        case ST_DETECTED: return WARN;
        case ST_LARGE: return DANGER;
        case ST_LINKLOST: return RULE;
        default: return SAFE;
    }
}

static void drawStateBar(const SysView& view) {
    uint16_t color = stateColor(view);
    bool light = view.state == ST_LARGE || view.state == ST_LINKLOST;
    canvas.fillRect(0, 100, SCREEN_W, 28, color);
    text(stateWord(view), 80, 120, light ? PAPER : INK, &FreeSansBold9pt7b, CENTER);
}

static void drawBeamMap(const SysView& view, uint32_t nowMs) {
    static const int NODE_Y[BEAM_COUNT] = {32, 80};
    static const int REMOTE_X = 142;
    static const int REMOTE_Y = 56;
    for (int i = 0; i < BEAM_COUNT; i++) {
        const BeamView& beam = view.beam[i];
        uint16_t color = beamColor(beam);
        drawBeam(26, NODE_Y[i], REMOTE_X - 11, REMOTE_Y + (i ? 5 : -5), beam.presenceScore, color, nowMs, beam.alive);
        drawNode(15, NODE_Y[i], beam.node + 1, color);
        char note[16];
        if (beam.alive) snprintf(note, sizeof(note), "%d dBm", view.node[beam.node].rssi);
        else snprintf(note, sizeof(note), "Offline");
        text(note, 32, i ? NODE_Y[i] + 13 : NODE_Y[i] - 6, beam.alive ? MUTED : WARN);
    }
    drawRemote(REMOTE_X, REMOTE_Y, PAPER);
}

static void drawLivePage(const SysView& view, uint32_t nowMs) {
    canvas.fillScreen(INK);
    char title[16] = "Live beams";
    if (view.sensitivity != DEFAULT_SENSITIVITY) snprintf(title, sizeof(title), "Sens %s", SENSITIVITY_NAME[view.sensitivity]);
    drawHeader(title, view);
    drawBeamMap(view, nowMs);
    drawStateBar(view);
}

static void drawAlert(const SysView& view, uint32_t nowMs) {
    bool large = view.state == ST_LARGE;
    uint16_t background = large ? DANGER : WARN;
    uint16_t foreground = large ? PAPER : INK;
    canvas.fillScreen(background);
    text(large ? "ELEPHANT" : "HUMAN", 80, 32, foreground, &FreeSansBold12pt7b, CENTER);
    text("DETECTED", 80, 56, foreground, &FreeSansBold12pt7b, CENTER);
    for (int i = 0; i < BEAM_COUNT; i++) {
        const BeamView& beam = view.beam[i];
        int y = 74 + i * 18;
        char label[4];
        snprintf(label, sizeof(label), "%d", beam.node + 1);
        text(label, 16, y + 4, foreground);
        drawBeam(28, y, 146, y, beam.disturbed ? fmaxf(beam.presenceScore, 1.5f) : 0.0f, foreground, nowMs, beam.alive);
    }
    text("Red button: silence", 80, 121, foreground, nullptr, CENTER);
}

static int strongestBeam(const SysView& view) {
    return view.beam[1].presenceScore > view.beam[0].presenceScore ? 1 : 0;
}

static void drawSpectrum(const BeamView& beam) {
    static const int BOTTOM = 72;
    static const int HEIGHT = 54;
    for (int b = 0; b < N_BINS; b++) {
        int x = 2 + b * 3;
        int live = (int)(fminf(beam.live[b], SPECTRUM_FULL_SCALE) * HEIGHT / SPECTRUM_FULL_SCALE);
        int base = (int)(fminf(beam.base[b], SPECTRUM_FULL_SCALE) * HEIGHT / SPECTRUM_FULL_SCALE);
        canvas.fillRect(x, BOTTOM - live, 2, live, beamColor(beam));
        canvas.drawFastHLine(x, BOTTOM - base, 2, PAPER);
    }
    canvas.drawFastHLine(0, BOTTOM + 1, SCREEN_W, RULE);
}

static void drawHistory(const SysView& view) {
    static const int BOTTOM = 97;
    static const int HEIGHT = 20;
    canvas.drawFastHLine(0, BOTTOM - HEIGHT / 4, SCREEN_W, RULE);
    for (int i = 0; i < BEAM_COUNT; i++) {
        uint16_t color = i ? MUTED : PAPER;
        for (int s = 1; s < HISTORY_LEN; s++) {
            int y0 = BOTTOM - view.beam[i].history[s - 1] * HEIGHT / 100;
            int y1 = BOTTOM - view.beam[i].history[s] * HEIGHT / 100;
            canvas.drawLine((s - 1) * 2, y0, s * 2, y1, color);
        }
    }
}

static void drawSignalPage(const SysView& view) {
    const BeamView& beam = view.beam[strongestBeam(view)];
    char title[20];
    snprintf(title, sizeof(title), "Signal, node %d", beam.node + 1);
    canvas.fillScreen(INK);
    drawHeader(title, view);
    drawSpectrum(beam);
    drawHistory(view);
    drawStateBar(view);
}

static void drawSplash(uint32_t nowMs) {
    canvas.fillScreen(INK);
    for (int ring = 0; ring < 3; ring++) {
        if (nowMs > (uint32_t)(ring + 1) * 250) canvas.drawCircle(80, 46, 10 + ring * 10, ring == 0 ? SAFE : RULE);
    }
    canvas.fillCircle(80, 46, 4, SAFE);
    text("Wi-Fi CSI Radar", 80, 102, PAPER, &FreeSansBold9pt7b, CENTER);
    text("Senses without a camera", 80, 119, MUTED, nullptr, CENTER);
}

static void drawWaiting(const SysView& view) {
    canvas.fillScreen(INK);
    text("Finding nodes", 8, 23, PAPER, &FreeSansBold9pt7b);
    int ready = 0;
    for (int i = 0; i < NODE_COUNT; i++) {
        const NodeView& node = view.node[i];
        int y = 47 + i * 22;
        ready += node.ready;
        drawNode(17, y, i + 1, node.ready ? SAFE : RULE);
        char detail[24];
        if (node.alive) snprintf(detail, sizeof(detail), "%d dBm  %u/s", node.rssi, node.pps);
        else snprintf(detail, sizeof(detail), "Not found");
        text(detail, 34, y + 4, node.alive ? PAPER : MUTED);
    }
    char footer[40];
    snprintf(footer, sizeof(footer), "%d of %d needed ready", ready < BEAM_COUNT ? ready : BEAM_COUNT, BEAM_COUNT);
    text(footer, 8, 119, MUTED);
}

static void drawCountdown(const SysView& view) {
    char number[4];
    snprintf(number, sizeof(number), "%u", view.countdown);
    canvas.fillScreen(INK);
    text("Step back", 80, 26, PAPER, &FreeSansBold9pt7b, CENTER);
    text(number, 80, 88, WARN, &FreeSansBold12pt7b, CENTER, 2);
    text(view.calibrationRetries ? "Movement seen, retrying" : "Keep the table clear", 80, 117, MUTED, nullptr, CENTER);
}

static void drawLearning(const SysView& view) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%u%%", view.progressPct);
    canvas.fillScreen(INK);
    text("Learning", 80, 26, PAPER, &FreeSansBold9pt7b, CENTER);
    text(percent, 80, 68, SAFE, &FreeSansBold12pt7b, CENTER);
    canvas.fillRect(16, 82, 128, 6, PANEL);
    canvas.fillRect(16, 82, view.progressPct * 128 / 100, 6, SAFE);
    text("Keep the table clear", 80, 117, MUTED, nullptr, CENTER);
}

static void drawFrame(const SysView& view, uint32_t nowMs) {
    if (nowMs < SPLASH_MS) {
        drawSplash(nowMs);
        return;
    }
    switch (view.state) {
        case ST_WAIT:
            drawWaiting(view);
            return;
        case ST_COUNTDOWN:
            drawCountdown(view);
            return;
        case ST_LEARN:
            drawLearning(view);
            return;
        default:
            break;
    }
    bool event = view.state == ST_DETECTED || view.state == ST_LARGE;
    if (page == 1) drawSignalPage(view);
    else if (event && !view.acked) drawAlert(view, nowMs);
    else drawLivePage(view, nowMs);
}

void tftBegin() {
#if TFT_USE_HARDWARE_SPI
    SPI.begin(TFT_SCK, -1, TFT_MOSI, -1);
#endif
    panel.initR(INITR_BLACKTAB);
#if TFT_USE_HARDWARE_SPI
    panel.setSPISpeed(TFT_SPI_HZ);
#endif
    panel.setRotation(1);
    panel.fillScreen(INK);
    canvas.setTextWrap(false);
}

void tftNextPage() {
    page = (page + 1) % PAGE_COUNT;
}

void tftTick(const SysView& view, uint32_t nowMs) {
    drawFrame(view, nowMs);
    panel.drawRGBBitmap(0, 0, canvas.getBuffer(), SCREEN_W, SCREEN_H);
}
