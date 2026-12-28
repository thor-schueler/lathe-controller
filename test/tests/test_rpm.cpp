// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdlib>
#include "src/controller/controller.h"
#include "support/lathe.h"

// The display only changes if the speed changes by more than MIN_RPM_DELTA, and rounds down
static const int TOLERANCE = MIN_RPM_DELTA + 1;

TEST_SUITE("rpm")
{
  TEST_CASE("a steady speed is shown correctly")
  {
    for(int rpm : { 25, 30, 40, 60, 80, 100, 119, 150, 300, 600, 1000, 1700, 2500 })
    {
      Lathe lathe;
      lathe.spindle_rpm = rpm;
      lathe.run_ms(10000);
      int lowest = 9999, highest = 0;
      for(int i = 0; i < 300; i++)
      {
        lathe.run_ms(100);
        lowest = std::min(lowest, lathe.shown_rpm());
        highest = std::max(highest, lathe.shown_rpm());
      }
      CAPTURE(rpm);
      CHECK(lowest >= rpm - TOLERANCE);             // also fails if the display ever drops to 0
      CHECK(highest <= rpm + TOLERANCE);
    }
  }

  TEST_CASE("the display returns to 0 when the spindle stops, and stays there")
  {
    for(int rpm : { 200, 1000, 2500 })
    {
      for(int spin_down_ms : { 0, 500, 1000, 2000, 4000 })
      {
        CAPTURE(rpm);
        CAPTURE(spin_down_ms);
        Lathe lathe;
        lathe.spindle_rpm = rpm;
        lathe.run_ms(5000);
        REQUIRE(std::abs(lathe.shown_rpm() - rpm) <= TOLERANCE);

        for(int ms = 0; ms < spin_down_ms; ms++)
        {
          lathe.spindle_rpm = rpm * (1.0 - (double)ms / spin_down_ms);
          lathe.run_ms(1);
        }
        lathe.spindle_rpm = 0;
        lathe.run_ms(3200);
        for(int i = 0; i < 30; i++)
        {
          REQUIRE(lathe.shown_rpm() == 0);
          lathe.run_ms(100);
        }
      }
    }
  }

  TEST_CASE("the display counts down when the spindle is braked")
  {
    for(int spin_down_ms : { 700, 1000, 1500 })
    {
      CAPTURE(spin_down_ms);
      Lathe lathe;
      lathe.spindle_rpm = 1200;
      lathe.run_ms(3000);
      int shown = lathe.shown_rpm(), last = shown, unchanged_ms = 0;
      for(int ms = 0; ms < spin_down_ms + 1500; ms++)
      {
        lathe.spindle_rpm = ms < spin_down_ms ? 1200 * (1.0 - (double)ms / spin_down_ms) : 0;
        lathe.run_ms(1);
        const int before = shown;
        shown = lathe.shown_rpm();
        unchanged_ms = shown == before ? unchanged_ms + 1 : 0;
        if(unchanged_ms != 60) continue;              // the digits are drawn one after the other, wait for all of them
        CHECK(shown <= last + TOLERANCE);
        if(shown > 0) last = shown;
      }
      CHECK(shown == 0);
      CHECK(last < 350);                              // the last speed before the 0
    }
  }

  TEST_CASE("a single missed pulse hardly changes the speed")
  {
    Lathe lathe;
    lathe.spindle_rpm = 1200;
    lathe.run_ms(3000);
    lathe.spindle_rpm = 0;                            // skips one revolution
    lathe.run_ms(50);
    lathe.spindle_rpm = 1200;
    int shown = 0, unchanged_ms = 0;
    for(int ms = 0; ms < 1000; ms++)
    {
      lathe.run_ms(1);
      const int before = shown;
      shown = lathe.shown_rpm();
      unchanged_ms = shown == before ? unchanged_ms + 1 : 0;
      if(unchanged_ms == 60) REQUIRE(shown > 1000);
    }
  }

  TEST_CASE("the speed is right again soon after a pause")
  {
    Lathe lathe;
    lathe.spindle_rpm = 600;
    lathe.run_ms(3000);
    lathe.spindle_rpm = 0;
    lathe.run_ms(2000);
    CHECK(lathe.shown_rpm() == 0);
    lathe.spindle_rpm = 600;
    lathe.run_ms(500);
    for(int i = 0; i < 20; i++)
    {
      REQUIRE(std::abs(lathe.shown_rpm() - 600) <= TOLERANCE);
      lathe.run_ms(100);
    }
  }

  TEST_CASE("the speed is still right after the controller was on for a long time")
  {
    // 32 bit counters of microseconds overflow after 71 minutes, those of milliseconds after 49 days
    for(uint64_t minutes : { 70, 71, 7 * 24 * 60, 60 * 24 * 60 })
    {
      CAPTURE(minutes);
      Lathe lathe;
      sim.set_time_us(minutes * 60 * 1000000);
      lathe.spindle_rpm = 600;
      lathe.run_ms(3000);
      for(int i = 0; i < 1200; i++)
      {
        REQUIRE(std::abs(lathe.shown_rpm() - 600) <= TOLERANCE);
        lathe.run_ms(100);
      }
    }
  }

  TEST_CASE("the controls work without the timer" * doctest::skip(!USE_POLLING_FOR_RPM))
  {
    sim.fail_timer = true;
    {
      Lathe lathe;
      sim.fail_timer = false;
      CHECK(lathe.has_logged("The RPM sample timer could not be started"));
      lathe.start();
      lathe.spindle_rpm = 600;
      lathe.run_ms(3000);
      CHECK(lathe.shown_rpm() == 0);
      lathe.press_button(100);
      lathe.run_ms(1000);
      CHECK_FALSE(lathe.board.is_hot);
    }
    Lathe lathe;
    lathe.spindle_rpm = 600;
    lathe.run_ms(3000);
    CHECK(std::abs(lathe.shown_rpm() - 600) <= TOLERANCE);
  }

  TEST_CASE("a pulse that bounces is counted once, also after a long time")
  {
    for(uint64_t minutes : { 0, 70, 71, 72, 7 * 24 * 60 })
    {
      CAPTURE(minutes);
      Lathe lathe;
      if(minutes > 0) sim.set_time_us(minutes * 60 * 1000000);
      sim.keep_sampling = true;
      for(int i = 0; i < 1200; i++)                   // 600 RPM for 2 minutes
      {
        for(int us : { 3, 2 })
        {
          sim.set_pin(I_SPINDLE_PULSE, LOW);
          sim.run_us(us);
          sim.set_pin(I_SPINDLE_PULSE, HIGH);
          sim.run_us(us);
        }
        sim.set_pin(I_SPINDLE_PULSE, LOW);
        sim.run_us(4990);
        sim.set_pin(I_SPINDLE_PULSE, HIGH);
        sim.run_us(95000);
        if(i > 20) REQUIRE(std::abs(lathe.shown_rpm() - 600) <= TOLERANCE);
      }
    }
  }

  // The interrupt mode only ignores pulses that follow each other within HALL_DEBOUNCE_DELAY_US
  TEST_CASE("short spikes on the sensor are not counted" * doctest::skip(!USE_POLLING_FOR_RPM))
  {
    Lathe lathe;
    for(int i = 0; i < 1000; i++)
    {
      sim.set_pin(I_SPINDLE_PULSE, LOW);
      sim.run_us(50);
      sim.set_pin(I_SPINDLE_PULSE, HIGH);
      sim.run_us(1950);
    }
    CHECK(lathe.shown_rpm() == 0);
  }
}
