// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <driver/gptimer.h>

struct SimulatedTask;

/**
 * @brief The hardware timer, it calls a handler at a fixed interval
 */
struct SimulatedTimer
{
  enum class State { Free, Created, Enabled, Running };
  State state = State::Free;
  uint64_t alarm_us = 0;
  gptimer_alarm_cb_t handler = nullptr;
  void* args = nullptr;
};

/**
 * @brief Simulates the parts of the ESP32 the firmware uses: time, pins, tasks and a hardware timer.
 * @details Time only passes when a test calls run_ms() or run_us(), or when setup() calls delay(). The tasks of
 * the firmware take turns: a task runs until it calls vTaskDelay() or sends something to the display. Only sending
 * takes time, as long as on the real SPI bus, other code takes none. So every run gives the same result, and an hour of
 * simulated time takes seconds. It also means that other problems that only occur when tasks interrupt each other, or
 * when code is slow, do not show up here.
 */
class Simulator
{
public:
  static const int PIN_COUNT = 40;

  /**
   * @brief Goes back to the state after a reset. All tasks and the timer must have been deleted.
   */
  void reset();

  /**
   * @brief Lets time pass
   */
  void run_ms(uint64_t ms) { run_us(ms * 1000); }
  void run_us(uint64_t us);

  /**
   * @brief Sets the clock without running anything
   */
  void set_time_us(uint64_t us) { _now_us = us; }
  uint64_t now_us() const { return _now_us; }
  uint64_t now_ms() const { return _now_us / 1000; }

  int pin(int pin) const { return _pins[pin]; }
  void set_pin(int pin, bool level);

  // used by the simulated Arduino and ESP32 functions
  SimulatedTask* create_task(void (*function)(void*), void* args, unsigned int priority);
  void delete_task(SimulatedTask* task);
  void delay(uint32_t ms);
  SimulatedTimer timer;
  bool fail_timer = false;                            // creating the timer fails
  bool keep_sampling = false;                         // see run_us()

  std::function<void()> on_falling[PIN_COUNT];        // pin interrupts of the firmware
  std::function<void()> on_ms;                        // called every ms, before the tasks
  std::function<void()> on_step;                      // called whenever time has passed
  std::function<void(int pin, bool level)> on_pin;    // called when a pin changes, before the change

private:
  void run_tasks();
  void run_timer();

  uint64_t _now_us = 0;
  uint64_t _next_alarm_us = 0;
  int _quiet_alarms = 0;                              // timer interrupts since the spindle pulse pin has changed
  bool _pins[PIN_COUNT] = {};
  std::vector<std::unique_ptr<SimulatedTask>> _tasks; // highest priority first
};
extern Simulator sim;
