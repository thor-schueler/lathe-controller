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
        lathe.run_ms(700);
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
      lathe.run_ms(700);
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
    lathe.run_ms(700);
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

  TEST_CASE("a double tap always ends with the engine off")
  {
    for(bool is_on : { false, true })
    {
      for(int discharge_ms : { 5, 30, 400 })
      {
        for(int press_ms : { 30, 60, 100 })
        {
          for(int pause_ms = 60; pause_ms <= 400; pause_ms += 31)
          {
            CAPTURE(is_on);
            CAPTURE(discharge_ms);
            CAPTURE(press_ms);
            CAPTURE(pause_ms);
            Lathe lathe;
            lathe.board.discharge_ms = discharge_ms;
            if(is_on) lathe.start();
            lathe.press_button(press_ms);
            lathe.run_ms(pause_ms);
            lathe.press_button(press_ms);
            lathe.run_ms(1500);
            REQUIRE_FALSE(lathe.board.is_hot);
            REQUIRE(lathe.shows_engine(false));
            REQUIRE_FALSE(lathe.is_discharging());
            REQUIRE_FALSE(lathe.has_logged("[ERROR]"));
          }
        }
      }
    }
  }

  TEST_CASE("a board that is slow to power up is also off after a double tap")
  {
    for(int power_up_ms : { 1, 20, 50 })
    {
      for(int pause_ms = 60; pause_ms <= 400; pause_ms += 31)
      {
        CAPTURE(power_up_ms);
        CAPTURE(pause_ms);
        Lathe lathe;
        lathe.board.power_up_ms = power_up_ms;
        lathe.press_button(80);
        lathe.run_ms(pause_ms);
        lathe.press_button(80);
        lathe.run_ms(1500);
        REQUIRE_FALSE(lathe.board.is_hot);
      }
    }
  }

  TEST_CASE("the engine can be started again shortly after a stop")
  {
    Lathe lathe;
    lathe.start();
    lathe.press_button(100);
    lathe.run_ms(700);
    lathe.start();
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

  TEST_CASE("a board that takes long to discharge is stopped by one press, and by several")
  {
    // about 0.4 s was seen on the lathe with the motor disconnected
    for(int presses : { 1, 2, 5 })
    {
      CAPTURE(presses);
      Lathe lathe;
      lathe.board.discharge_ms = 400;
      lathe.start();
      lathe.clear_log();
      for(int i = 0; i < presses; i++)
      {
        lathe.press_button(40);
        lathe.run_ms(20);
      }
      lathe.run_ms(1000);
      CHECK_FALSE(lathe.board.is_hot);
      CHECK_FALSE(lathe.is_discharging());
      CHECK(lathe.count_logged("Stop requested. ") == 1);
      CHECK_FALSE(lathe.has_logged("Start requested"));
    }
  }

  TEST_CASE("the log has the length of a press")
  {
    Lathe lathe;
    lathe.clear_log();
    lathe.press_button(300, false);
    lathe.run_ms(500);
    CHECK((lathe.has_logged("released after 300 ms") || lathe.has_logged("released after 295 ms") || lathe.has_logged("released after 305 ms")));
  }

  TEST_CASE("an engine that is on when the controller starts is stopped")
  {
    for(Selector selector : { Selector::Forward, Selector::Neutral, Selector::Backward })
    {
      Lathe::Settings settings;
      settings.engine_on = true;
      settings.selector = selector;
      Lathe lathe(settings);
      lathe.run_ms(1000);
      CHECK(lathe.has_logged("Engine was already energized at startup"));
      CHECK_FALSE(lathe.board.is_hot);
      CHECK_FALSE(lathe.is_discharging());
      CHECK_FALSE(lathe.shows_warning());
      CHECK(lathe.is_common_closed() == (selector != Selector::Neutral));
      lathe.start();
    }
  }

  TEST_CASE("switching off the main power is not reported as an overload")
  {
    Lathe lathe;
    lathe.start();
    lathe.clear_log();
    lathe.set_main_power(false);
    lathe.run_ms(1000);
    CHECK(lathe.has_logged("Engine lost power because main power is off"));
    CHECK_FALSE(lathe.has_logged("overload"));
    CHECK(lathe.count_logged("Status:") == 1);
    CHECK(lathe.has_logged("Engine power: Cold"));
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
