// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <condition_variable>
#include <mutex>
#include "FreeRTOS.h"

// A real lock, as the logger is also tested with several threads that run at the same time.
struct StaticSemaphore_t
{
  std::mutex mutex;
  std::condition_variable given;
  bool available = false;
};
typedef StaticSemaphore_t* SemaphoreHandle_t;

SemaphoreHandle_t xSemaphoreCreateBinary();
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* buffer);
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore);
