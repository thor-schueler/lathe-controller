// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <stdint.h>

typedef struct
{
  uint32_t in;                  // level of pins 0 to 31
  struct { uint32_t data; } in1; // level of pins 32 to 39
} gpio_dev_t;
extern gpio_dev_t GPIO;
