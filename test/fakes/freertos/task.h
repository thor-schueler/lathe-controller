// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include "FreeRTOS.h"

struct SimulatedTask;
typedef SimulatedTask* TaskHandle_t;

BaseType_t xTaskCreatePinnedToCore(void (*function)(void*), const char* name, uint32_t stack_size, void* args,
  UBaseType_t priority, TaskHandle_t* handle, BaseType_t core);
void vTaskDelete(TaskHandle_t task);
void vTaskDelay(TickType_t ticks);
TickType_t xTaskGetTickCount();
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
