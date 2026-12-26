#include "dsp.h"
#include <math.h>
#include <string.h>

static const uint8_t VALID_BINS[N_BINS] = {
     1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13,
    14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
    38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50,
    51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
};

bool ringPush(FrameRing& ring, const int8_t* buf, int8_t rssi, bool firstWordInvalid) {
    uint8_t write = ring.writeIndex;
    uint8_t next = (write + 1) % RING_SIZE;
    if (next == __atomic_load_n(&ring.readIndex, __ATOMIC_ACQUIRE)) return false;
    CsiFrame& slot = ring.slots[write];
    memcpy(slot.buf, buf, CSI_BUF_LEN);
    slot.rssi = rssi;
    slot.firstWordInvalid = firstWordInvalid;
    __atomic_store_n(&ring.writeIndex, next, __ATOMIC_RELEASE);
    return true;
}

bool ringPop(FrameRing& ring, CsiFrame& out) {
    uint8_t read = ring.readIndex;
    if (read == __atomic_load_n(&ring.writeIndex, __ATOMIC_ACQUIRE)) return false;
    out = ring.slots[read];
    __atomic_store_n(&ring.readIndex, (uint8_t)((read + 1) % RING_SIZE), __ATOMIC_RELEASE);
    return true;
}

static bool extractShape(const CsiFrame& frame, float shape[N_BINS]) {
    float energy = 0.0f;
    for (int b = 0; b < N_BINS; b++) {
        int bin = VALID_BINS[b];
        if (bin == 1 && frame.firstWordInvalid) bin = 2;
        float im = frame.buf[bin * 2];
        float re = frame.buf[bin * 2 + 1];
        shape[b] = sqrtf(im * im + re * re);
        energy += shape[b] * shape[b];
    }
    float norm = sqrtf(energy);
    if (norm < MIN_FRAME_ENERGY) return false;
    for (int b = 0; b < N_BINS; b++) shape[b] *= 100.0f / norm;
    return true;
}

static float meanDistance(const float* a, const float* b) {
    float sum = 0.0f;
    for (int i = 0; i < N_BINS; i++) sum += fabsf(a[i] - b[i]);
    return sum / N_BINS;
}

static void blend(float* target, const float* source, float alpha) {
    for (int i = 0; i < N_BINS; i++) target[i] += alpha * (source[i] - target[i]);
}

static void noiseAdd(NoiseStats& stats, float value) {
    stats.count++;
    float delta = value - stats.mean;
    stats.mean += delta / stats.count;
    stats.m2 += delta * (value - stats.mean);
    stats.peak = fmaxf(stats.peak, value);
}

static float noiseLimit(const NoiseStats& stats, float floorAboveMean) {
    float sigma = stats.count > 1 ? sqrtf(stats.m2 / (stats.count - 1)) : 0.0f;
    float limit = fmaxf(NOISE_SIGMAS * sigma, (stats.peak - stats.mean) * NOISE_PEAK_MARGIN);
    return fmaxf(limit, floorAboveMean);
}

static float noiseScore(const NoiseStats& stats, float value, float floorAboveMean, float scale) {
    return fmaxf(0.0f, (value - stats.mean) / (noiseLimit(stats, floorAboveMean) * scale));
}

float noiseSwing(const NoiseStats& stats) {
    return stats.peak - stats.mean;
}

void beamReset(BeamDsp& beam) {
    memset(&beam, 0, sizeof(beam));
}

void beamClearFilters(BeamDsp& beam) {
    beam.seeded = false;
    beam.glitchRun = 0;
    beam.distortion = 0.0f;
    beam.motion = 0.0f;
    beam.levelShift = 0.0f;
    beam.presenceScore = 0.0f;
    beam.motionScore = 0.0f;
    beam.onCount = 0;
    beam.offCount = 0;
    beam.disturbed = false;
    beam.stillSinceMs = 0;
}

void beamStartBaseline(BeamDsp& beam) {
    beamClearFilters(beam);
    memset(beam.base, 0, sizeof(beam.base));
    beam.baseRssi = 0.0f;
    beam.baseCount = 0;
}

void beamStartNoise(BeamDsp& beam) {
    beam.distortionNoise = {};
    beam.motionNoise = {};
    beam.levelNoise = {};
}

void beamAdoptCurrent(BeamDsp& beam) {
    memcpy(beam.base, beam.slow, sizeof(beam.base));
    beam.baseRssi = beam.rssi;
    beam.onCount = 0;
    beam.offCount = 0;
    beam.disturbed = false;
    beam.stillSinceMs = 0;
}

bool beamAlive(const BeamDsp& beam, uint32_t nowMs) {
    return beam.everSeen && nowMs - beam.lastFrameMs < NODE_DEAD_MS;
}

float beamDropDb(const BeamDsp& beam) {
    return fmaxf(0.0f, beam.baseRssi - beam.rssi);
}

static void countPacket(BeamDsp& beam, uint32_t nowMs) {
    beam.everSeen = true;
    beam.lastFrameMs = nowMs;
    beam.ppsCount++;
    uint32_t elapsed = nowMs - beam.ppsWindowMs;
    if (elapsed >= 1000) {
        beam.pps = (uint16_t)(beam.ppsCount * 1000UL / elapsed);
        beam.ppsCount = 0;
        beam.ppsWindowMs = nowMs;
    }
}

static bool isGlitch(BeamDsp& beam) {
    if (meanDistance(beam.shape, beam.fast) > GLITCH_DISTANCE && beam.glitchRun < GLITCH_MAX_RUN) {
        beam.glitchRun++;
        return true;
    }
    beam.glitchRun = 0;
    return false;
}

static void updateFilters(BeamDsp& beam, float rssi) {
    if (!beam.seeded) {
        memcpy(beam.fast, beam.shape, sizeof(beam.fast));
        memcpy(beam.slow, beam.shape, sizeof(beam.slow));
        beam.rssi = rssi;
        beam.seeded = true;
        beam.warmupLeft = WARMUP_FRAMES;
        return;
    }
    blend(beam.fast, beam.shape, FAST_ALPHA);
    blend(beam.slow, beam.shape, SLOW_ALPHA);
    beam.rssi += RSSI_ALPHA * (rssi - beam.rssi);
}

static void addToBaseline(BeamDsp& beam, float rssi) {
    beam.baseCount++;
    blend(beam.base, beam.shape, 1.0f / beam.baseCount);
    beam.baseRssi += (rssi - beam.baseRssi) / beam.baseCount;
}

static void updateDisturbed(BeamDsp& beam) {
    bool trigger = beam.presenceScore >= 1.0f ||
                   (beam.motionScore >= 1.0f && beam.presenceScore >= MOTION_ASSIST_SCORE);
    bool release = beam.presenceScore < RELEASE_SCORE;
    beam.onCount = trigger ? (beam.onCount < 255 ? beam.onCount + 1 : 255) : 0;
    beam.offCount = release ? (beam.offCount < 255 ? beam.offCount + 1 : 255) : 0;
    if (!beam.disturbed && beam.onCount >= DEBOUNCE_ON_FRAMES) beam.disturbed = true;
    if (beam.disturbed && beam.offCount >= DEBOUNCE_OFF_FRAMES) beam.disturbed = false;
}

static void trackStillness(BeamDsp& beam, uint32_t nowMs) {
    if (!beam.disturbed || beam.motionScore >= STILL_MOTION_SCORE) {
        beam.stillSinceMs = nowMs;
    } else if (nowMs - beam.stillSinceMs >= ADAPT_AFTER_STILL_MS) {
        beamAdoptCurrent(beam);
        beam.stillSinceMs = nowMs;
    }
}

void beamProcess(BeamDsp& beam, const CsiFrame& frame, uint32_t nowMs, LearnPhase phase, const Tuning& tuning, bool allowDrift) {
    if (!extractShape(frame, beam.shape)) return;
    countPacket(beam, nowMs);
    if (beam.seeded && isGlitch(beam)) return;
    updateFilters(beam, frame.rssi);

    if (phase == LEARN_BASELINE) {
        addToBaseline(beam, frame.rssi);
        return;
    }
    if (beam.baseCount == 0) return;
    if (beam.warmupLeft > 0) {
        beam.warmupLeft--;
        beam.distortion = meanDistance(beam.fast, beam.base);
        return;
    }

    beam.distortion += METRIC_ALPHA * (meanDistance(beam.fast, beam.base) - beam.distortion);
    beam.motion += METRIC_ALPHA * (meanDistance(beam.fast, beam.slow) - beam.motion);
    beam.levelShift = fabsf(beam.baseRssi - beam.rssi);

    if (phase == LEARN_NOISE) {
        noiseAdd(beam.distortionNoise, beam.distortion);
        noiseAdd(beam.motionNoise, beam.motion);
        noiseAdd(beam.levelNoise, beam.levelShift);
        return;
    }
    if (beam.distortionNoise.count == 0) return;

    float scale = SENSITIVITY_SCALE[tuning.sensitivity];
    float shapeScore = noiseScore(beam.distortionNoise, beam.distortion, tuning.distortionFloor, scale);
    float levelScore = noiseScore(beam.levelNoise, beam.levelShift, tuning.levelFloorDb, scale);
    beam.presenceScore = sqrtf(shapeScore * shapeScore + levelScore * levelScore);
    beam.motionScore = noiseScore(beam.motionNoise, beam.motion, tuning.motionFloor, scale);
    updateDisturbed(beam);
    trackStillness(beam, nowMs);

    if (allowDrift && beam.presenceScore < DRIFT_MAX_SCORE) {
        blend(beam.base, beam.fast, DRIFT_ALPHA);
        beam.baseRssi += DRIFT_ALPHA * (beam.rssi - beam.baseRssi);
    }
}
