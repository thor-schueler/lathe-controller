// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

// Connects the Arduino and ESP32 functions used by the firmware to the simulator.
#include <Arduino.h>
#include <chrono>
#include <deque>
#include <esp_timer.h>
extern "C" {
  #include <soc/gpio_struct.h>
}
#include <driver/gptimer.h>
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

void attachInterrupt(uint8_t pin, std::function<void(void)> handler, int mode)
{
  if(mode != FALLING)
  {
    fprintf(stderr, "The simulator only supports interrupts on a falling edge, add others to test/support/simulator.cpp\n");
    abort();
  }
  sim.on_falling[pin] = handler;
}
void detachInterrupt(uint8_t pin) { sim.on_falling[pin] = nullptr; }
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

#pragma region hardware timer
// Follows the order of calls the real driver insists on: a timer is created, then enabled, then started. There is only
// one, so this also fails if a controller did not release its timer.
esp_err_t gptimer_new_timer(const gptimer_config_t* config, gptimer_handle_t* timer)
{
  if(config->direction != GPTIMER_COUNT_UP || config->resolution_hz != 1000000) return ESP_ERR_INVALID_ARG;
  if(sim.fail_timer || sim.timer.state != SimulatedTimer::State::Free) return ESP_ERR_NOT_FOUND;
  sim.timer = SimulatedTimer();
  sim.timer.state = SimulatedTimer::State::Created;
  *timer = &sim.timer;
  return ESP_OK;
}

static esp_err_t change_state(gptimer_handle_t timer, SimulatedTimer::State from, SimulatedTimer::State to)
{
  if(timer == nullptr) return ESP_ERR_INVALID_ARG;
  if(timer->state != from) return ESP_ERR_INVALID_STATE;
  timer->state = to;
  return ESP_OK;
}

esp_err_t gptimer_enable(gptimer_handle_t timer) { return change_state(timer, SimulatedTimer::State::Created, SimulatedTimer::State::Enabled); }
esp_err_t gptimer_start(gptimer_handle_t timer) { return change_state(timer, SimulatedTimer::State::Enabled, SimulatedTimer::State::Running); }
esp_err_t gptimer_stop(gptimer_handle_t timer) { return change_state(timer, SimulatedTimer::State::Running, SimulatedTimer::State::Enabled); }
esp_err_t gptimer_disable(gptimer_handle_t timer) { return change_state(timer, SimulatedTimer::State::Enabled, SimulatedTimer::State::Created); }
esp_err_t gptimer_del_timer(gptimer_handle_t timer) { return change_state(timer, SimulatedTimer::State::Created, SimulatedTimer::State::Free); }

esp_err_t gptimer_register_event_callbacks(gptimer_handle_t timer, const gptimer_event_callbacks_t* callbacks, void* args)
{
  if(timer->state != SimulatedTimer::State::Created) return ESP_ERR_INVALID_STATE;
  timer->handler = callbacks->on_alarm;
  timer->args = args;
  return ESP_OK;
}

esp_err_t gptimer_set_alarm_action(gptimer_handle_t timer, const gptimer_alarm_config_t* config)
{
  if(!config->flags.auto_reload_on_alarm || config->reload_count >= config->alarm_count) return ESP_ERR_INVALID_ARG;
  timer->alarm_us = config->alarm_count - config->reload_count;
  return ESP_OK;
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
