// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include "support/lathe.h"

TEST_SUITE("start and stop")
{
  TEST_CASE("the button starts and stops the engine, however long it is pressed")
  {
    for(int power_up_ms : { 1, 5, 30, 60, 200 })
    {
      Lathe lathe;
      lathe.board.power_up_ms = power_up_ms;
      for(int ms = 30; ms <= 1500; ms += 7)         // 7 so the press begins and ends at any time between two samples
      {
        if(ms < power_up_ms + 20) continue;         // the board itself would not notice this one
        CAPTURE(power_up_ms);
        CAPTURE(ms);

        lathe.press_button(ms);
        lathe.run_ms(400);
        REQUIRE(lathe.board.is_hot);
        REQUIRE(lathe.shows_engine(true));
        REQUIRE_FALSE(lathe.is_discharging());

        lathe.press_button(ms);
        lathe.run_ms(400);
        REQUIRE_FALSE(lathe.board.is_hot);
        REQUIRE(lathe.shows_engine(false));
        REQUIRE_FALSE(lathe.is_discharging());
      }
    }
  }

  TEST_CASE("quick presses in a row each start or stop the engine")
  {
    Lathe lathe;
    for(int i = 0; i < 20; i++)
    {
      CAPTURE(i);
      lathe.press_button(60);
      lathe.run_ms(330);
      CHECK(lathe.board.is_hot == (i % 2 == 0));
    }
  }

  TEST_CASE("a stop press keeps discharging until the button is released")
  {
    Lathe lathe;
    lathe.start();
    lathe.button_down();
    lathe.run_ms(3000);
    CHECK_FALSE(lathe.board.is_hot);
    CHECK(lathe.is_discharging());                  // otherwise the button would power up the board again

    lathe.button_up();
    lathe.run_ms(500);
    CHECK_FALSE(lathe.board.is_hot);
    CHECK_FALSE(lathe.is_discharging());
  }

  TEST_CASE("electrical noise on the button does not stop the engine")
  {
    Lathe lathe;
    lathe.start();
    for(int i = 0; i < 200; i++)
    {
      lathe.press_button(12, false);
      lathe.run_ms(8);
      REQUIRE_FALSE(lathe.is_discharging());
    }
    CHECK(lathe.board.is_hot);
  }

  TEST_CASE("a second press right after the start is ignored")
  {
    Lathe lathe;
    lathe.press_button(40);
    lathe.run_ms(80);
    lathe.press_button(40);
    lathe.run_ms(1000);
    CHECK(lathe.board.is_hot);
    CHECK(lathe.has_logged("Start/stop button ignored"));
  }

  TEST_CASE("the engine does not start while the main power is off")
  {
    Lathe lathe;
    lathe.set_main_power(false);
    lathe.run_ms(500);
    lathe.press_button(100);
    lathe.run_ms(1000);
    CHECK(lathe.has_logged("Start/stop button ignored"));
    CHECK_FALSE(lathe.has_logged("Start requested"));
    CHECK_FALSE(lathe.is_discharging());
  }

  TEST_CASE("a start that takes too long is given up after 10 seconds")
  {
    Lathe lathe;
    lathe.board.is_dead = true;
    lathe.press_button(100);
    lathe.run_ms(9500);
    CHECK(lathe.has_logged("Start requested"));
    CHECK_FALSE(lathe.has_logged("[ERROR]"));
    lathe.run_ms(1000);
    CHECK(lathe.has_logged("Engine was not energized after waiting for 10sec"));

    lathe.board.is_dead = false;
    lathe.start();                                  // still works afterwards
  }

  TEST_CASE("a stop that takes too long is given up after 10 seconds")
  {
    Lathe lathe;
    lathe.start();
    lathe.board.is_stuck = true;
    lathe.press_button(100);
    lathe.run_ms(9500);
    CHECK(lathe.is_discharging());
    lathe.run_ms(1000);
    CHECK_FALSE(lathe.is_discharging());
    CHECK(lathe.has_logged("Engine was not de-energized after waiting for 10sec"));
    CHECK(lathe.shows_engine(true));                // as it is still hot
  }

  TEST_CASE("an overload trip is noticed")
  {
    Lathe lathe;
    lathe.start();
    lathe.board.is_hot = false;
    lathe.run_ms(500);
    CHECK(lathe.shows_engine(false));
    CHECK_FALSE(lathe.is_discharging());
    CHECK(lathe.has_logged("Engine lost power without a stop request"));
    lathe.start();
  }
}
