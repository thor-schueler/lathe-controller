// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include <Arduino.h>
#include <SPI.h>
#include "spi_panel.h"
#include "src/controller_display/controller_display.h"
#include "src/display_spi/lcd_spi_registers.h"
#include "src/display_spi/mcu_spi_magic.h"

SpiPanel panel;

void SpiPanel::clear()
{
  _pixels.assign(WIDTH * HEIGHT, 0);
  _area_pixels = 0;
  _written_pixels = 0;
  _wrong_sizes = 0;
}

void SpiPanel::receive(uint8_t data)
{
  if(digitalRead(CS) == HIGH) return;       // not for the display

  if(digitalRead(RS) == LOW)
  {
    if(_area_pixels > 0 && _area_pixels != (_x2 - _x1 + 1) * (_y2 - _y1 + 1)) _wrong_sizes++;
    _area_pixels = 0;
    _command = data;
    _arg_count = 0;
    _x = _x1;
    _y = _y1;
    return;
  }

  _args[_arg_count++ % 4] = data;
  if(_command == ILI9341_CASET && _arg_count == 4)
  {
    _x1 = _args[0] << 8 | _args[1];
    _x2 = _args[2] << 8 | _args[3];
  }
  else if(_command == ILI9341_PASET && _arg_count == 4)
  {
    _y1 = _args[0] << 8 | _args[1];
    _y2 = _args[2] << 8 | _args[3];
  }
  else if(_command == ILI9341_RAMWR && _arg_count == 2)
  {
    _arg_count = 0;
    _area_pixels++;
    _written_pixels++;
    if(_x < WIDTH && _y < HEIGHT) _pixels[_y * WIDTH + _x] = _args[0] << 8 | _args[1];
    if(++_x > _x2)
    {
      _x = _x1;
      if(++_y > _y2) _y = _y1;
    }
  }
}

bool SpiPanel::shows(const unsigned char* image, int x, int y, int w, int h, int first_row) const
{
  for(int row = first_row; row < h; row++)
  {
    for(int col = 0; col < w; col++)
    {
      const unsigned char* color = image + (row * w + col) * 2;
      if(pixel(x + col, y + row) != (color[0] << 8 | color[1])) return false;
    }
  }
  return true;
}

int SpiPanel::rpm() const
{
  const int right = 220, top = 48;          // rpm_x and rpm_y in controller_display.cpp
  int x = right, value = 0, factor = 1;
  bool at_end = false;
  for(int i = 0; i < 4; i++)
  {
    int digit = 0;
    while(digit < 10 && !shows(digits[digit], x - digit_width[digit], top, digit_width[digit], digit_h)) digit++;
    if(digit < 10)
    {
      if(at_end) return -1;                 // a digit to the left of a blank
      value += digit * factor;
      factor *= 10;
      x -= digit_width[digit];
      continue;
    }

    // not a digit, so it has to be blank
    at_end = true;
    x -= digit_width[0];
    for(int row = 0; row < (int)digit_h; row++)
      for(int col = 0; col < (int)digit_width[0]; col++)
        if(pixel(x + col, top + row) != 0) return -1;
  }
  return factor > 1 ? value : -1;
}

// Sending takes time, during which the other tasks run. So the tests notice if an input that changes while something
// is drawn gets lost.
static void send(uint8_t data)
{
  static const int BYTES_PER_MS = SPI_BUS_FREQUENCY / 8 / 1000;
  static int sent = 0;
  panel.receive(data);
  if(++sent < BYTES_PER_MS) return;
  sent = 0;
  delay(1);
}

void SPIClass::write(uint8_t data)
{
  send(data);
}

void SPIClass::write16(uint16_t data)
{
  send(data >> 8);
  send(data & 0xff);
}

void SPIClass::transferBytes(const uint8_t* data, uint8_t*, uint32_t size)
{
  for(uint32_t i = 0; i < size; i++) send(data[i]);
}
