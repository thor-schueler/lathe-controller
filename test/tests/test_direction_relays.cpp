// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#include "support/lathe.h"

// Every test in this and the other files also fails if a relay switches while the motor board has voltage, see
// Lathe::check_relay

TEST_SUITE("direction relays")
{
  TEST_CASE("all relays are off when the controller is switched on")
  {
    Lathe lathe;
    CHECK(lathe.common_closed_ms >= 250);           // the ESP32 pulls the pin of this relay high on reset
    CHECK(lathe.is_common_closed());
    CHECK(lathe.is_forward());
    CHECK_FALSE(lathe.is_discharging());
  }

  TEST_CASE("the relays follow the selector while the engine is off")
  {
    Lathe lathe;
    lathe.select(Selector::Backward);
    lathe.run_ms(300);
    CHECK(lathe.is_reversed());
    CHECK(lathe.is_common_closed());

    lathe.select(Selector::Neutral);
    lathe.run_ms(300);
    CHECK(lathe.is_forward());
    CHECK_FALSE(lathe.is_common_closed());

    lathe.select(Selector::Forward);
    lathe.run_ms(300);
    CHECK(lathe.is_forward());
    CHECK(lathe.is_common_closed());
  }

  TEST_CASE("a change while the engine is running waits until it was stopped")
  {
    Lathe lathe;
    lathe.start();
    lathe.select(Selector::Backward);
    lathe.run_ms(3000);
    CHECK(lathe.is_forward());
    CHECK(lathe.shows_warning());

    lathe.press_button(80);
    lathe.run_ms(100);
    CHECK_FALSE(lathe.board.is_hot);
    CHECK(lathe.is_forward());                      // the board has only just lost its voltage
    lathe.run_ms(900);
    CHECK(lathe.is_reversed());
    CHECK(lathe.is_common_closed());
    CHECK_FALSE(lathe.shows_warning());
  }

  TEST_CASE("the warning goes away when the selector is put back")
  {
    Lathe lathe;
    lathe.start();
    lathe.select(Selector::Backward);
    lathe.run_ms(500);
    CHECK(lathe.shows_warning());
    lathe.select(Selector::Forward);
    lathe.run_ms(500);
    CHECK_FALSE(lathe.shows_warning());
    CHECK(lathe.is_forward());
  }

  TEST_CASE("the relays wait if the voltage detection is unreliable")
  {
    Lathe lathe;
    lathe.start();
    lathe.select(Selector::Backward);
    for(int i = 0; i < 50; i++)
    {
      lathe.board.detect_reads_cold = true;
      lathe.run_ms(100);                            // long enough to be accepted, but not to switch the relays
      lathe.board.detect_reads_cold = false;
      lathe.run_ms(30);
    }
    CHECK(lathe.is_forward());
  }

  TEST_CASE("the relays do not switch while the button is down")
  {
    Lathe lathe;
    lathe.set_main_power(false);                    // so the press does not start the engine
    lathe.run_ms(300);
    lathe.button_down();
    lathe.select(Selector::Backward);
    lathe.run_ms(1000);
    CHECK(lathe.is_forward());                      // the board could power up at any time
    lathe.button_up();
    lathe.run_ms(300);
    CHECK(lathe.is_reversed());
  }

  TEST_CASE("the selector and the start button can be used at the same time")
  {
    for(int power_up_ms : { 1, 5, 60 })
    {
      for(int offset = -400; offset <= 100; offset += 3)      // when the button is pressed, relative to the selector
      {
        CAPTURE(power_up_ms);
        CAPTURE(offset);
        Lathe lathe;
        lathe.board.power_up_ms = power_up_ms;
        if(offset < 0)
        {
          lathe.select(Selector::Backward);
          lathe.run_ms(-offset);
          lathe.button_down();
        }
        else
        {
          lathe.button_down();
          lathe.run_ms(offset);
          lathe.select(Selector::Backward);
        }
        lathe.run_ms(150);
        lathe.button_up();
        lathe.run_ms(500);
        REQUIRE(lathe.board.is_hot);
        REQUIRE(lathe.is_reversed() != lathe.shows_warning());
      }
    }
  }
}
