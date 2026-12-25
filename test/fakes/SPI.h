// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <cstddef>
#include <cstdint>

#define HSPI 2
#define MSBFIRST 1
#define SPI_MODE0 0

class SPISettings
{
public:
  SPISettings() {}
  SPISettings(uint32_t, uint8_t, uint8_t) {}
};

/**
 * @brief Passes everything that is sent to the simulated display, see spi_panel.h
 */
class SPIClass
{
public:
  explicit SPIClass(uint8_t) {}
  void begin(int8_t, int8_t, int8_t, int8_t) {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  void write(uint8_t data);
  void write16(uint16_t data);
  void transferBytes(const uint8_t* data, uint8_t* out, uint32_t size);
};
