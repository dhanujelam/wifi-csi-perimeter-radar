#pragma once
#include <stdint.h>
#include "config.h"

enum SysState : uint8_t {
    ST_WAIT = 0,
    ST_COUNTDOWN = 1,
    ST_LEARN = 2,
    ST_CLEAR = 3,
    ST_DETECTED = 4,
    ST_LARGE = 5,
    ST_LINKLOST = 6,
};

struct Tuning {
    uint8_t sensitivity;
    float distortionFloor;
    float motionFloor;
    float levelFloorDb;
    float largeScore;
    float largeDropDb;
};

struct NodeView {
    bool alive;
    bool ready;
    int8_t rssi;
    uint16_t pps;
};

struct BeamView {
    uint8_t node;
    bool alive;
    bool disturbed;
    float presenceScore;
    float motionScore;
    float dropDb;
    float live[N_BINS];
    float base[N_BINS];
    uint8_t history[HISTORY_LEN];
};

struct SysView {
    SysState state;
    uint8_t progressPct;
    uint8_t countdown;
    uint8_t calibrationRetries;
    bool noisyCalibration;
    bool acked;
    uint8_t nDisturbed;
    uint8_t sensitivity;
    uint16_t events;
    NodeView node[NODE_COUNT];
    BeamView beam[BEAM_COUNT];
};
