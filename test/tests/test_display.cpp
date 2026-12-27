// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include <Arduino.h>
#include <vector>
#include "fakes/spi_panel.h"
#include "src/controller_display/controller_display.h"
#include "support/lathe.h"

static bool shows_direction(bool forward, bool neutral, bool backward)
{
  return panel.shows(forward ? forward_on : forward_off, forward_x, forward_y, forward_w, forward_h)
    && panel.shows(neutral ? neutral_on : neutral_off, neutral_x, neutral_y, neutral_w, neutral_h)
    && panel.shows(backward ? backward_on : backward_off, backward_x, backward_y, backward_w, backward_h);
}

static bool shows_power(bool on) { return panel.shows(on ? power_on : power_off, power_x, power_y, power_w, power_h); }
static bool shows_light(bool on) { return panel.shows(on ? light_on : light_off, light_x, light_y, light_w, light_h); }
static bool shows_backlight(bool on) { return panel.shows(on ? backlight_on : backlight_off, backlight_x, backlight_y, backlight_w, backlight_h); }
static bool shows_lube(bool on) { return panel.shows(on ? lube_on : lube_off, lube_x, lube_y, lube_w, lube_h); }

TEST_SUITE("display")
{
  TEST_CASE("the icons follow the switches")
  {
    Lathe lathe;
    CHECK(shows_power(true));
    CHECK(shows_light(false));
    CHECK(shows_backlight(false));
    CHECK(shows_lube(false));
    CHECK(shows_direction(true, false, false));
    CHECK(lathe.shows_engine(false));
    CHECK(lathe.shown_rpm() == 0);

    for(bool on : { true, false })
    {
      CAPTURE(on);
      lathe.set_light(on);
      lathe.run_ms(300);
      CHECK(shows_light(on));
      lathe.set_backlight(on);
      lathe.run_ms(300);
      CHECK(shows_backlight(on));
      lathe.set_lube(on);
      lathe.run_ms(300);
      CHECK(shows_lube(on));
      lathe.set_main_power(!on);
      lathe.run_ms(300);
      CHECK(shows_power(!on));
    }

    lathe.select(Selector::Neutral);
    lathe.run_ms(300);
    CHECK(shows_direction(false, true, false));
    lathe.select(Selector::Backward);
    lathe.run_ms(300);
    CHECK(shows_direction(false, false, true));
  }

  TEST_CASE("a change while something else is drawn is not lost")
  {
    // the board loses its voltage at any time while the change of the main power is drawn
    for(int delay_ms = 0; delay_ms <= 250; delay_ms += 3)
    {
      CAPTURE(delay_ms);
      Lathe lathe;
      lathe.start();
      lathe.board.is_stuck = true;
      lathe.set_main_power(false);
      lathe.run_ms(delay_ms);
      lathe.board.is_hot = false;
      lathe.run_ms(1000);
      CHECK(shows_power(false));
      CHECK(lathe.shows_engine(false));
    }
  }

  TEST_CASE("everything is shown again after an emergency stop")
  {
    Lathe lathe;
    lathe.set_light(true);
    lathe.set_lube(true);
    lathe.spindle_rpm = 300;                        // turned by hand, as the engine cannot run in this test
    lathe.run_ms(5000);
    const std::vector<uint16_t> before = panel.pixels();

    lathe.set_emergency_stop(true);
    lathe.run_ms(2000);
    CHECK(lathe.shows_emergency());
    lathe.set_emergency_stop(false);
    lathe.run_ms(1000);
    const bool is_same = panel.pixels() == before;
    CHECK(is_same);
  }

  TEST_CASE("the emergency screen is drawn once per emergency stop")
  {
    Lathe lathe;
    for(int i = 0; i < 2; i++)
    {
      CAPTURE(i);
      const uint64_t before = panel.written_pixels();
      lathe.set_emergency_stop(true);
      lathe.run_ms(5000);
      CHECK(lathe.shows_emergency());
      CHECK(panel.written_pixels() - before == SpiPanel::WIDTH * SpiPanel::HEIGHT);
      lathe.set_emergency_stop(false);
      lathe.run_ms(1000);
      CHECK_FALSE(lathe.shows_emergency());
    }
  }

  TEST_CASE("every image has the size of the area it is drawn to")
  {
    Lathe lathe;
    for(Selector selector : { Selector::Neutral, Selector::Backward, Selector::Forward })
    {
      lathe.select(selector);
      lathe.run_ms(300);
    }
    for(double rpm : { 300, 1250, 2600 })
    {
      lathe.spindle_rpm = rpm;
      lathe.run_ms(1000);
    }
    lathe.set_emergency_stop(true);
    lathe.run_ms(300);
    lathe.set_emergency_stop(false);
    lathe.run_ms(300);
    CHECK(panel.wrong_sizes() == 0);
  }

  TEST_CASE("switches that change during an emergency stop are shown afterwards")
  {
    Lathe lathe;
    lathe.set_emergency_stop(true);
    lathe.run_ms(1000);
    lathe.set_light(true);
    lathe.set_backlight(true);
    lathe.set_lube(true);
    lathe.select(Selector::Backward);
    lathe.run_ms(1000);
    CHECK(lathe.shows_emergency());
    lathe.set_emergency_stop(false);
    lathe.run_ms(1000);
    CHECK(shows_light(true));
    CHECK(shows_backlight(true));
    CHECK(shows_lube(true));
    CHECK(shows_direction(false, false, true));
  }

  TEST_CASE("the rpm and the speed bar are redrawn after an emergency stop, whatever the speed was")
  {
    sim.reset();
    const auto draw = [](Controller_Display& display, unsigned int rpm)
    {
      display.write_rpm(rpm);
      display.update_scale(rpm);
    };

    for(unsigned int before : { 0, 7, 500, 1234, 2600 })
    {
      for(unsigned int after : { 0, 7, 500, 1234, 2600 })
      {
        CAPTURE(before);
        CAPTURE(after);
        Controller_Display fresh;
        fresh.init();
        fresh.update_background();
        draw(fresh, after);
        const std::vector<uint16_t> expected = panel.pixels();
        REQUIRE(panel.rpm() == (int)after);

        Controller_Display display;
        display.init();
        display.update_background();
        draw(display, before);
        display.write_emergency();
        display.update_background();
        draw(display, after);
        const bool is_same = panel.pixels() == expected;
        CHECK(is_same);
      }
    }
  }

  TEST_CASE("changing the rpm leaves nothing behind")
  {
    sim.reset();
    Controller_Display display;
    display.init();
    display.update_background();
    for(unsigned int rpm : { 0, 9, 10, 99, 100, 111, 999, 1000, 2500, 888, 1111, 47, 3, 0 })
    {
      CAPTURE(rpm);
      display.write_rpm(rpm);
      CHECK(panel.rpm() == (int)rpm);
    }
  }
}
