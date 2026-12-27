// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include "lathe.h"
#include <Arduino.h>
#include "fakes/spi_panel.h"
#include "src/controller/controller.h"

// from main.cpp
extern Controller* controller;
void setup();

Lathe::Lathe(const Settings& settings)
{
  sim.reset();
  panel.clear();
  Serial.clear();

  sim.set_pin(O_SPINDLE_OFF, HIGH);         // the ESP32 pulls this one high on reset
  sim.set_pin(I_ENERGIZE, HIGH);
  sim.set_pin(I_CONTROLBOARD_DETECT, HIGH);
  sim.set_pin(I_SPINDLE_PULSE, HIGH);
  select(settings.selector);
  set_main_power(settings.main_power);
  set_emergency_stop(settings.emergency_stop);
  set_light(settings.light);
  set_backlight(settings.backlight);
  set_lube(settings.lube);

  if(settings.engine_on)
  {
    board.is_hot = true;
    sim.set_pin(I_CONTROLBOARD_DETECT, LOW);
    sim.set_pin(O_SPINDLE_OFF, LOW);        // the reset has dropped the relays under load, nothing can prevent that
  }

  sim.on_ms = [this] { update_board(); };
  sim.on_pin = [this](int pin, bool level) { check_relay(pin, level); };
  sim.on_step = [this] { update_spindle(); };
  setup();
  run_ms(500);
}

Lathe::~Lathe()
{
  sim.on_pin = nullptr;                     // switching off the controller drops the relays, that is fine
  delete controller;
  controller = nullptr;
  for(const std::string& violation : _violations) FAIL_CHECK(violation);
}

#pragma region simulated hardware
void Lathe::update_board()
{
  const bool button = sim.pin(I_ENERGIZE) == LOW;
  const bool discharging = sim.pin(O_ENGINE_DISCHARGE) == HIGH;
  const bool has_power = sim.pin(I_MAIN_POWER) == LOW && sim.pin(I_EMS) == LOW;
  _button_ms = button && !discharging ? _button_ms + 1 : 0;
  _discharge_ms = discharging ? _discharge_ms + 1 : 0;

  if(!board.is_hot && has_power && !board.is_dead && _button_ms >= board.power_up_ms) board.is_hot = true;
  else if(board.is_hot && !board.is_stuck && (!has_power || _discharge_ms >= board.discharge_ms)) board.is_hot = false;
  sim.set_pin(I_CONTROLBOARD_DETECT, !board.is_hot || board.detect_reads_cold);

  if(common_closed_ms < 0 && is_common_closed()) common_closed_ms = sim.now_ms();
}

void Lathe::update_spindle()
{
  sim.keep_sampling = spindle_rpm > 0;

  // one pulse per revolution, the magnet is in front of the sensor for 5% of it
  _spindle_position += spindle_rpm / 60e6 * (sim.now_us() - _spindle_updated_us);
  _spindle_position -= (int)_spindle_position;
  _spindle_updated_us = sim.now_us();
  if(spindle_rpm > 0) sim.set_pin(I_SPINDLE_PULSE, _spindle_position > 0.05);
}

void Lathe::check_relay(int pin, bool level)
{
  const bool is_direction = pin == O_SPINDLE_DIRECTION_SWITCH_A || pin == O_SPINDLE_DIRECTION_SWITCH_B;
  const bool is_common = pin == O_SPINDLE_OFF;
  if(!board.is_hot || (!is_direction && !is_common)) return;
  if(is_common && !level && sim.pin(I_EMS) == HIGH) return;     // an emergency stop does this on purpose
  _violations.push_back(std::string(is_common ? "Common" : "Direction") + " relay switched under load, "
    + std::to_string(sim.now_ms()) + " ms after power up");
}
#pragma endregion

#pragma region controls
void Lathe::button_down(bool with_bounce)
{
  if(with_bounce)
  {
    for(int pause : { 1, 2, 1 })
    {
      sim.set_pin(I_ENERGIZE, LOW);
      run_ms(1);
      sim.set_pin(I_ENERGIZE, HIGH);
      run_ms(pause);
    }
  }
  sim.set_pin(I_ENERGIZE, LOW);
}

void Lathe::button_up(bool with_bounce)
{
  if(with_bounce)
  {
    for(int pause : { 1, 2, 1 })
    {
      sim.set_pin(I_ENERGIZE, HIGH);
      run_ms(1);
      sim.set_pin(I_ENERGIZE, LOW);
      run_ms(pause);
    }
  }
  sim.set_pin(I_ENERGIZE, HIGH);
}

void Lathe::press_button(int ms, bool with_bounce)
{
  button_down(with_bounce);
  run_ms(ms);
  button_up(with_bounce);
}

void Lathe::select(Selector selector)
{
  sim.set_pin(I_FOR_F, selector == Selector::Forward);
  sim.set_pin(I_FOR_B, selector == Selector::Backward);
}

void Lathe::set_main_power(bool on) { sim.set_pin(I_MAIN_POWER, !on); }
void Lathe::set_emergency_stop(bool active) { sim.set_pin(I_EMS, active); }
void Lathe::set_light(bool on) { sim.set_pin(I_LIGHT, !on); }
void Lathe::set_backlight(bool on) { sim.set_pin(I_BACKLIGHT, on); }
void Lathe::set_lube(bool on) { sim.set_pin(I_LUBE, !on); }

void Lathe::start()
{
  press_button(100);
  run_ms(1000);
  REQUIRE(board.is_hot);
  REQUIRE(shows_engine(true));
}
#pragma endregion

#pragma region relays
bool Lathe::is_discharging() const { return sim.pin(O_ENGINE_DISCHARGE) == HIGH; }
bool Lathe::is_common_closed() const { return sim.pin(O_SPINDLE_OFF) == HIGH; }
bool Lathe::is_reversed() const { return sim.pin(O_SPINDLE_DIRECTION_SWITCH_A) == HIGH && sim.pin(O_SPINDLE_DIRECTION_SWITCH_B) == HIGH; }
bool Lathe::is_forward() const { return sim.pin(O_SPINDLE_DIRECTION_SWITCH_A) == LOW && sim.pin(O_SPINDLE_DIRECTION_SWITCH_B) == LOW; }
#pragma endregion

#pragma region display and log
bool Lathe::shows_engine(bool on) const
{
  // the power icon covers the top of the engine icon
  return panel.shows(on ? engine_on : engine_off, engine_x, engine_y, engine_w, engine_h, power_h);
}

bool Lathe::shows_warning() const { return panel.shows(warning_pending_engine, warning_x, warning_y, warning_w, warning_h); }
bool Lathe::shows_emergency() const { return panel.shows(ems, 0, 0, SpiPanel::WIDTH, SpiPanel::HEIGHT); }
int Lathe::shown_rpm() const { return panel.rpm(); }
bool Lathe::has_logged(const std::string& text) const { return Serial.output.find(text) != std::string::npos; }
int Lathe::count_logged(const std::string& text) const
{
  int count = 0;
  for(size_t at = Serial.output.find(text); at != std::string::npos; at = Serial.output.find(text, at + 1)) count++;
  return count;
}
void Lathe::clear_log() { Serial.clear(); }
#pragma endregion
