#pragma once
#include "types.h"

void tftBegin();
void tftNextPage();
void tftTick(const SysView& view, uint32_t nowMs);
