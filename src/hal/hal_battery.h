#pragma once

#include "app_types.h"

/* Returns zero if the ADC pad or voltage is invalid. */
u16 battery_read_mv(void);
