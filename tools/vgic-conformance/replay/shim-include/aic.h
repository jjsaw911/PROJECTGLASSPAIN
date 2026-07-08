#pragma once
#include "types.h"

void aic_set_mask(int irq, bool active);
void aic_set_affinity(int irq, int cpu);
