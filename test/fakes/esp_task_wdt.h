// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <freertos/task.h>

inline int esp_task_wdt_add(TaskHandle_t) { return 0; }
inline int esp_task_wdt_reset() { return 0; }
