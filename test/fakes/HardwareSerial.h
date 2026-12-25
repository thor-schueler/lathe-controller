// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

/**
 * @brief Keeps everything that is written to the serial port, so the tests can look at it.
 */
class HardwareSerial
{
public:
  explicit operator bool() const { return _started; }
  void begin(unsigned long speed);
  void end();
  void flush() {}
  size_t setTxBufferSize(size_t size);
  size_t write(const uint8_t* data, size_t size);

  // for the tests
  std::string output;                       // everything written since the last clear()
  int writes = 0;                           // number of calls to write()
  size_t tx_buffer_size = 0;
  std::atomic<size_t> tx_buffer_free{SIZE_MAX};
  void clear() { output.clear(); writes = 0; }

private:
  bool _started = false;
};
extern HardwareSerial Serial;
