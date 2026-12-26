#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>
#include "config.h"
#include "detector.h"
#include "rgb.h"
#include "tft_ui.h"

enum ButtonEvent { BUTTON_NONE, BUTTON_TAP, BUTTON_HOLD };

struct Button {
    uint8_t pin;
    bool pressed;
    bool holdSent;
    uint32_t changedMs;
};

struct Timer {
    uint32_t periodMs;
    uint32_t lastMs;
};

static FrameRing rings[NODE_COUNT];
static Detector detector;
static SysView view;
static Preferences storage;

static Button modeButton = {PIN_BTN_MODE, false, false, 0};
static Button tareButton = {PIN_BTN_TARE, false, false, 0};

static Timer fusionTimer = {FUSION_PERIOD_MS, 0};
static Timer displayTimer = {DISPLAY_PERIOD_MS, 0};
static Timer ledTimer = {LED_PERIOD_MS, 0};
static Timer telemetryTimer = {TELEMETRY_PERIOD_MS, 0};

static char commandLine[48];
static uint8_t commandLength = 0;

static bool due(Timer& timer, uint32_t nowMs) {
    if (nowMs - timer.lastMs < timer.periodMs) return false;
    timer.lastMs = nowMs;
    return true;
}

static void onCsi(void*, wifi_csi_info_t* info) {
    if (!info || !info->buf || info->len != CSI_BUF_LEN) return;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (memcmp(info->mac, TX_MACS[i], 6) == 0) {
            ringPush(rings[i], info->buf, info->rx_ctrl.rssi, info->first_word_invalid);
            return;
        }
    }
}

static void loadTuning(Tuning& tuning) {
    tuning = defaultTuning();
    tuning.sensitivity = storage.getUChar("sens", tuning.sensitivity);
    tuning.distortionFloor = storage.getFloat("shape", tuning.distortionFloor);
    tuning.motionFloor = storage.getFloat("motion", tuning.motionFloor);
    tuning.levelFloorDb = storage.getFloat("level", tuning.levelFloorDb);
    tuning.largeScore = storage.getFloat("lscore", tuning.largeScore);
    tuning.largeDropDb = storage.getFloat("ldrop", tuning.largeDropDb);
    if (tuning.sensitivity >= SENSITIVITY_LEVELS) tuning.sensitivity = DEFAULT_SENSITIVITY;
}

static void printTuning() {
    const Tuning& t = detector.tuning;
    Serial.printf("T,SENS=%s,SHAPE=%.2f,MOTION=%.2f,LEVEL=%.2f,LSCORE=%.2f,LDROP=%.2f\n",
                  SENSITIVITY_NAME[t.sensitivity], t.distortionFloor, t.motionFloor,
                  t.levelFloorDb, t.largeScore, t.largeDropDb);
}

static void setSensitivity(int level) {
    detector.tuning.sensitivity = constrain(level, 0, SENSITIVITY_LEVELS - 1);
    storage.putUChar("sens", detector.tuning.sensitivity);
    printTuning();
}

static bool setThreshold(const char* name, float value) {
    struct Entry {
        const char* command;
        const char* key;
        float* target;
    };
    Tuning& t = detector.tuning;
    const Entry entries[] = {
        {"SHAPE", "shape", &t.distortionFloor},
        {"MOTION", "motion", &t.motionFloor},
        {"LEVEL", "level", &t.levelFloorDb},
        {"LSCORE", "lscore", &t.largeScore},
        {"LDROP", "ldrop", &t.largeDropDb},
    };
    for (const Entry& entry : entries) {
        if (strcmp(name, entry.command) == 0 && value > 0.0f) {
            *entry.target = value;
            storage.putFloat(entry.key, value);
            printTuning();
            return true;
        }
    }
    return false;
}

static void runCommand(char* line, uint32_t nowMs) {
    char* name = strtok(line, " ");
    char* argument = strtok(nullptr, " ");
    if (!name) return;
    if (strcmp(name, "CAL") == 0) {
        detectorCalibrate(detector, nowMs);
    } else if (strcmp(name, "ACK") == 0) {
        detectorAcknowledge(detector);
    } else if (strcmp(name, "PAGE") == 0) {
        tftNextPage();
    } else if (strcmp(name, "SHOW") == 0) {
        printTuning();
    } else if (strcmp(name, "DEFAULTS") == 0) {
        storage.clear();
        detector.tuning = defaultTuning();
        printTuning();
    } else if (strcmp(name, "SENS") == 0 && argument) {
        setSensitivity(atoi(argument));
    } else if (!argument || !setThreshold(name, atof(argument))) {
        Serial.println("T,UNKNOWN COMMAND");
    }
}

static void readCommands(uint32_t nowMs) {
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n' || c == '\r') {
            commandLine[commandLength] = 0;
            commandLength = 0;
            runCommand(commandLine, nowMs);
        } else if (commandLength < sizeof(commandLine) - 1) {
            commandLine[commandLength++] = toupper(c);
        }
    }
}

static ButtonEvent readButton(Button& button, uint32_t nowMs) {
    bool down = digitalRead(button.pin) == LOW;
    if (down != button.pressed && nowMs - button.changedMs >= BUTTON_DEBOUNCE_MS) {
        button.pressed = down;
        button.changedMs = nowMs;
        if (down) {
            button.holdSent = false;
        } else if (!button.holdSent) {
            return BUTTON_TAP;
        }
    }
    if (button.pressed && !button.holdSent && nowMs - button.changedMs >= BUTTON_HOLD_MS) {
        button.holdSent = true;
        return BUTTON_HOLD;
    }
    return BUTTON_NONE;
}

static void handleButtons(uint32_t nowMs) {
    ButtonEvent mode = readButton(modeButton, nowMs);
    ButtonEvent tare = readButton(tareButton, nowMs);
    if (modeButton.pressed || tareButton.pressed || mode || tare) detectorButtonGrace(detector, nowMs);
    if (mode == BUTTON_TAP) tftNextPage();
    if (mode == BUTTON_HOLD) setSensitivity((detector.tuning.sensitivity + 1) % SENSITIVITY_LEVELS);
    if (tare == BUTTON_TAP) detectorAcknowledge(detector);
    if (tare == BUTTON_HOLD) detectorCalibrate(detector, nowMs);
    if (mode || tare) rgbButtonBlink(nowMs);
}

static void processFrames(uint32_t nowMs) {
    CsiFrame frame;
    for (int i = 0; i < NODE_COUNT; i++) {
        while (ringPop(rings[i], frame)) detectorFrame(detector, i, frame, nowMs);
    }
}

static void sendTelemetry(uint32_t nowMs) {
    Serial.printf("S,%lu,%d,%d,%d", (unsigned long)nowMs, view.state, view.nDisturbed, view.acked);
    for (const BeamView& beam : view.beam) {
        const NodeView& node = view.node[beam.node];
        Serial.printf(",%d,%.2f,%.2f,%.1f,%d,%u", beam.node + 1, beam.presenceScore, beam.motionScore,
                      beam.dropDb, node.rssi, node.pps);
    }
    Serial.println();
}

static void haltWith(const char* message) {
    while (true) {
        Serial.println(message);
        delay(1000);
    }
}

static void startRadio() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
    Serial.printf("[RX] MAC %s, channel %d\n", WiFi.macAddress().c_str(), WIFI_CHANNEL);
    if (esp_now_init() != ESP_OK) haltWith("[RX] ESP-NOW failed to start");

    wifi_csi_config_t config = {};
    config.lltf_en = true;
    config.ltf_merge_en = true;
    bool started = esp_wifi_set_csi_config(&config) == ESP_OK &&
                   esp_wifi_set_csi_rx_cb(onCsi, nullptr) == ESP_OK &&
                   esp_wifi_set_csi(true) == ESP_OK;
    if (!started) haltWith("[RX] CSI failed to start");
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_BTN_MODE, INPUT_PULLUP);
    pinMode(PIN_BTN_TARE, INPUT_PULLUP);
    rgbBegin();
    tftBegin();

    storage.begin("csi-rx", false);
    Tuning tuning;
    loadTuning(tuning);
    detectorBegin(detector, tuning, millis());
    startRadio();
    printTuning();
}

void loop() {
    uint32_t nowMs = millis();
    readCommands(nowMs);
    handleButtons(nowMs);
    processFrames(nowMs);

    if (due(fusionTimer, nowMs)) {
        detectorTick(detector, nowMs);
        detectorView(detector, view, nowMs);
    }
    if (due(ledTimer, nowMs)) rgbTick(view, nowMs);
    if (due(displayTimer, nowMs)) tftTick(view, nowMs);
    if (due(telemetryTimer, nowMs)) sendTelemetry(nowMs);
}
