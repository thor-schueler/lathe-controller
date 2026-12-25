// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <cstdint>

class EspClass
{
public:
  uint32_t getHeapSize() { return 320000; }
  uint32_t getFreeHeap() { return 200000; }
  uint32_t getPsramSize() { return 0; }
  uint32_t getFreePsram() { return 0; }
};
extern EspClass ESP;
