#pragma once
#include "dsp.h"

struct Detector {
    BeamDsp node[NODE_COUNT];
    uint8_t beamNode[BEAM_COUNT];
    bool beamWasAlive[BEAM_COUNT];
    Tuning tuning;

    SysState state;
    LearnPhase phase;
    uint32_t stateSinceMs;
    uint32_t nodesReadySinceMs;
    bool nodesReady;
    uint8_t retries;
    bool noisyCalibration;

    uint32_t eventStartMs;
    uint32_t lastDisturbedMs;
    uint32_t largeSinceMs;
    bool largeCandidate;
    uint32_t graceUntilMs;
    bool acked;
    uint16_t events;

    uint8_t history[BEAM_COUNT][HISTORY_LEN];
    uint8_t historyIndex;
    uint32_t historyMs;
};

Tuning defaultTuning();
void detectorBegin(Detector& detector, const Tuning& tuning, uint32_t nowMs);
void detectorFrame(Detector& detector, int node, const CsiFrame& frame, uint32_t nowMs);
void detectorTick(Detector& detector, uint32_t nowMs);
void detectorCalibrate(Detector& detector, uint32_t nowMs);
void detectorAcknowledge(Detector& detector);
void detectorButtonGrace(Detector& detector, uint32_t nowMs);
void detectorView(const Detector& detector, SysView& view, uint32_t nowMs);
