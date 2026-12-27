// Copyright (c) theRealThor. All rights reserved.
// SPDX-License-Identifier: MIT

/*
 * This is the firmware for the HF 7x10 mini lathe controller with TFT display. See README.md for the hardware,
 * the pin assignments and how to build it.
 */

#define HIGH_WATER_MARK_LOOP_SKIP 120
#define BAUD_RATE 115200

#include "Arduino.h"
#include "Esp.h"
#include <SPI.h>

// C99 libraries
#include <cstdlib>
#include <string.h>
#include <time.h>

#include "version.h"
#include "src/logging/SerialLogger.h"
#include "src/controller/controller.h"

#ifdef SET_LOOP_TASK_STACK_SIZE
SET_LOOP_TASK_STACK_SIZE(16384);
  //
  // This will only work with ESP-Arduino 2.0.7 or higher. 
  //
#endif

Controller *controller = NULL;

/**
 * @brief Switches off all relays, starts the serial log and creates the controller. The controller initializes the
 * display, the inputs and the RPM timer, and starts the tasks that do the actual work.
 */
void setup()
{
  Controller::init_outputs();  // must be first, GPIO5 (spindle common relay) is pulled high on reset

  //
  // Start the serial log. Nothing is logged before this.
  //
  Logger.SetSpeed(BAUD_RATE);

  Logger.Info_f(F("Copyright 2025, Thor Schueler, Firmware Version: %d.%d.%d.%d+%s"), FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH, (int)FW_BUILD_NUMBER, FW_BUILD_COMMIT);
  Logger.Info_f(F("Loop task stack size: %i"), getArduinoLoopTaskStackSize());
  Logger.Info_f(F("Loop task stack high water mark: %i"), uxTaskGetStackHighWaterMark(NULL));
  Logger.Info_f(F("Total heap: %d"), ESP.getHeapSize()); 
  Logger.Info_f(F("Free heap: %d"), ESP.getFreeHeap()); 
  Logger.Info_f(F("Total PSRAM: %d"), ESP.getPsramSize()); 
  Logger.Info_f(F("Free PSRAM: %d"), ESP.getFreePsram());
  Logger.Info(F(""));
  Logger.Info(F(""));
  

  controller = new Controller();
  Logger.Info(F("Init done"));
  Logger.Info_f(F("Free heap: %d"), ESP.getFreeHeap()); 
  Logger.Info(F(""));
}

/**
 * @brief Main loop. There is nothing to do here, everything runs in the tasks started by the controller.
 */
void loop()
{
  vTaskDelay(1000);
}
