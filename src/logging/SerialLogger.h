// Copyright (c) Microsoft Corporation. All rights reserved.
// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#ifndef SERIALLOGGER_H
#define SERIALLOGGER_H

#include <Arduino.h>
#include <HardwareSerial.h>
#include <atomic>
#include <stdarg.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#ifndef SERIAL_LOGGER_BAUD_RATE
#define SERIAL_LOGGER_BAUD_RATE 115200
#endif

#ifndef SERIAL_LOGGER_TX_BUFFER_SIZE
#define SERIAL_LOGGER_TX_BUFFER_SIZE 2048
  // An emergency shutdown logs two bursts of status lines in quick succession, about 1300 bytes together with
  // the overhead of the UART driver. Both have to fit, as lines are dropped when the buffer is full.
#endif

/**
 * @brief Allows logging of messages and errors to the serial console.
 * @remarks Each line is written as a whole and under a lock, so lines from different tasks do not mix. Lines look
 * like "; 12.345 s [INFO] message", the time is the time since startup.
 * Nothing is logged before SetSpeed was called. After that, logging waits for the serial port if its buffer is
 * full, until DropWhenFull is called. From then on lines are dropped instead, so logging never holds up a task.
 * The number of dropped lines is logged as soon as there is room again.
 * Do not call from an interrupt service routine.
 */
class SerialLogger
{
public:
  /**
   * @brief Logs an information message to the serial console.
   *
   * @param message The message to log
   */
  void Info(const char* message);
  void Info(const __FlashStringHelper* message);
  void Info(const String& message);

  /**
   * @brief Logs a formatted message to the serial console. Follows printf conventions.
   *
   * @param format The format string. The compiler can only check the arguments against a plain string, not
   * against a F("...") string.
   * @param ... Argument list for the token replacement in the format string. Pass a String as str.c_str().
   * @return size_t The length of the message without time and level. 0 if nothing was logged.
   */
  size_t Info_f(const char* format, ...) __attribute__((format(printf, 2, 3)));
  size_t Info_f(const __FlashStringHelper* format, ...);

  /**
   * @brief Logs an error message to the serial console.
   *
   * @param message The message to log
   */
  void Error(const char* message);
  void Error(const __FlashStringHelper* message);
  void Error(const String& message);

  /**
   * @brief Logs a formatted error to the serial console. Follows printf conventions.
   *
   * @param format The format string. The compiler can only check the arguments against a plain string, not
   * against a F("...") string.
   * @param ... Argument list for the token replacement in the format string. Pass a String as str.c_str().
   * @return size_t The length of the message without time and level. 0 if nothing was logged.
   */
  size_t Error_f(const char* format, ...) __attribute__((format(printf, 2, 3)));
  size_t Error_f(const __FlashStringHelper* format, ...);

  /**
   * @brief Starts the serial port, or restarts it with a different transmission speed. Call this in setup(),
   * before anything is logged and before other tasks are started.
   * @param speed - the transmission speed.
   */
  void SetSpeed(uint32_t speed = SERIAL_LOGGER_BAUD_RATE);

  /**
   * @brief Sends what is still in the buffer, and from then on drops lines rather than wait when the buffer is
   * full. Call this before starting tasks that must not be held up.
   */
  void DropWhenFull();

private:
  /**
   * @brief Formats a line and writes it to the serial console.
   *
   * @param level The level of the line, "INFO" or "ERROR"
   * @param format The format string
   * @param args Argument list for the token replacement in the format string.
   * @return size_t The length of the message without time and level. 0 if nothing was logged.
   */
  size_t log(const char* level, const char* format, va_list args);

  /**
   * @brief Writes a complete line to the serial console, or drops it.
   *
   * @param line The line, including the line ending
   * @param length The length of the line
   * @return true if the line was written.
   */
  bool write(const char* line, size_t length);

  static const size_t LINE_BUFFER_SIZE = 128;   // lines up to this size do not need memory from the heap
  static const uint32_t LOCK_WAIT_MS = 5;       // max time to wait for another task that is logging
  static const size_t TX_MARGIN = 32;           // space the UART driver may lose when its buffer wraps around

  StaticSemaphore_t _mutex_buffer;
  SemaphoreHandle_t _mutex = nullptr;           // makes sure lines are written one at a time
  volatile bool _drop_when_full = false;
  std::atomic<uint32_t> _dropped{0};            // lines dropped and not reported yet
};

/**
 * @brief Global instance to be used for logging
 *
 */
extern SerialLogger Logger;

#endif // SERIALLOGGER_H
