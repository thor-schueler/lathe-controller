# Firmware tests

These tests run the real firmware on a PC, against a simulated ESP32, display and motor control board. They need neither the controller nor the lathe.

## Running them

You need CMake 3.25 or newer, Python 3 and a C++20 compiler. On Windows, the *Desktop development with C++* workload of Visual Studio or of the Visual Studio Build Tools has both. Use its *Developer PowerShell*, so that `cmake` is found.

```
cd test
cmake --workflow --preset test
```

The first run downloads [doctest](https://github.com/doctest/doctest), a single header file, into `test/build`.

To run only some of the tests, call the program directly. It is in `test/build`, or in `test/build/Release` with Visual Studio:

```
firmware_tests --test-suite="rpm"
firmware_tests --test-case="*overload*"
firmware_tests --list-test-cases
```

The RPM tests also run with the interrupt mode of the firmware, `USE_POLLING_FOR_RPM false`. That is a second program, `firmware_tests_rpm_interrupt`.

GitHub runs the tests on Linux and Windows and compiles the firmware for every pull request, see `.github/workflows/ci.yml`.

## How it works

- `fakes/` replaces the Arduino and ESP32 headers. The firmware sources are compiled against these without any changes.
- `support/simulator.*` simulates time, pins, pin interrupts, tasks and a timer. Time is simulated, so minutes pass in a fraction of a second and every run gives the same result.
- `support/lathe.*` is the lathe: the switches, the motor control board, the spindle, and what the relays and the display show. **Its motor control board is a model based on how the board is understood to work.** Adjust it if the real one turns out to be different.
- `tests/` has the tests, one file per topic.

The tests only use what an operator can see or touch, so the inside of the firmware can change without changing them:

```cpp
TEST_CASE("an overload trip is noticed")
{
  Lathe lathe;                      // switches on the controller
  lathe.start();
  lathe.board.is_hot = false;       // the board trips
  lathe.run_ms(500);
  CHECK(lathe.shows_engine(false));
}
```

Every test that uses `Lathe` also fails if a relay switches while the motor board has voltage. An emergency stop may open the common relay.

The Arduino build only compiles the main folder and `src`, so nothing in here ends up in the firmware. New files in `src` are picked up on their own, new test files must be added to `CMakeLists.txt`. If the firmware uses a new Arduino or ESP32 function, add it to `fakes/`.

## What they cannot show

Real electrical noise, the timing of the real relays, the wiring, whether the firmware is fast enough, and problems when tasks interrupt each other. Check this on the lathe before each release, first with the motor disconnected:

- [ ] No relay clicks while the controller starts, apart from the common relay
- [ ] Switching off the main power while the engine is on shows both symbols in yellow, also after 10 tries
- [ ] Short taps and long presses of the button both start and stop the engine
- [ ] Changing the direction while the engine is energized shows the warning, and the relays only move after it was stopped
- [ ] The emergency stop shuts down the engine, which stays off after the release and can then be started again
- [ ] The emergency screen is complete and stays that way while the relays switch, it is only drawn once
- [ ] After that, the display shows everything again, including the RPM
- [ ] With the motor connected: the RPM is steady and right at a low and at a high speed, and returns to 0
