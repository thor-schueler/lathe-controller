// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include "simulator.h"
#include <Arduino.h>
#include <algorithm>
#include <semaphore>
#include <thread>
#include "src/controller/controller.h"
extern "C" {
  #include <soc/gpio_struct.h>
}

Simulator sim;

namespace
{
  struct TaskDeleted {};                    // thrown inside of a task to end it
  thread_local SimulatedTask* current_task = nullptr;
  std::binary_semaphore task_paused{0};
}

// Each task has its own thread, but only one of them, or the test, is ever running.
struct SimulatedTask
{
  unsigned int priority = 0;
  uint64_t wake_us = 0;
  bool deleted = false;
  std::binary_semaphore resume{0};
  std::thread thread;
};

void Simulator::reset()
{
  _now_us = 0;
  _next_alarm_us = 0;
  _quiet_alarms = 0;
  keep_sampling = false;
  on_ms = nullptr;
  on_step = nullptr;
  on_pin = nullptr;
  for(auto& handler : on_falling) handler = nullptr;
  for(int i = 0; i < PIN_COUNT; i++) set_pin(i, LOW);
}

void Simulator::set_pin(int pin, bool level)
{
  if(_pins[pin] == level) return;
  if(on_pin) on_pin(pin, level);
  _pins[pin] = level;
  if(pin == I_SPINDLE_PULSE) _quiet_alarms = 0;

  uint32_t& input = pin < 32 ? GPIO.in : GPIO.in1.data;
  const uint32_t mask = 1u << (pin % 32);
  input = level ? input | mask : input & ~mask;
  if(!level && on_falling[pin]) on_falling[pin]();
}

void Simulator::run_us(uint64_t us)
{
  const uint64_t end = _now_us + us;
  while(_now_us < end)
  {
    uint64_t next = std::min(end, (_now_us / 1000 + 1) * 1000);

    // The timer interrupt samples the spindle pulse 40,000 times per second. Skip it while the spindle does not turn,
    // this makes the tests a lot faster.
    const bool needs_timer = timer.state == SimulatedTimer::State::Running && timer.handler != nullptr && timer.alarm_us > 0
      && (keep_sampling || _quiet_alarms < 100);
    if(needs_timer)
    {
      if(_next_alarm_us <= _now_us) _next_alarm_us = _now_us + timer.alarm_us;
      next = std::min(next, _next_alarm_us);
    }

    _now_us = next;
    if(on_step) on_step();
    if(_now_us % 1000 == 0 && on_ms) on_ms();
    if(needs_timer && _now_us == _next_alarm_us) run_timer();
    if(_now_us % 1000 == 0) run_tasks();
  }
}

void Simulator::run_timer()
{
  _quiet_alarms++;
  const gptimer_alarm_event_data_t event = { timer.alarm_us, timer.alarm_us };
  timer.handler(&timer, &event, timer.args);
}

void Simulator::run_tasks()
{
  for(auto& task : _tasks)
  {
    if(task->wake_us > _now_us) continue;
    task->resume.release();
    task_paused.acquire();
  }
}

void Simulator::delay(uint32_t ms)
{
  if(current_task == nullptr) return run_ms(ms);

  current_task->wake_us = (_now_us / 1000 + ms) * 1000;
  task_paused.release();
  current_task->resume.acquire();
  if(current_task->deleted) throw TaskDeleted();
}

SimulatedTask* Simulator::create_task(void (*function)(void*), void* args, unsigned int priority)
{
  auto task = std::make_unique<SimulatedTask>();
  SimulatedTask* handle = task.get();
  handle->priority = priority;
  handle->wake_us = _now_us;
  handle->thread = std::thread([handle, function, args]
  {
    current_task = handle;
    handle->resume.acquire();
    if(handle->deleted) return;
    try { function(args); }
    catch(const TaskDeleted&) { return; }
    fprintf(stderr, "A task has returned. FreeRTOS does not allow this and would reset the controller.\n");
    abort();
  });

  auto position = std::find_if(_tasks.begin(), _tasks.end(), [priority](const auto& other) { return other->priority < priority; });
  _tasks.insert(position, std::move(task));
  return handle;
}

void Simulator::delete_task(SimulatedTask* task)
{
  task->deleted = true;
  task->resume.release();
  task->thread.join();
  _tasks.erase(std::find_if(_tasks.begin(), _tasks.end(), [task](const auto& other) { return other.get() == task; }));
}
