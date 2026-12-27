// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <doctest.h>
#include <string>
#include <vector>
#include "simulator.h"

enum class Selector { Forward, Neutral, Backward };

/**
 * @brief A lathe with the controller installed. Creating it switches on the controller and runs setup() from
 * main.cpp, deleting it switches the controller off.
 * @details The tests use the switches like an operator would, and look at the relays, the display and the log.
 * They do not know about anything inside of the firmware. Every test also fails if a relay ever switches under load.
 */
class Lathe
{
public:
  /**
   * @brief What the switches are set to when the controller is switched on
   */
  struct Settings
  {
    Selector selector = Selector::Forward;
    bool main_power = true;
    bool emergency_stop = false;
    bool light = false;
    bool backlight = false;
    bool lube = false;
    bool engine_on = false;                 // only the controller was reset, while the engine was running
  };

  /**
   * @brief The motor control board. The start/stop button is wired to it directly, so it powers up on its own. To
   * switch it off, the controller has to close the discharge relay. The emergency stop cuts its power.
   */
  struct MotorBoard
  {
    int power_up_ms = 5;                    // how long the button must be down for it to power up
    int discharge_ms = 30;                  // how long the discharge relay must be closed for it to switch off
    bool is_dead = false;                   // does not power up
    bool is_stuck = false;                  // cannot be switched off
    bool detect_reads_cold = false;         // the voltage detection does not see the voltage
    bool is_hot = false;                    // has voltage, the relays must not switch now
  };

  Lathe() : Lathe(Settings()) {}
  explicit Lathe(const Settings& settings);
  ~Lathe();
  Lathe(const Lathe&) = delete;
  Lathe& operator=(const Lathe&) = delete;

  void run_ms(uint64_t ms) { sim.run_ms(ms); }

  // the controls
  void button_down(bool with_bounce = true);
  void button_up(bool with_bounce = true);
  void press_button(int ms, bool with_bounce = true);
  void select(Selector selector);
  void set_main_power(bool on);
  void set_emergency_stop(bool active);
  void set_light(bool on);
  void set_backlight(bool on);
  void set_lube(bool on);

  /**
   * @brief Starts the engine, and checks that it is running
   */
  void start();

  // the relays
  bool is_discharging() const;
  bool is_common_closed() const;
  bool is_reversed() const;                 // both direction relays in reverse
  bool is_forward() const;                  // both direction relays in forward

  // the display
  bool shows_engine(bool on) const;
  bool shows_warning() const;
  bool shows_emergency() const;
  int shown_rpm() const;                    // -1 if there is no number

  /**
   * @brief True if the text was logged since the last clear_log()
   */
  bool has_logged(const std::string& text) const;
  int count_logged(const std::string& text) const;
  void clear_log();

  MotorBoard board;
  double spindle_rpm = 0;
  int64_t common_closed_ms = -1;            // when the common relay first closed, -1 if it did not

private:
  void update_board();
  void update_spindle();
  void check_relay(int pin, bool level);

  int _button_ms = 0;
  int _discharge_ms = 0;
  double _spindle_position = 0.5;           // 0 to 1, the magnet is at the hall sensor at 0
  uint64_t _spindle_updated_us = 0;
  std::vector<std::string> _violations;
};
