// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <stdint.h>

// The firmware includes this inside of extern "C"

#define TIMER_GROUP_0 0
#define TIMER_0 0
#define TIMER_1 1
#define TIMER_ALARM_DIS 0
#define TIMER_ALARM_EN 1
#define TIMER_PAUSE 0
#define TIMER_COUNT_UP 1
#define TIMER_AUTORELOAD_DIS 0
#define TIMER_AUTORELOAD_EN 1
#define ESP_INTR_FLAG_IRAM 0

typedef struct
{
  int alarm_en;
  int counter_en;
  int intr_type;
  int counter_dir;
  int auto_reload;
  uint32_t divider;
} timer_config_t;

typedef bool (*timer_isr_t)(void*);

int timer_init(int group, int timer, const timer_config_t* config);
int timer_start(int group, int timer);
int timer_pause(int group, int timer);
int timer_set_counter_value(int group, int timer, uint64_t value);
int timer_get_counter_value(int group, int timer, uint64_t* value);
int timer_set_alarm_value(int group, int timer, uint64_t value);
int timer_enable_intr(int group, int timer);
int timer_disable_intr(int group, int timer);
int timer_isr_callback_add(int group, int timer, timer_isr_t handler, void* args, int flags);
void timer_group_clr_intr_status_in_isr(int group, int timer);
