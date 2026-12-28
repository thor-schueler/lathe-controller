// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#ifndef _CONTROLLER_H_
#define _CONTROLLER_H_

#include <Arduino.h>
#include "../controller_display/controller_display.h"
#include <driver/gptimer.h>

// Input handling. All inputs are sampled every INPUT_POLL_MS. A new level is only accepted once it was
// read for the given number of consecutive samples, so noise spikes are ignored but short, deliberate 
// button presses are not.
#define INPUT_POLL_MS 5
#define SWITCH_SAMPLES 10           // 50ms, selector and toggle switches
#define DETECT_SAMPLES 10           // 50ms, control board voltage detection
#define EMS_ON_SAMPLES 4            // 20ms, entering emergency shutdown
#define EMS_OFF_SAMPLES 30          // 150ms, leaving emergency shutdown
#define BUTTON_PRESS_SAMPLES 4      // 20ms, start/stop button press
#define BUTTON_RELEASE_SAMPLES 10   // 50ms, start/stop button release

#define RESTART_LOCKOUT_MS 500      // Keep the engine off this long after a stop, so a double tap cannot start it again
#define COLD_SETTLE_MS 250          // Board must be without voltage this long before direction relays may move
#define ENGINE_TIMEOUT_MS 10000     // Max time to wait for the control board to power up or down
#define EMS_RELAY_DELAY_MS 1000     // Delay between discharging the engine and opening the common relay
#define STATUS_DELAY_MS 500         // Log the status once nothing has changed for this long

#define I_MAIN_POWER 4
#define I_EMS 34
#define I_ENERGIZE 39
#define I_FOR_F 35
#define I_FOR_B 36
#define I_LIGHT 22
#define I_CONTROLBOARD_DETECT 27
#define I_SPINDLE_PULSE 33
#define I_BACKLIGHT 2
#define I_LUBE 23

#define O_SPINDLE_DIRECTION_SWITCH_A 19
#define O_SPINDLE_DIRECTION_SWITCH_B 18
#define O_SPINDLE_OFF 5
#define O_ENGINE_DISCHARGE 21


#define HALL_DEBOUNCE_DELAY_US 10
#define HALL_TIMER_RESOLUTION_HZ 1000000    // 1 tick = 1us
#define HALL_POLLING_INTERVAL_US 25
#ifndef USE_POLLING_FOR_RPM
#define USE_POLLING_FOR_RPM true
#endif
    // this define controls whether we use polling on a timer or interrupts for RPM measurement. 
    // while interrupt drive is preferable, there seem to be a lot of phantom interrupts on low RPMs
    // probably because the slow takeup edge on the hall. We might be able to reduce the capacitor 
    // from the Hall input to ground to steepen the edge, but it is more likely a function of the slow
    // increase of the magnetic field on low RPMs (on higher RPMs, the edge is sharp).
    // see also https://github.com/espressif/arduino-esp32/issues/4172 and 
    // https://github.com/espressif/esp-idf/issues/7602 for additional discussion. 


#define MAX_RPM_PULSES 12       // History depth for RPM measurement, should be between 8 and 12
#define MAX_RPM_AGE_US 3000000  // Max time between pulses and max history to consider in us. Determines the lowest 
                                // speed that can be measured (3sec = 20rpm)
#define MIN_RPM_STOP_US 250000  // Min time without a pulse in us before the spindle is considered stopped
#define RPM_SMOOTHING_ALPHA 1.0 // Smoothing factor for RPM curve, should be between 0 and 1, closer to 0 will
                                // give smoother RPM evolution, closer to 1 will be more responsive but
                                // also more jittery 
#define RPM_CHANGE_FACTOR 1.1   // How much the last two revolutions must differ from the average to be used instead of it
#define MIN_RPM_DELTA 10        // Minimum change to update display
#define RPM_CALCULATION_INTERVAL 10
#define DISPLAY_REFRESH 100


/**
 * @brief Defines the state of an input or output
 */
struct State {
    bool desired = false;
    bool reported = false;
};

/**
 * @brief Debounces a digital input that is sampled at a regular interval.
 */
class DebouncedInput
{
    public:
        /**
         * @brief Creates a new instance of DebouncedInput
         * @param high_samples - number of consecutive HIGH samples needed to accept a HIGH level
         * @param low_samples - number of consecutive LOW samples needed to accept a LOW level
         */
        DebouncedInput(unsigned int high_samples, unsigned int low_samples)
            : _high_samples(high_samples), _low_samples(low_samples) {}

        /**
         * @brief Sets the level without debouncing. Used to establish the state at startup.
         * @param level - the level to set
         */
        void reset(bool level) { _level = level; _count = 0; }

        /**
         * @brief Processes a new sample
         * @param raw - the level read from the pin
         * @returns True if the debounced level changed with this sample, false otherwise.
         */
        bool update(bool raw)
        {
            if(raw == _level) { _count = 0; return false; }
            if(++_count < (raw ? _high_samples : _low_samples)) return false;
            _level = raw;
            _count = 0;
            return true;
        }

        /**
         * @brief Gets the debounced level
         */
        bool level() const { return _level; }

        /**
         * @brief True if the last sample was the first one to differ from the debounced level. 
         */
        bool is_first_change() const { return _count == 1; }

    private:
        const unsigned int _high_samples;
        const unsigned int _low_samples;
        unsigned int _count = 0;
        bool _level = false;
};

/**
 * @brief Defines what the controller is currently doing with the motor control board
 */
enum class EngineAction { None, Starting, Stopping };

/**
 * @brief Implements the basic controller functionality
 */
class Controller
{
    public:
 
        /**
         * @brief Creates a new instance of Controller
         */
        Controller();
    
        /**
         * @brief Cleans up resources used by class
         */
        ~Controller();

        /**
         * @brief Configures the relay outputs and switches all of them off. Call this as early as possible, 
         * as O_SPINDLE_OFF (GPIO5) is pulled high by the ESP32 on reset. 
         */
        static void init_outputs();

    protected:

        /**
         * @brief Task function managing the display
         * @param args - pointer to task arguments
         */
        static void display_runner(void* args);

        /**
         * @brief Task function managing the various user input states.
         * @param args - pointer to task arguments 
         */
        static void input_runner(void* args); 

        /**
         * @brief Task function caluclating the spindle RPM based on the pulses on a regular schedule.
         * @param args - pointer to task arguments 
         */
        static void rpm_runner(void* args); 

        /**
         * @brief Timer interrupt handler, samples the Hall sensor to measure the spindle RPM. Called every 
         * HALL_POLLING_INTERVAL_US.
         * @param timer - the timer that has caused the interrupt
         * @param event - details about the timer event
         * @param arg - pointer to class instance context (this)
         * @returns True if a task with a higher priority was woken up, which is never the case here.
         */
        static bool read_hall_sensor(gptimer_handle_t timer, const gptimer_alarm_event_data_t *event, void *arg);

        /**
         * @brief Event handler monitoring the Spindle Pulse
         */
        void handle_spindle_pulse(); 

        /**
         * @brief Calculates the rpm based on the collected pulses
         */
        void calculate_rpm();

    private: 

        /**
         * @brief Starts the timer that samples the Hall sensor
         * @returns True if the timer is running, false if there was an error. 
         */
        bool start_hall_timer();

        /**
         * @brief Stops the timer that samples the Hall sensor, and releases it
         */
        void stop_hall_timer();

        /**
         * @brief Samples all inputs, updates the corresponding states and drives the relays. Called every INPUT_POLL_MS.
         */
        void process_inputs();

        /**
         * @brief Logs the current engine and relay status
         */
        void log_status();

        /**
         * @brief Formats a string, essentially a wrapper for vnsprintf
         * @param format - format string
         * @param ... - variable argument list 
         */
        String format_string(const char* format, ...);
    
        Controller_Display *_display = nullptr;
    
        TaskHandle_t _display_runner = NULL;
        TaskHandle_t _input_runner = NULL;
        TaskHandle_t _rpm_runner = NULL;

        volatile bool _should_exit = false;
        volatile bool _main_power = false;
        volatile bool _has_emergency = false;
        volatile bool _for_f = false;
        volatile bool _for_b = false;
        volatile bool _light = false;
        volatile bool _is_energized = false;
        volatile bool _backlight = false;
        volatile bool _lube = false;
        volatile bool _has_deferred_action = false;

        gptimer_handle_t _hall_timer = NULL;
        volatile uint64_t _pulse_times[MAX_RPM_PULSES];
        volatile unsigned int _pulse_count = 0;
        volatile unsigned int _rpm = 0;

        volatile State _direction_a;
        volatile State _direction_b;
        volatile State _common;
        volatile State _deenergize;

        // the following are only used by the input task
        DebouncedInput _in_main_power {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_for_f {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_for_b {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_light {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_backlight {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_lube {SWITCH_SAMPLES, SWITCH_SAMPLES};
        DebouncedInput _in_detect {DETECT_SAMPLES, DETECT_SAMPLES};
        DebouncedInput _in_ems {EMS_ON_SAMPLES, EMS_OFF_SAMPLES};
        DebouncedInput _in_energize {BUTTON_RELEASE_SAMPLES, BUTTON_PRESS_SAMPLES};
        EngineAction _engine_action = EngineAction::None;
        TickType_t _action_since = 0;       // when _engine_action was started
        TickType_t _stopping_since = 0;     // when the board last had voltage, or the button was last down, during a stop
        TickType_t _cold_since = 0;         // when voltage was last seen on the control board
        TickType_t _ems_since = 0;          // when the emergency shutdown began
        TickType_t _press_since = 0;        // when the current button press began
        TickType_t _status_since = 0;       // when something last changed that is part of the status
        bool _is_status_due = false;        // true if the status is to be logged once nothing changes anymore
        bool _press_is_stop = false;        // true if the current button press is a request to stop
    
        SemaphoreHandle_t _display_mutex;       
};

#endif