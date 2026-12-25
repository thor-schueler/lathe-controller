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

  TEST_CASE("short spikes on the sensor are not counted")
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
