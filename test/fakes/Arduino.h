// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

// Stands in for the Arduino core when the firmware is built for the tests. Only has what the firmware uses.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

#ifdef _MSC_VER
#define __attribute__(x)
#endif

#include "Esp.h"
#include "HardwareSerial.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

using std::abs;
typedef uint8_t byte;
typedef uint16_t word;
typedef bool boolean;

#define IRAM_ATTR
#define PROGMEM
#define pgm_read_byte(address) (*(const uint8_t*)(address))

class __FlashStringHelper;
#define F(text) (reinterpret_cast<const __FlashStringHelper*>(text))

class String : public std::string
{
public:
  using std::string::string;
};

#define LOW 0
#define HIGH 1
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#define RISING 0x01
#define FALLING 0x02

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t level);
int digitalRead(uint8_t pin);
void delay(uint32_t ms);

#define digitalPinToInterrupt(pin) (pin)
void attachInterrupt(uint8_t pin, std::function<void(void)> handler, int mode);
void detachInterrupt(uint8_t pin);

size_t getArduinoLoopTaskStackSize();

#define MALLOC_CAP_8BIT 0
size_t heap_caps_get_largest_free_block(uint32_t caps);
