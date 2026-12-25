// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include <Arduino.h>
#include <algorithm>
#include <atomic>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <doctest.h>
#include "src/logging/SerialLogger.h"
#include "support/simulator.h"

/**
 * @brief Returns what was sent to the serial port since the last call
 */
static std::string sent()
{
  std::string output = Serial.output;
  Serial.clear();
  return output;
}

/**
 * @brief A logger that has just been started, 12.345 seconds after the controller was switched on
 */
struct StartedLogger : SerialLogger
{
  StartedLogger()
  {
    sim.reset();
    sim.set_time_us(12345678);
    Serial.end();
    Serial.clear();
    Serial.tx_buffer_free = SIZE_MAX;
    SetSpeed();
  }
  ~StartedLogger() { Serial.tx_buffer_free = SIZE_MAX; }
};

TEST_SUITE("logger")
{
  TEST_CASE("nothing is logged before the serial port was started")
  {
    Serial.clear();
    SerialLogger logger;
    logger.Info("too early");
    CHECK(logger.Info_f("too early") == 0);
    CHECK(sent() == "");
  }

  TEST_CASE("the serial buffer is also enlarged when the speed is changed")
  {
    StartedLogger logger;
    CHECK(Serial.tx_buffer_size == SERIAL_LOGGER_TX_BUFFER_SIZE);
    Serial.tx_buffer_size = 0;
    logger.SetSpeed(9600);
    CHECK(Serial.tx_buffer_size == SERIAL_LOGGER_TX_BUFFER_SIZE);
  }

  TEST_CASE("a line has the time, the level and the message")
  {
    StartedLogger logger;
    logger.Info("hi");
    CHECK(Serial.writes == 1);                      // each write takes extra space in the buffer of the driver
    CHECK(sent() == "; 12.345 s [INFO] hi\r\n");
    logger.Error("oh no");
    CHECK(sent() == "; 12.345 s [ERROR] oh no\r\n");
    logger.Info(String("a string"));
    CHECK(sent() == "; 12.345 s [INFO] a string\r\n");
    logger.Info(F(""));
    CHECK(sent() == "; 12.345 s [INFO] \r\n");
    logger.Info(static_cast<const char*>(nullptr));
    CHECK(sent() == "; 12.345 s [INFO] \r\n");
    CHECK(logger.Error_f(F("%s %d"), "ab", 42) == 5);
    CHECK(sent() == "; 12.345 s [ERROR] ab 42\r\n");

    sim.set_time_us(4000000000ull * 1000);          // 46 days
    logger.Info("late");
    CHECK(sent() == "; 4000000.000 s [INFO] late\r\n");
  }

  TEST_CASE("percent signs in a message are not a format")
  {
    StartedLogger logger;
    logger.Info("100% fine %s");
    CHECK(sent() == "; 12.345 s [INFO] 100% fine %s\r\n");
  }

  TEST_CASE("lines of any length are complete")
  {
    StartedLogger logger;
    for(size_t length = 0; length < 700; length++)
    {
      CAPTURE(length);
      const std::string message(length, 'q');
      REQUIRE(logger.Info_f("%s", message.c_str()) == length);
      REQUIRE(sent() == "; 12.345 s [INFO] " + message + "\r\n");
    }
  }

  TEST_CASE("lines are only dropped after DropWhenFull, and are counted")
  {
    StartedLogger logger;
    Serial.tx_buffer_free = 0;
    logger.Info("waits");                           // the real serial port waits for room here
    CHECK(sent() == "; 12.345 s [INFO] waits\r\n");

    logger.DropWhenFull();
    CHECK(logger.Info_f("a") == 0);
    logger.Info("b");
    CHECK(sent() == "");

    Serial.tx_buffer_free = 60;                     // enough for the line, but not for the count as well
    logger.Info("c");
    CHECK(sent() == "");

    Serial.tx_buffer_free = 500;
    logger.Info("d");
    CHECK(sent() == "; 12.345 s [ERROR] 3 log lines dropped\r\n; 12.345 s [INFO] d\r\n");
    logger.Info("e");
    CHECK(sent() == "; 12.345 s [INFO] e\r\n");
  }

  TEST_CASE("lines from several tasks do not mix, and none is lost without being counted")
  {
    static const int TASKS = 4, LINES = 5000;
    StartedLogger logger;
    logger.DropWhenFull();

    std::vector<std::thread> tasks;
    for(int task = 0; task < TASKS; task++)
    {
      tasks.emplace_back([&logger, task]
      {
        const std::string padding(150, 'z');
        for(int i = 0; i < LINES; i++) logger.Info_f("task %d line %d %s", task, i, i % 7 ? "" : padding.c_str());
      });
    }
    std::thread serial_port([]
    {
      for(int i = 0; i < 2000; i++)
      {
        Serial.tx_buffer_free = i % 2 ? 0 : SIZE_MAX;
        std::this_thread::yield();
      }
      Serial.tx_buffer_free = SIZE_MAX;
    });
    for(std::thread& task : tasks) task.join();
    serial_port.join();
    logger.Info("end");                             // reports the last dropped lines

    std::istringstream output(sent());
    std::string line;
    int last[TASKS];
    std::fill(last, last + TASKS, -1);
    int written = 0, dropped = 0;
    while(std::getline(output, line))
    {
      CAPTURE(line);
      int task = 0, number = 0;
      if(sscanf(line.c_str(), "; 12.345 s [INFO] task %d line %d", &task, &number) == 2)
      {
        REQUIRE(task >= 0);
        REQUIRE(task < TASKS);
        const std::string padding(number % 7 ? 0 : 150, 'z');
        REQUIRE(line == "; 12.345 s [INFO] task " + std::to_string(task) + " line " + std::to_string(number) + " " + padding + "\r");
        REQUIRE(number > last[task]);
        last[task] = number;
        written++;
      }
      else if(sscanf(line.c_str(), "; 12.345 s [ERROR] %d log lines dropped", &number) == 1) dropped += number;
      else REQUIRE(line == "; 12.345 s [INFO] end\r");
    }
    CHECK(written + dropped == TASKS * LINES);
  }
}
