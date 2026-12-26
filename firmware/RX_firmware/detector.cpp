#include "detector.h"
#include <math.h>
#include <string.h>

Tuning defaultTuning() {
    return {DEFAULT_SENSITIVITY, DEFAULT_DISTORTION_FLOOR, DEFAULT_MOTION_FLOOR, DEFAULT_LEVEL_FLOOR_DB,
            DEFAULT_LARGE_SCORE, DEFAULT_LARGE_DROP_DB};
}

static void enter(Detector& d, SysState state, uint32_t nowMs) {
    d.state = state;
    d.stateSinceMs = nowMs;
}

static BeamDsp& beamAt(Detector& d, int beam) {
    return d.node[d.beamNode[beam]];
}

static bool isLive(SysState state) {
    return state == ST_CLEAR || state == ST_DETECTED || state == ST_LARGE || state == ST_LINKLOST;
}

static bool isEvent(SysState state) {
    return state == ST_DETECTED || state == ST_LARGE;
}

static bool nodeReady(const BeamDsp& node, uint32_t nowMs) {
    return beamAlive(node, nowMs) && node.pps >= NODE_READY_PPS;
}

void detectorBegin(Detector& d, const Tuning& tuning, uint32_t nowMs) {
    memset(&d, 0, sizeof(d));
    for (int i = 0; i < NODE_COUNT; i++) beamReset(d.node[i]);
    for (int i = 0; i < BEAM_COUNT; i++) d.beamNode[i] = i;
    d.tuning = tuning;
    detectorCalibrate(d, nowMs);
}

void detectorCalibrate(Detector& d, uint32_t nowMs) {
    d.phase = LEARN_NONE;
    d.nodesReady = false;
    d.retries = 0;
    d.noisyCalibration = false;
    d.acked = false;
    d.largeCandidate = false;
    memset(d.history, 0, sizeof(d.history));
    enter(d, ST_WAIT, nowMs);
}

void detectorAcknowledge(Detector& d) {
    if (isEvent(d.state)) d.acked = true;
}

void detectorButtonGrace(Detector& d, uint32_t nowMs) {
    d.graceUntilMs = nowMs + BUTTON_GRACE_MS;
}

void detectorFrame(Detector& d, int node, const CsiFrame& frame, uint32_t nowMs) {
    bool allowDrift = d.state == ST_CLEAR && nowMs - d.stateSinceMs > DRIFT_AFTER_CLEAR_MS;
    beamProcess(d.node[node], frame, nowMs, d.phase, d.tuning, allowDrift);
}

static bool chooseBeams(Detector& d, uint32_t nowMs) {
    int found = 0;
    for (int i = 0; i < NODE_COUNT && found < BEAM_COUNT; i++) {
        if (nodeReady(d.node[i], nowMs)) d.beamNode[found++] = i;
    }
    return found == BEAM_COUNT;
}

static bool allBeamsAlive(Detector& d, uint32_t nowMs) {
    for (int i = 0; i < BEAM_COUNT; i++) {
        if (!beamAlive(beamAt(d, i), nowMs)) return false;
    }
    return true;
}

static void tickWait(Detector& d, uint32_t nowMs) {
    if (!chooseBeams(d, nowMs)) {
        d.nodesReady = false;
        return;
    }
    if (!d.nodesReady) {
        d.nodesReady = true;
        d.nodesReadySinceMs = nowMs;
    }
    if (nowMs - d.nodesReadySinceMs >= NODES_STABLE_MS) enter(d, ST_COUNTDOWN, nowMs);
}

static void startLearning(Detector& d, uint32_t nowMs) {
    for (int i = 0; i < NODE_COUNT; i++) beamStartBaseline(d.node[i]);
    d.phase = LEARN_BASELINE;
    enter(d, ST_LEARN, nowMs);
}

static void finishLearning(Detector& d, uint32_t nowMs) {
    bool moved = false;
    bool enoughFrames = true;
    for (int i = 0; i < BEAM_COUNT; i++) {
        BeamDsp& beam = beamAt(d, i);
        moved |= noiseSwing(beam.distortionNoise) > CALIBRATION_MAX_SWING ||
                 noiseSwing(beam.levelNoise) > CALIBRATION_MAX_LEVEL_SWING_DB;
        enoughFrames &= beam.distortionNoise.count >= (uint32_t)MIN_BASELINE_FRAMES;
        d.beamWasAlive[i] = true;
    }
    d.phase = LEARN_NONE;
    if (!enoughFrames) {
        detectorCalibrate(d, nowMs);
        return;
    }
    d.noisyCalibration = moved;
    if (d.noisyCalibration && d.retries < MAX_CALIBRATION_RETRIES) {
        d.retries++;
        enter(d, ST_COUNTDOWN, nowMs);
        return;
    }
    enter(d, ST_CLEAR, nowMs);
}

static void tickLearn(Detector& d, uint32_t nowMs) {
    uint32_t elapsed = nowMs - d.stateSinceMs;
    if (d.phase == LEARN_BASELINE && elapsed >= BASELINE_MS) {
        for (int i = 0; i < BEAM_COUNT; i++) {
            if (beamAt(d, i).baseCount < (uint32_t)MIN_BASELINE_FRAMES) {
                detectorCalibrate(d, nowMs);
                return;
            }
        }
        for (int i = 0; i < NODE_COUNT; i++) beamStartNoise(d.node[i]);
        d.phase = LEARN_NOISE;
    }
    if (elapsed >= BASELINE_MS + NOISE_LEARN_MS) finishLearning(d, nowMs);
}

static bool looksLarge(Detector& d, uint32_t nowMs) {
    float weakest = 1e9f;
    float drop = 0.0f;
    for (int i = 0; i < BEAM_COUNT; i++) {
        BeamDsp& beam = beamAt(d, i);
        if (!beamAlive(beam, nowMs) || !beam.disturbed) return false;
        weakest = fminf(weakest, beam.presenceScore);
        drop += beamDropDb(beam);
    }
    return weakest >= d.tuning.largeScore && drop / BEAM_COUNT >= d.tuning.largeDropDb;
}

static bool largeConfirmed(Detector& d, uint32_t nowMs) {
    if (!looksLarge(d, nowMs)) {
        d.largeCandidate = false;
        return false;
    }
    if (!d.largeCandidate) {
        d.largeCandidate = true;
        d.largeSinceMs = nowMs;
    }
    return nowMs - d.largeSinceMs >= LARGE_PERSIST_MS;
}

static int refreshBeams(Detector& d, uint32_t nowMs, int& disturbed) {
    int alive = 0;
    disturbed = 0;
    for (int i = 0; i < BEAM_COUNT; i++) {
        BeamDsp& beam = beamAt(d, i);
        bool aliveNow = beamAlive(beam, nowMs);
        if (!aliveNow && d.beamWasAlive[i]) beamClearFilters(beam);
        d.beamWasAlive[i] = aliveNow;
        alive += aliveNow;
        disturbed += aliveNow && beam.disturbed;
    }
    return alive;
}

static void tickLive(Detector& d, uint32_t nowMs) {
    int disturbed = 0;
    int alive = refreshBeams(d, nowMs, disturbed);
    bool large = largeConfirmed(d, nowMs);
    if (disturbed > 0) d.lastDisturbedMs = nowMs;

    if (alive == 0) {
        if (d.state != ST_LINKLOST) enter(d, ST_LINKLOST, nowMs);
        return;
    }
    if (d.state == ST_LINKLOST) enter(d, ST_CLEAR, nowMs);

    if (d.state == ST_CLEAR) {
        bool inGrace = (int32_t)(d.graceUntilMs - nowMs) > 0;
        if (disturbed > 0 && !inGrace) {
            d.events++;
            d.acked = false;
            d.eventStartMs = nowMs;
            enter(d, ST_DETECTED, nowMs);
        }
    }
    if (d.state == ST_DETECTED && large) {
        d.acked = false;
        enter(d, ST_LARGE, nowMs);
    }
    if (isEvent(d.state) && nowMs - d.lastDisturbedMs >= EVENT_CLEAR_MS &&
        nowMs - d.eventStartMs >= EVENT_MIN_MS) {
        d.acked = false;
        enter(d, ST_CLEAR, nowMs);
    }
}

static void recordHistory(Detector& d, uint32_t nowMs) {
    if (nowMs - d.historyMs < HISTORY_PERIOD_MS) return;
    d.historyMs = nowMs;
    for (int i = 0; i < BEAM_COUNT; i++) {
        float score = isLive(d.state) ? fminf(beamAt(d, i).presenceScore, 4.0f) : 0.0f;
        d.history[i][d.historyIndex] = (uint8_t)(score * 25.0f);
    }
    d.historyIndex = (d.historyIndex + 1) % HISTORY_LEN;
}

void detectorTick(Detector& d, uint32_t nowMs) {
    if ((d.state == ST_COUNTDOWN || d.state == ST_LEARN) && !allBeamsAlive(d, nowMs)) {
        detectorCalibrate(d, nowMs);
    }
    switch (d.state) {
        case ST_WAIT:
            tickWait(d, nowMs);
            break;
        case ST_COUNTDOWN:
            if (nowMs - d.stateSinceMs >= COUNTDOWN_MS) startLearning(d, nowMs);
            break;
        case ST_LEARN:
            tickLearn(d, nowMs);
            break;
        default:
            tickLive(d, nowMs);
            break;
    }
    recordHistory(d, nowMs);
}

static void fillBeam(const Detector& d, int index, BeamView& view, uint32_t nowMs) {
    const BeamDsp& beam = d.node[d.beamNode[index]];
    view.node = d.beamNode[index];
    view.alive = beamAlive(beam, nowMs);
    view.disturbed = view.alive && beam.disturbed;
    view.presenceScore = view.alive ? beam.presenceScore : 0.0f;
    view.motionScore = view.alive ? beam.motionScore : 0.0f;
    view.dropDb = view.alive && beam.baseCount ? beamDropDb(beam) : 0.0f;
    memcpy(view.live, beam.fast, sizeof(view.live));
    memcpy(view.base, beam.base, sizeof(view.base));
    for (int i = 0; i < HISTORY_LEN; i++) {
        view.history[i] = d.history[index][(d.historyIndex + i) % HISTORY_LEN];
    }
}

void detectorView(const Detector& d, SysView& view, uint32_t nowMs) {
    uint32_t elapsed = nowMs - d.stateSinceMs;
    view.state = d.state;
    view.progressPct = d.state == ST_LEARN ? (uint8_t)fminf(100.0f, elapsed * 100.0f / (BASELINE_MS + NOISE_LEARN_MS)) : 0;
    view.countdown = d.state == ST_COUNTDOWN && elapsed < COUNTDOWN_MS ? (uint8_t)((COUNTDOWN_MS - elapsed + 999) / 1000) : 0;
    view.calibrationRetries = d.retries;
    view.noisyCalibration = d.noisyCalibration;
    view.acked = d.acked;
    view.sensitivity = d.tuning.sensitivity;
    view.events = d.events;
    view.nDisturbed = 0;
    for (int i = 0; i < NODE_COUNT; i++) {
        view.node[i].alive = beamAlive(d.node[i], nowMs);
        view.node[i].ready = nodeReady(d.node[i], nowMs);
        view.node[i].rssi = (int8_t)d.node[i].rssi;
        view.node[i].pps = view.node[i].alive ? d.node[i].pps : 0;
    }
    for (int i = 0; i < BEAM_COUNT; i++) {
        fillBeam(d, i, view.beam[i], nowMs);
        view.nDisturbed += view.beam[i].disturbed;
    }
}
