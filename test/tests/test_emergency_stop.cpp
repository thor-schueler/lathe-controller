// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include "support/lathe.h"

TEST_SUITE("emergency stop")
{
  TEST_CASE("the engine is discharged at once, and the common relay opens a second later")
  {
    Lathe lathe;
    lathe.start();
    lathe.set_emergency_stop(true);
    lathe.run_ms(30);
    CHECK(lathe.is_discharging());
    CHECK(lathe.is_common_closed());
    lathe.run_ms(900);
    CHECK(lathe.is_common_closed());
    CHECK(lathe.shows_emergency());
    lathe.run_ms(200);
    CHECK_FALSE(lathe.is_common_closed());
    CHECK(lathe.is_discharging());
  }

  TEST_CASE("the status is logged once, when all relays have switched")
  {
    Lathe lathe;
    lathe.start();
    lathe.clear_log();
    lathe.set_emergency_stop(true);
    lathe.run_ms(3000);
    CHECK(lathe.count_logged("Status:") == 1);
    CHECK(lathe.has_logged("Engine power: Cold"));
    CHECK(lathe.has_logged("Direction Relay Common: Off"));
  }

  TEST_CASE("it also works while waiting for the engine to start")
  {
    Lathe lathe;
    lathe.board.is_dead = true;
    lathe.press_button(300);
    lathe.run_ms(1000);
    REQUIRE_FALSE(lathe.is_discharging());
    lathe.set_emergency_stop(true);
    lathe.run_ms(30);
    CHECK(lathe.is_discharging());
  }

  TEST_CASE("it also works while waiting for the engine to stop")
  {
    Lathe lathe;
    lathe.start();
    lathe.board.is_stuck = true;
    lathe.press_button(300);
    lathe.run_ms(1000);
    lathe.set_emergency_stop(true);
    lathe.run_ms(1100);
    CHECK_FALSE(lathe.is_common_closed());
    lathe.run_ms(15000);
    CHECK(lathe.is_discharging());                  // does not time out
  }

  TEST_CASE("the engine stays off after the release, and can be started again")
  {
    Lathe lathe;
    lathe.start();
    lathe.set_emergency_stop(true);
    lathe.run_ms(3000);
    lathe.press_button(100);                        // does nothing
    lathe.run_ms(500);
    lathe.clear_log();
    lathe.set_emergency_stop(false);
    lathe.run_ms(1000);
    CHECK_FALSE(lathe.board.is_hot);
    CHECK_FALSE(lathe.is_discharging());
    CHECK(lathe.is_common_closed());
    CHECK_FALSE(lathe.shows_emergency());
    CHECK(lathe.shows_engine(false));
    CHECK_FALSE(lathe.has_logged("Start requested"));
    lathe.start();
  }

  TEST_CASE("an engine that is still hot after the release is discharged")
  {
    Lathe lathe;
    lathe.start();
    lathe.board.is_stuck = true;
    lathe.set_emergency_stop(true);
    lathe.run_ms(3000);
    lathe.set_emergency_stop(false);
    lathe.run_ms(2000);
    CHECK(lathe.is_discharging());
    lathe.board.is_stuck = false;
    lathe.run_ms(1000);
    CHECK_FALSE(lathe.board.is_hot);
    CHECK_FALSE(lathe.is_discharging());
    CHECK(lathe.is_common_closed());
  }

  TEST_CASE("it is noticed when the controller is switched on")
  {
    Lathe::Settings settings;
    settings.emergency_stop = true;
    Lathe lathe(settings);
    CHECK(lathe.is_discharging());
    CHECK(lathe.shows_emergency());
    lathe.run_ms(3000);
    CHECK(lathe.common_closed_ms == -1);

    lathe.set_emergency_stop(false);
    lathe.run_ms(1000);
    CHECK_FALSE(lathe.shows_emergency());
    lathe.start();
  }

  TEST_CASE("electrical noise does not trigger it")
  {
    Lathe lathe;
    lathe.start();
    lathe.board.is_stuck = true;                    // so the noise does not stop the simulated board
    for(int i = 0; i < 100; i++)
    {
      lathe.set_emergency_stop(true);
      lathe.run_ms(12);
      lathe.set_emergency_stop(false);
      lathe.run_ms(12);
      REQUIRE_FALSE(lathe.is_discharging());
    }
    CHECK_FALSE(lathe.shows_emergency());
  }
}
