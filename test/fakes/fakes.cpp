// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

// Connects the Arduino and ESP32 functions used by the firmware to the simulator.
#include <Arduino.h>
#include <chrono>
#include <deque>
#include <esp_timer.h>
extern "C" {
  #include <driver/timer.h>
  #include <soc/gpio_struct.h>
}
#include <driver/uart.h>
#include "support/simulator.h"

EspClass ESP;
HardwareSerial Serial;
gpio_dev_t GPIO;

size_t getArduinoLoopTaskStackSize() { return 16384; }
size_t heap_caps_get_largest_free_block(uint32_t) { return 100000; }

#pragma region pins
void pinMode(uint8_t, uint8_t) {}
int digitalRead(uint8_t pin) { return sim.pin(pin); }
void digitalWrite(uint8_t pin, uint8_t level) { sim.set_pin(pin, level); }

// The firmware polls its inputs. Rather than silently never calling the handler, stop if that changes.
void attachInterrupt(uint8_t, std::function<void(void)>, int)
{
  fprintf(stderr, "The simulator does not support pin interrupts, add them to test/support/simulator.cpp\n");
  abort();
}
void detachInterrupt(uint8_t) {}
#pragma endregion

#pragma region time and tasks
void delay(uint32_t ms) { sim.delay(ms); }
int64_t esp_timer_get_time() { return sim.now_us(); }
TickType_t xTaskGetTickCount() { return (TickType_t)(sim.now_us() / 1000); }
void vTaskDelay(TickType_t ticks) { sim.delay(ticks); }
void vTaskDelete(TaskHandle_t task) { sim.delete_task(task); }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 8192; }

BaseType_t xTaskCreatePinnedToCore(void (*function)(void*), const char*, uint32_t, void* args, UBaseType_t priority,
  TaskHandle_t* handle, BaseType_t)
{
  *handle = sim.create_task(function, args, priority);
  return pdTRUE;
}
#pragma endregion

#pragma region semaphores
SemaphoreHandle_t xSemaphoreCreateBinary()
{
  static std::deque<StaticSemaphore_t> semaphores;
  return &semaphores.emplace_back();
}

SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* buffer)
{
  buffer->available = true;
  return buffer;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks)
{
  std::unique_lock<std::mutex> lock(semaphore->mutex);
  const auto is_available = [semaphore] { return semaphore->available; };
  if(ticks == portMAX_DELAY) semaphore->given.wait(lock, is_available);
  else if(!semaphore->given.wait_for(lock, std::chrono::milliseconds(ticks), is_available)) return pdFALSE;
  semaphore->available = false;
  return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
  std::lock_guard<std::mutex> lock(semaphore->mutex);
  semaphore->available = true;
  semaphore->given.notify_one();
  return pdTRUE;
}
#pragma endregion

#pragma region hardware timers
extern "C" {
  int timer_init(int, int timer, const timer_config_t* config)
  {
    sim.timers[timer] = Simulator::Timer();
    sim.timers[timer].running = config->counter_en;
    return 0;
  }
  int timer_start(int, int timer) { sim.timers[timer].running = true; return 0; }
  int timer_pause(int, int timer) { sim.timers[timer].running = false; return 0; }
  int timer_set_counter_value(int, int timer, uint64_t value) { sim.timers[timer].started_us = sim.now_us() - value; return 0; }
  int timer_get_counter_value(int, int timer, uint64_t* value) { *value = sim.now_us() - sim.timers[timer].started_us; return 0; }
  int timer_set_alarm_value(int, int timer, uint64_t value) { sim.timers[timer].alarm_us = value; return 0; }
  int timer_enable_intr(int, int) { return 0; }
  int timer_disable_intr(int, int) { return 0; }
  int timer_isr_callback_add(int, int timer, timer_isr_t handler, void* args, int)
  {
    sim.timers[timer].handler = handler;
    sim.timers[timer].args = args;
    return 0;
  }
  void timer_group_clr_intr_status_in_isr(int, int) {}
}
#pragma endregion

#pragma region serial port
void HardwareSerial::begin(unsigned long) { _started = true; }
void HardwareSerial::end() { _started = false; }

size_t HardwareSerial::setTxBufferSize(size_t size)
{
  if(_started) return 0;                    // same as the real one, this only works before begin()
  tx_buffer_size = size;
  return size;
}

size_t HardwareSerial::write(const uint8_t* data, size_t size)
{
  output.append((const char*)data, size);
  writes++;
  return size;
}

int uart_get_tx_buffer_free_size(int, size_t* size)
{
  *size = Serial.tx_buffer_free;
  return 0;
}
#pragma endregion
