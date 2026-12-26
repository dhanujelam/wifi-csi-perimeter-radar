#pragma once
#include "types.h"

struct CsiFrame {
    int8_t buf[CSI_BUF_LEN];
    int8_t rssi;
    bool firstWordInvalid;
};

struct FrameRing {
    CsiFrame slots[RING_SIZE];
    uint8_t writeIndex;
    uint8_t readIndex;
};

bool ringPush(FrameRing& ring, const int8_t* buf, int8_t rssi, bool firstWordInvalid);
bool ringPop(FrameRing& ring, CsiFrame& out);

struct NoiseStats {
    uint32_t count;
    float mean;
    float m2;
    float peak;
};

enum LearnPhase : uint8_t { LEARN_NONE, LEARN_BASELINE, LEARN_NOISE };

struct BeamDsp {
    float shape[N_BINS];
    float fast[N_BINS];
    float slow[N_BINS];
    float base[N_BINS];
    float baseRssi;
    float rssi;
    uint32_t baseCount;
    bool seeded;
    uint8_t glitchRun;
    uint8_t warmupLeft;

    float distortion;
    float motion;
    float levelShift;
    float presenceScore;
    float motionScore;
    NoiseStats distortionNoise;
    NoiseStats motionNoise;
    NoiseStats levelNoise;

    uint8_t onCount;
    uint8_t offCount;
    bool disturbed;
    uint32_t stillSinceMs;

    bool everSeen;
    uint32_t lastFrameMs;
    uint32_t ppsWindowMs;
    uint16_t ppsCount;
    uint16_t pps;
};

void beamReset(BeamDsp& beam);
void beamClearFilters(BeamDsp& beam);
void beamStartBaseline(BeamDsp& beam);
void beamStartNoise(BeamDsp& beam);
void beamAdoptCurrent(BeamDsp& beam);
void beamProcess(BeamDsp& beam, const CsiFrame& frame, uint32_t nowMs, LearnPhase phase, const Tuning& tuning, bool allowDrift);
bool beamAlive(const BeamDsp& beam, uint32_t nowMs);
float beamDropDb(const BeamDsp& beam);
float noiseSwing(const NoiseStats& stats);
