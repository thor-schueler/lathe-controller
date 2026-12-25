// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief Simulated ILI9341 display. Understands the commands to select an area and to write pixels to it, and
 * keeps the picture. Colors, rotation and SPI timing are not simulated.
 */
class SpiPanel
{
public:
  static const int WIDTH = 240;
  static const int HEIGHT = 320;

  /**
   * @brief Blanks the display. The selected area is kept, as the display code remembers it as well.
   */
  void clear();

  /**
   * @brief Receives a byte from the SPI bus
   */
  void receive(uint8_t data);

  /**
   * @brief The color of a pixel, in the 565 format
   */
  uint16_t pixel(int x, int y) const { return _pixels[y * WIDTH + x]; }

  /**
   * @brief The whole picture, to compare it to another one
   */
  const std::vector<uint16_t>& pixels() const { return _pixels; }

  /**
   * @brief True if the display shows the image at the given place.
   * @param image - image with two bytes per pixel, as used by the firmware
   * @param first_row - rows of the image above this one are not compared
   */
  bool shows(const unsigned char* image, int x, int y, int w, int h, int first_row = 0) const;

  /**
   * @brief How many pixels were written since the last clear(), to notice needless drawing
   */
  uint64_t written_pixels() const { return _written_pixels; }

  /**
   * @brief How many images since the last clear() did not have the size of the area they were drawn to
   */
  int wrong_sizes() const { return _wrong_sizes; }

  /**
   * @brief Reads the RPM from the digits on the display.
   * @returns The number, or -1 if there is anything else than a number.
   */
  int rpm() const;

private:
  std::vector<uint16_t> _pixels = std::vector<uint16_t>(WIDTH * HEIGHT);
  uint8_t _command = 0;
  uint8_t _args[4] = {0, 0, 0, 0};
  int _arg_count = 0;
  int _x1 = 0, _x2 = WIDTH - 1, _y1 = 0, _y2 = HEIGHT - 1;    // selected area
  int _area_pixels = 0;                                       // written to the selected area
  uint64_t _written_pixels = 0;
  int _wrong_sizes = 0;
  int _x = 0, _y = 0;                                         // next pixel
};
extern SpiPanel panel;
