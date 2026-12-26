#pragma once
#include "types.h"

void rgbBegin();
void rgbButtonBlink(uint32_t nowMs);
void rgbTick(const SysView& view, uint32_t nowMs);
