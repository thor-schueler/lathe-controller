// Copyright (c) Microsoft Corporation. All rights reserved.
// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include <Arduino.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SerialLogger.h"

/**
 * @brief Writes the time since startup and the level to the buffer, in the form "; 12.345 s [INFO] ".
 *
 * @param buffer The buffer to write to
 * @param size The size of the buffer
 * @param level The level of the line
 * @return size_t The number of characters written
 */
static size_t write_prefix(char* buffer, size_t size, const char* level)
{
  const uint64_t ms = esp_timer_get_time() / 1000;
  return snprintf(buffer, size, "; %lu.%03u s [%s] ", (unsigned long)(ms / 1000), (unsigned)(ms % 1000), level);
}

#pragma region Information Logging methods
/**
 * @brief Logs an information message to the serial console.
 *
 * @param message The message to log
 */
void SerialLogger::Info(const char* message)
{
  Info_f("%s", message != nullptr ? message : "");
}

void SerialLogger::Info(const __FlashStringHelper* message)
{
  Info(reinterpret_cast<const char*>(message));
}

void SerialLogger::Info(const String& message)
{
  Info(message.c_str());
}

/**
 * @brief Logs a formatted message to the serial console. Follows printf conventions.
 *
 * @param format The format string
 * @param ... Argument list for the token replacement in the format string.
 * @return size_t The length of the message without time and level. 0 if nothing was logged.
 */
size_t SerialLogger::Info_f(const char* format, ...)
{
  va_list args;
  va_start(args, format);
  const size_t length = log("INFO", format, args);
  va_end(args);
  return length;
}

size_t SerialLogger::Info_f(const __FlashStringHelper* format, ...)
{
  va_list args;
  va_start(args, format);
  const size_t length = log("INFO", reinterpret_cast<const char*>(format), args);
  va_end(args);
  return length;
}
#pragma endregion

#pragma region Error Logging methods
/**
 * @brief Logs an error message to the serial console.
 *
 * @param message The message to log
 */
void SerialLogger::Error(const char* message)
{
  Error_f("%s", message != nullptr ? message : "");
}

void SerialLogger::Error(const __FlashStringHelper* message)
{
  Error(reinterpret_cast<const char*>(message));
}

void SerialLogger::Error(const String& message)
{
  Error(message.c_str());
}

/**
 * @brief Logs a formatted error to the serial console. Follows printf conventions.
 *
 * @param format The format string
 * @param ... Argument list for the token replacement in the format string.
 * @return size_t The length of the message without time and level. 0 if nothing was logged.
 */
size_t SerialLogger::Error_f(const char* format, ...)
{
  va_list args;
  va_start(args, format);
  const size_t length = log("ERROR", format, args);
  va_end(args);
  return length;
}

size_t SerialLogger::Error_f(const __FlashStringHelper* format, ...)
{
  va_list args;
  va_start(args, format);
  const size_t length = log("ERROR", reinterpret_cast<const char*>(format), args);
  va_end(args);
  return length;
}
#pragma endregion

#pragma region Settings
/**
 * @brief Starts the serial port, or restarts it with a different transmission speed. Call this in setup(),
 * before anything is logged and before other tasks are started.
 * @param speed - the transmission speed.
 */
void SerialLogger::SetSpeed(uint32_t speed)
{
  if(_mutex == nullptr) _mutex = xSemaphoreCreateMutexStatic(&_mutex_buffer);

  xSemaphoreTake(_mutex, portMAX_DELAY);
  if(Serial)
  {
    Serial.flush();
    Serial.end();
  }
  Serial.setTxBufferSize(SERIAL_LOGGER_TX_BUFFER_SIZE);
    // buffer the output so logging does not hold up the task managing the relays
  Serial.begin(speed);
  xSemaphoreGive(_mutex);
}

/**
 * @brief Sends what is still in the buffer, and from then on drops lines rather than wait when the buffer is
 * full. Call this before starting tasks that must not be held up.
 */
void SerialLogger::DropWhenFull()
{
  if(_mutex == nullptr) return;

  xSemaphoreTake(_mutex, portMAX_DELAY);
  Serial.flush();
  _drop_when_full = true;
  xSemaphoreGive(_mutex);
}
#pragma endregion

#pragma region private methods
/**
 * @brief Formats a line and writes it to the serial console.
 *
 * @param level The level of the line, "INFO" or "ERROR"
 * @param format The format string
 * @param args Argument list for the token replacement in the format string.
 * @return size_t The length of the message without time and level. 0 if nothing was logged.
 */
size_t SerialLogger::log(const char* level, const char* format, va_list args)
{
  if(_mutex == nullptr || format == nullptr) return 0;

  char stack_buffer[LINE_BUFFER_SIZE];
  char* line = stack_buffer;
  const size_t prefix = write_prefix(line, sizeof(stack_buffer), level);
  size_t available = sizeof(stack_buffer) - prefix - 1;
    // the line ending needs two characters, the terminating 0 is overwritten by the first one

  va_list copy;
  va_copy(copy, args);
  const int result = vsnprintf(line + prefix, available, format, copy);
  va_end(copy);
  if(result < 0) return 0;
    // error condition, most likely in the format string.

  size_t length = result;
  if(length >= available)
  {
    // does not fit, use memory from the heap. If there is none, log the part that did fit.
    char* heap_buffer = (char*)malloc(prefix + length + 2);
    if(heap_buffer != nullptr)
    {
      memcpy(heap_buffer, line, prefix);
      vsnprintf(heap_buffer + prefix, length + 1, format, args);
      line = heap_buffer;
    }
    else length = available - 1;
  }

  line[prefix + length] = '\r';
  line[prefix + length + 1] = '\n';
  const bool written = write(line, prefix + length + 2);
  if(line != stack_buffer) free(line);
  return written ? length : 0;
}

/**
 * @brief Writes a complete line to the serial console, or drops it.
 *
 * @param line The line, including the line ending
 * @param length The length of the line
 * @return true if the line was written.
 */
bool SerialLogger::write(const char* line, size_t length)
{
  if(xSemaphoreTake(_mutex, _drop_when_full ? pdMS_TO_TICKS(LOCK_WAIT_MS) : portMAX_DELAY) != pdTRUE)
  {
    _dropped++;
    return false;
  }

  char notice[64];
  size_t notice_length = 0;
  const uint32_t dropped = _dropped;
  if(dropped > 0)
  {
    notice_length = write_prefix(notice, sizeof(notice), "ERROR");
    notice_length += snprintf(notice + notice_length, sizeof(notice) - notice_length, "%lu log lines dropped\r\n", (unsigned long)dropped);
  }

  bool has_room = true;
  if(_drop_when_full)
  {
    // Ask the driver rather than Serial.availableForWrite(), which reports the space in the hardware FIFO when
    // the buffer is full. The write would then wait for the buffer after all.
    size_t space = 0;
    uart_get_tx_buffer_free_size(UART_NUM_0, &space);
    has_room = space >= length + TX_MARGIN + (notice_length > 0 ? notice_length + TX_MARGIN : 0);
  }

  if(has_room)
  {
    if(notice_length > 0)
    {
      Serial.write((const uint8_t*)notice, notice_length);
      _dropped -= dropped;
    }
    Serial.write((const uint8_t*)line, length);
  }
  else _dropped++;

  xSemaphoreGive(_mutex);
  return has_room;
}
#pragma endregion

/**
 * @brief Global instance to be used for logging
 *
 */
SerialLogger Logger;
