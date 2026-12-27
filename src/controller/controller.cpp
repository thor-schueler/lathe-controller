// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT
/*
This is the core GUI library for the TFT display, providing a common
set of graphics primitives (points, lines, circles, etc.).  It needs to be
paired with a hardware-specific library for each display device we carry
(to handle the lower-level functions).

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
*/

#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <FunctionalInterrupt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_task_wdt.h>
#include "controller.h"
#include "../logging/SerialLogger.h"
#include <portmacro.h>
extern "C" {
  #include <driver/timer.h>
  #include <soc/gpio_struct.h>
}


portMUX_TYPE _hall_mux = portMUX_INITIALIZER_UNLOCKED;
static Controller *_instance = nullptr;

/**
 * @brief Creates a new instance of Controller
 */
Controller::Controller()
{
    init_outputs();
    Logger.Info(F("Startup"));
    Logger.Info(F("....Initialize Display"));
    _display = new Controller_Display();
    _display->init();
    _instance = this;

    Logger.Info(F("....Inititialize GPIO pins"));
    pinMode(I_MAIN_POWER, INPUT_PULLUP);
    pinMode(I_EMS, INPUT);
    pinMode(I_ENERGIZE, INPUT);
    pinMode(I_FOR_F, INPUT);
    pinMode(I_FOR_B, INPUT);
    pinMode(I_LIGHT, INPUT_PULLUP);
    pinMode(I_BACKLIGHT, INPUT_PULLDOWN); 
    pinMode(I_LUBE, INPUT_PULLUP);
    pinMode(I_CONTROLBOARD_DETECT, INPUT_PULLDOWN);
    pinMode(I_SPINDLE_PULSE, INPUT_PULLUP);


    Logger.Info("....Initializing counter timer");    
    timer_config_t cnt_config = 
    {
        .alarm_en = TIMER_ALARM_DIS,
        .counter_en = TIMER_PAUSE,
        .counter_dir = TIMER_COUNT_UP,
        .auto_reload = TIMER_AUTORELOAD_DIS,
        .divider = TIMER_DIVIDER,
    };
    timer_init(TIMER_GROUP, TIMER_COUNTER, &cnt_config);
    timer_set_counter_value(TIMER_GROUP, TIMER_COUNTER, 0);
    timer_start(TIMER_GROUP, TIMER_COUNTER);

    if(USE_POLLING_FOR_RPM)
    {
        Logger.Info(F("     Not using interrupt for RPM sensing. Instead create RPM sample timer"));
        timer_config_t rpm_config = 
        {
            .alarm_en = TIMER_ALARM_EN,
            .counter_en = TIMER_PAUSE,
            .counter_dir = TIMER_COUNT_UP,
            .auto_reload = TIMER_AUTORELOAD_EN,
            .divider = TIMER_DIVIDER,
        };
        timer_init(TIMER_GROUP, TIMER_RPM, &rpm_config);
        timer_set_counter_value(TIMER_GROUP, TIMER_RPM, 0);
        timer_set_alarm_value(TIMER_GROUP, TIMER_RPM, HALL_POLLING_INTERVAL_US);
        timer_enable_intr(TIMER_GROUP, TIMER_RPM);
        timer_isr_callback_add(TIMER_GROUP, TIMER_RPM, Controller::read_hall_sensor, this, ESP_INTR_FLAG_IRAM);
        timer_start(TIMER_GROUP, TIMER_RPM);
    }
    else
    {
        Logger.Info_f(F("     Register Interrupt Handler for Hall Sensor on pin %i"), I_SPINDLE_PULSE);
        attachInterrupt(digitalPinToInterrupt(I_SPINDLE_PULSE), std::bind(&Controller::handle_spindle_pulse, this), FALLING);
    }
    
    Logger.Info("....Initializing Input Values");  
    _in_main_power.reset(digitalRead(I_MAIN_POWER));
    _in_ems.reset(digitalRead(I_EMS));
    _in_for_f.reset(digitalRead(I_FOR_F));
    _in_for_b.reset(digitalRead(I_FOR_B));
    _in_light.reset(digitalRead(I_LIGHT));
    _in_backlight.reset(digitalRead(I_BACKLIGHT));
    _in_lube.reset(digitalRead(I_LUBE));
    _in_detect.reset(digitalRead(I_CONTROLBOARD_DETECT));
    _in_energize.reset(digitalRead(I_ENERGIZE));
        // if the button is held during startup, this makes sure it is only acted upon after it was released

    _main_power = _in_main_power.level();
    _has_emergency = _in_ems.level();
    _for_f = _in_for_f.level();
    _for_b = !_for_f && _in_for_b.level();
    _light = _in_light.level();
    _backlight = _in_backlight.level();
    _lube = _in_lube.level();
    _is_energized = !_in_detect.level();
    _stopping_since = _cold_since = _ems_since = _action_since = xTaskGetTickCount();
    if(_is_energized && !_has_emergency) _engine_action = EngineAction::Stopping;
        // The controller was reset while the engine was on. That has dropped the relays, so shut down the engine too
        // and begin in a defined state. The input task takes it from here.
    Logger.Info_f(F("         Main Power: %s"), _main_power ? "Off" : "On");
    Logger.Info_f(F("         Emergency Shutdown: %s"), _has_emergency ? "On" : "Off");
    Logger.Info_f(F("         Forward Selector: %s"), _for_f ? "On" : "Off");      
    Logger.Info_f(F("         Backward Selector: %s"), _for_b ? "On" : "Off");    
    Logger.Info_f(F("         Light: %s"), _light ? "Off" : "On");
    Logger.Info_f(F("         Backlight: %s"), _backlight ? "On" : "Off");  
    Logger.Info_f(F("         Lube: %s"), _lube ? "Off" : "On");
    Logger.Info_f(F("         Energized: %s"), _is_energized ? "HOT" : "COLD");
    if(_engine_action == EngineAction::Stopping) Logger.Info(F("Engine was already energized at startup. De-energizing engine..."));

    Logger.Info(F("....Generating Mutexes"));
    _display_mutex = xSemaphoreCreateBinary();  xSemaphoreGive(_display_mutex);

    Logger.Info("....Create various tasks");
    Logger.DropWhenFull();
        // from here on logging must not hold up the input task, which manages the relays
    xTaskCreatePinnedToCore(display_runner, "displayRunner", 8192, this, 1, &_display_runner, 0);
    xTaskCreatePinnedToCore(input_runner, "inputRunner", 4096, this, configMAX_PRIORITIES-1, &_input_runner, 0);
    xTaskCreatePinnedToCore(rpm_runner, "rpmRunner", 2048, this, configMAX_PRIORITIES-1, &_rpm_runner, 0);

    Logger.Info("Startup done");
    Logger.Info("");
    Logger.Info("");
}

/**
 * @brief Cleans up resources
 */
Controller::~Controller()
{
    Logger.Info(F("Destruct controller client and clean up resources"));
    Logger.Info(F("     Remove tasks"));
    if(this->_display_runner != NULL) vTaskDelete(this->_display_runner);
    if(this->_input_runner != NULL) vTaskDelete(this->_input_runner);
    if(this->_rpm_runner != NULL) vTaskDelete(this->_rpm_runner);
    this->_display_runner = NULL;
    this->_input_runner = NULL;
    this->_rpm_runner = NULL;

    Logger.Info(F("     Remove Counter timer"));
    timer_pause(TIMER_GROUP, TIMER_COUNTER);
    timer_set_counter_value(TIMER_GROUP, TIMER_COUNTER, 0);

    if(USE_POLLING_FOR_RPM)
    {
        Logger.Info(F("     Remove RPM timer"));
        timer_pause(TIMER_GROUP, TIMER_RPM);
        timer_disable_intr(TIMER_GROUP, TIMER_RPM);
        timer_set_counter_value(TIMER_GROUP, TIMER_RPM, 0);
        timer_set_alarm_value(TIMER_GROUP, TIMER_RPM, 0);
    }
    else
    {
        Logger.Info(F("     Remove RPM hall sensor interrupt"));
        detachInterrupt(digitalPinToInterrupt(I_SPINDLE_PULSE));
    }
    init_outputs();
}


/**
 * @brief Configures the relay outputs and switches all of them off. Call this as early as possible, 
 * as O_SPINDLE_OFF (GPIO5) is pulled high by the ESP32 on reset. 
 */
void Controller::init_outputs()
{
    for(int pin : { O_SPINDLE_OFF, O_SPINDLE_DIRECTION_SWITCH_A, O_SPINDLE_DIRECTION_SWITCH_B, O_ENGINE_DISCHARGE })
    {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
    }
}

/**
 * @brief Task function managing the display
 * @param args - pointer to task arguments
 */
void Controller::display_runner(void* args)
{
    Controller *_this = reinterpret_cast<Controller *>(args);
    unsigned int rpm = 0;
    word state = 0b1000000000000000;
        //         |      ||||||||+---- had_emergency
        //         |      |||||||+----- power state
        //         |      ||||||+------ engine energized state
        //         |      |||||+------- for_f state
        //         |      ||||+-------- for_b state
        //         |      |||+--------- light state
        //         |      ||+---------- backlight state
        //         |      |+----------- lube state 
        //         |      +------------ has deferred action
        //         +------------------- is first

    int count = 0;
    for (;;) 
    { 
        if (xSemaphoreTake(_this->_display_mutex, portMAX_DELAY) == pdTRUE) 
        {
            if(_this->_has_emergency)
            {
                if(!((state >> 0) & 0x1))
                {
                    // draw emergency shutdown screen, once is enough as nothing else is drawn until the release
                    _this->_display->write_emergency();
                    state |= (1 << 0);
                }
            }
            else
            {
                // Drawing takes time, and the inputs can change meanwhile. So take a copy of what is drawn, otherwise
                // a change during the drawing would be taken as already drawn, and never appear on the display.
                const bool main_power = _this->_main_power;
                const bool is_energized = _this->_is_energized;
                const bool for_f = _this->_for_f;
                const bool for_b = _this->_for_b && !for_f;
                const bool light = _this->_light;
                const bool backlight = _this->_backlight;
                const bool lube = _this->_lube;
                const bool has_deferred_action = _this->_has_deferred_action;

                if(((state >> 0) & 0x1) || ((state >> 15) & 0x1))
                {
                    //restore display background after emergency and reset state
                    _this->_display->update_background();
                    state = 0b1000000000000000;
                }

                if(_this->_rpm != rpm || ((state >> 15) & 0x1))
                {
                    // write RPMs to display
                    rpm = _this->_rpm;
                        // it is important to catpure the rpm here as the write RPM takes some time, 
                        // during which the rpm might change again. This might lead to a situation where
                        // the display is never updated as the rpm changes again before we write it, especially if
                        // no new pulses come in (rpm == 0)
                    _this->_display->write_rpm(rpm);
                    _this->_display->update_scale(rpm);
                }

                if(((state >> 1) & 0x1) != main_power || ((state >> 2) & 0x1) != is_energized || ((state >> 15) & 0x1))
                {
                    // update engine energized state
                    _this->_display->update_engine_state(is_energized);

                    // update power state
                    _this->_display->update_power_state(main_power);
                
                    state = (state & ~(1 << 1)) | (main_power << 1);
                    state = (state & ~(1 << 2)) | (is_energized << 2);
                }

                if(((state >> 3) & 0x1) != for_f || ((state >> 4) & 0x1) != for_b || ((state >> 15) & 0x1))
                {
                    // update FOR state
                    _this->_display->update_for_state(for_f, for_b);
                    state = (state & ~(1 << 3)) | (for_f << 3);
                    state = (state & ~(1 << 4)) | (for_b << 4);
                }

                if(((state >> 5) & 0x1) != light || ((state >> 15) & 0x1))
                {
                    // update light state
                    _this->_display->update_light_state(light);
                    state = (state & ~(1 << 5)) | (light << 5);
                }
          
                if(((state >> 6) & 0x1) != backlight || ((state >> 15) & 0x1))
                {
                    // update backlight state
                    _this->_display->update_back_light(backlight);
                    state = (state & ~(1 << 6)) | (backlight << 6);
                }

                if(((state >> 7) & 0x1) != lube || ((state >> 15) & 0x1))
                {
                    // update lube state
                    _this->_display->update_lube_state(lube);
                    state = (state & ~(1 << 7)) | (lube << 7);
                }

                if(((state >> 8) & 0x1) != has_deferred_action)
                {
                    // update warning area
                    _this->_display->update_warning(has_deferred_action);
                    state = (state & ~(1 << 8)) | (has_deferred_action << 8);
                }
            }
            xSemaphoreGive(_this->_display_mutex);
        }
        state &= ~(1 << 15);
        vTaskDelay(DISPLAY_REFRESH);
    }
}

/**
 * @brief Task function managing the various user input states. Samples the inputs at a fixed interval and never 
 * waits for anything else, so the emergency shutdown and the start/stop button are always responsive. 
 * @param args - pointer to task arguments 
 */
void Controller::input_runner(void* args)
{
    Controller *_this = reinterpret_cast<Controller *>(args);
    esp_task_wdt_add(NULL);
        // reset the controller, which drops all relays, should this task ever hang.
    for (;;) 
    { 
        _this->process_inputs();
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(INPUT_POLL_MS));
    }
}

/**
 * @brief Samples all inputs, updates the corresponding states and drives the relays. Called every INPUT_POLL_MS.
 * @details The motor control board is switched on by the start/stop button directly, the firmware only observes 
 * this. To switch it off, the firmware drives the discharge relay. Outputs are always driven before logging. 
 */
void Controller::process_inputs()
{
    const TickType_t now = xTaskGetTickCount();
    bool relays_switched = false;

    //
    // sample inputs. Note that main power, light, lube, energize and control board detect are active low.
    //
    const bool detect_raw = digitalRead(I_CONTROLBOARD_DETECT);
    const bool button_raw = digitalRead(I_ENERGIZE);
    const bool ems_changed = _in_ems.update(digitalRead(I_EMS));
    const bool detect_changed = _in_detect.update(detect_raw);
    const bool button_changed = _in_energize.update(button_raw);
    const bool main_power_changed = _in_main_power.update(digitalRead(I_MAIN_POWER));
    const bool light_changed = _in_light.update(digitalRead(I_LIGHT));
    const bool backlight_changed = _in_backlight.update(digitalRead(I_BACKLIGHT));
    const bool lube_changed = _in_lube.update(digitalRead(I_LUBE));
    const bool for_f_changed = _in_for_f.update(digitalRead(I_FOR_F));
    const bool for_b_changed = _in_for_b.update(digitalRead(I_FOR_B));

    const bool is_hot = !_in_detect.level();
    const bool button_down = !_in_energize.level();

    if(is_hot || detect_raw == LOW) _cold_since = now;
        // any sign of voltage restarts the settling time
    if(!button_down && _in_energize.is_first_change())
    {
        _press_since = now;
        // The button also powers up the board directly. So we need to decide what the press means based on the 
        // state of the board when the press began, as the board might be up once the press is debounced. 
        _press_is_stop = is_hot || (_engine_action == EngineAction::Starting && detect_raw == LOW);
            // the second one is a fast second tap, before the voltage from the first one was accepted
    }

    _main_power = _in_main_power.level();
    _light = _in_light.level();
    _backlight = _in_backlight.level();
    _lube = _in_lube.level();
    _for_f = _in_for_f.level();
    _for_b = !_for_f && _in_for_b.level();
    _is_energized = is_hot;
    _has_emergency = _in_ems.level();

    //
    // determine what to do with the engine
    //
    const bool pressed = button_changed && button_down;
    const EngineAction previous_action = _engine_action;
    bool timed_out = false;
    if(_has_emergency)
    {
        if(ems_changed) _ems_since = now;
        _engine_action = EngineAction::None;
    }
    else if((is_hot && ems_changed) || (pressed && _press_is_stop))
    {
        // stop button, or emergency shutdown was released while there is still voltage on the board
        _engine_action = EngineAction::Stopping;
        _action_since = _stopping_since = now;
    }
    else if(pressed && !is_hot && !_main_power && _engine_action != EngineAction::Stopping)
    {
        _engine_action = EngineAction::Starting;
        _action_since = now;
    }
    else if(_engine_action == EngineAction::Starting)
    {
        timed_out = !is_hot && now - _action_since >= pdMS_TO_TICKS(ENGINE_TIMEOUT_MS);
        if(is_hot || timed_out) _engine_action = EngineAction::None;
    }
    else if(_engine_action == EngineAction::Stopping)
    {
        // The button powers up the board directly, only the discharge relay can keep it off. So keep discharging while
        // the button is held, and for a while after that. This way the second tap of a double tap has no effect.
        if(is_hot || button_down || button_raw == LOW) _stopping_since = now;
        timed_out = is_hot && !button_down && now - _action_since >= pdMS_TO_TICKS(ENGINE_TIMEOUT_MS);
        if(timed_out || now - _stopping_since >= pdMS_TO_TICKS(RESTART_LOCKOUT_MS)) _engine_action = EngineAction::None;
    }

    //
    // drive the relays
    //
    digitalWrite(O_ENGINE_DISCHARGE, _has_emergency || _engine_action == EngineAction::Stopping);
    if(_has_emergency && now - _ems_since >= pdMS_TO_TICKS(EMS_RELAY_DELAY_MS)) digitalWrite(O_SPINDLE_OFF, LOW);

    _direction_a.desired = _for_b;
    _direction_b.desired = _for_b;
    _common.desired = _for_f || _for_b;
    _direction_a.reported = digitalRead(O_SPINDLE_DIRECTION_SWITCH_A);
    _direction_b.reported = digitalRead(O_SPINDLE_DIRECTION_SWITCH_B);
    _common.reported = digitalRead(O_SPINDLE_OFF);

    bool is_pending = _direction_a.desired != _direction_a.reported 
        || _direction_b.desired != _direction_b.reported 
        || _common.desired != _common.reported;
    if(is_pending && !_has_emergency && _engine_action == EngineAction::None 
        && button_raw == HIGH && now - _cold_since >= pdMS_TO_TICKS(COLD_SETTLE_MS))
    {
        // the relays must never switch under load, so we only get here if there was no voltage on the board for a 
        // while, and it is not about to be powered up. 
        digitalWrite(O_SPINDLE_DIRECTION_SWITCH_A, _direction_a.desired);
        digitalWrite(O_SPINDLE_DIRECTION_SWITCH_B, _direction_b.desired);
        digitalWrite(O_SPINDLE_OFF, _common.desired);
        relays_switched = true;
        _direction_a.reported = digitalRead(O_SPINDLE_DIRECTION_SWITCH_A);
        _direction_b.reported = digitalRead(O_SPINDLE_DIRECTION_SWITCH_B);
        _common.reported = digitalRead(O_SPINDLE_OFF);
        is_pending = false;
    }
    _deenergize.reported = digitalRead(O_ENGINE_DISCHARGE);

    const bool is_deferred = is_pending && !_has_emergency && (is_hot || _engine_action != EngineAction::None);
    const bool deferred_changed = is_deferred != _has_deferred_action;
    _has_deferred_action = is_deferred;

    //
    // log what happened
    //
    if(main_power_changed) Logger.Info_f(F("Main Power changed to: %s"), _main_power ? "Off" : "On");
    if(ems_changed) Logger.Info_f(F("EMS changed to: %s"), _has_emergency ? "Shutdown" : "Energize");
    if(light_changed) Logger.Info_f(F("Light toggled: %s"), _light ? "Off" : "On");
    if(backlight_changed) Logger.Info_f(F("Backlight toggled: %s"), _backlight ? "On" : "Off");
    if(lube_changed) Logger.Info_f(F("Lubrication toggled: %s"), _lube ? "Off" : "On");
    if(for_f_changed || for_b_changed) Logger.Info_f(F("Direction selected: %s"), _for_f ? "Forward" : _for_b ? "Backward" : "Neutral");
    if(pressed && !_has_emergency)
    {
        if(_engine_action == EngineAction::Stopping)
        {
            if(previous_action != EngineAction::Stopping) Logger.Info(F("Stop requested. De-energizing engine..."));
            else Logger.Info(F("Start/stop button ignored, engine is being stopped."));
        }
        else if(_engine_action == EngineAction::Starting) Logger.Info(F("Start requested. Waiting for engine to energize..."));
        else if(is_hot) Logger.Info(F("Engine was powered up by this press."));
        else Logger.Info(F("Start/stop button ignored, main power is off."));
    }
    if(detect_changed)
    {
        if(is_hot) Logger.Info(F("Engine is now energized."));
        else if(_has_emergency || previous_action == EngineAction::Stopping) Logger.Info(F("Engine is now de-energized."));
        else if(_main_power || digitalRead(I_MAIN_POWER)) Logger.Info(F("Engine lost power because main power is off."));
        else Logger.Info(F("Engine lost power without a stop request. Check for overload."));
    }
    if(timed_out)
    {
        Logger.Error(previous_action == EngineAction::Stopping 
            ? F("Engine was not de-energized after waiting for 10sec. Check engine.")
            : F("Engine was not energized after waiting for 10sec. Check engine."));
    }
    if(deferred_changed && is_deferred) Logger.Info(F("Deferring direction change until engine is de-energized."));
    if(button_changed && !button_down)
    {
        // The board needs a certain press to stay on, which can be longer than what is accepted as a press here
        Logger.Info_f(F("Start/stop button released after %lu ms. Engine is %s."),
            (unsigned long)(pdTICKS_TO_MS(now - _press_since) - (BUTTON_RELEASE_SAMPLES - 1) * INPUT_POLL_MS), is_hot ? "on" : "off");
    }
    if(relays_switched) Logger.Info_f(F("Direction relays switched to: %s"), _for_f ? "Forward" : _for_b ? "Backward" : "Neutral");

    // One event often leads to the next, so log the status once when everything has settled. During an emergency
    // shutdown that includes the common relay.
    if(relays_switched || main_power_changed || ems_changed || detect_changed)
    {
        _is_status_due = true;
        _status_since = now;
    }
    if(_is_status_due && now - _status_since >= pdMS_TO_TICKS(STATUS_DELAY_MS)
        && _engine_action != EngineAction::Stopping && !(_has_emergency && _common.reported))
    {
        _is_status_due = false;
        log_status();
    }
}

/**
 * @brief Logs the current engine and relay status
 */
void Controller::log_status()
{
    Logger.Info  (F("Status:"));
    Logger.Info_f(F("    Engine power: %s"), _is_energized ? "Hot" : "Cold");
    Logger.Info_f(F("    Direction Relay A: %s"), _direction_a.reported ? "Reverse" : "Forward");
    Logger.Info_f(F("    Direction Relay B: %s"), _direction_b.reported ? "Reverse" : "Forward");
    Logger.Info_f(F("    Direction Relay Common: %s"), _common.reported ? "Energized" : "Off");
    Logger.Info_f(F("    Denergize Relay: %s"), _deenergize.reported ? "Open" : "Closed");
}

/**
 * @brief Task function caluclating the spindle RPM based on the pulses on a regular schedule.
 * @param args - pointer to task arguments 
 */
void Controller::rpm_runner(void* args)
{
    Controller *_this = reinterpret_cast<Controller *>(args);
    for (;;) 
    { 
        _this->calculate_rpm();
        vTaskDelay(pdMS_TO_TICKS(RPM_CALCULATION_INTERVAL));
    }
}

/**
 * @brief Calculates the rpm based on the collected pulses
 */
void Controller::calculate_rpm() 
{
    uint64_t now = 0;
    uint64_t times[MAX_RPM_PULSES];

    // Take a consistent copy of the pulse history, as it is updated by an interrupt on the other core
    portENTER_CRITICAL(&_hall_mux);
    const int count = this->_pulse_count;
    for (int i = 0; i < count; i++) times[i] = this->_pulse_times[i];
    portEXIT_CRITICAL(&_hall_mux);
    timer_get_counter_value(TIMER_GROUP, TIMER_COUNTER, &now);
        // read the time after the copy, so it is never older than the newest pulse. This also needs to be outside
        // of the critical section, as the timer driver holds its own lock when it calls read_hall_sensor. 

    if (count < 2)
    { 
        // we need at least two pulses to calculate RPMs. 
        this->_rpm = 0;
        return;
    }    

    // Calculate average time between pulses, going back no more than MAX_RPM_AGE_US from the newest pulse
    const uint64_t newest = times[count - 1];
    int first = count - 1;
    while (first > 0 && newest - times[first - 1] <= MAX_RPM_AGE_US) first--;
    const int intervals = count - 1 - first;
    const float avgDelta = intervals > 0 ? (newest - times[first]) / float(intervals) : 0.0;

    // The spindle has stopped if the next pulse is long overdue. How long that is depends on the current speed. This 
    // way slow speeds are measured correctly, and the display still returns to 0 quickly.  
    const float lastDelta = newest - times[count - 2];
    float timeout = 2.0 * (lastDelta > avgDelta ? lastDelta : avgDelta);
    if (timeout < MIN_RPM_STOP_US) timeout = MIN_RPM_STOP_US;
    if (timeout > MAX_RPM_AGE_US) timeout = MAX_RPM_AGE_US;
    if (now - newest > timeout)
    {
        // forget the history, so the pause does not count towards the speed when the spindle starts again. 
        portENTER_CRITICAL(&_hall_mux);
        if (this->_pulse_count > 0 && this->_pulse_times[this->_pulse_count - 1] == newest) this->_pulse_count = 0;
        portEXIT_CRITICAL(&_hall_mux);
        this->_rpm = 0;
        return;
    }
    if (intervals < 1)
    {
        this->_rpm = 0;
        return;
    }

    // The average lags behind when the speed changes quickly, for example when the spindle is stopped. So if the last two
    // revolutions both differ clearly from the average, only use those. A single one can also be a missed pulse.
    float delta = avgDelta;
    if (intervals > 2)
    {
        const float previousDelta = times[count - 2] - times[count - 3];
        const bool is_slowing = lastDelta > RPM_CHANGE_FACTOR * avgDelta && previousDelta > RPM_CHANGE_FACTOR * avgDelta;
        const bool is_accelerating = lastDelta * RPM_CHANGE_FACTOR < avgDelta && previousDelta * RPM_CHANGE_FACTOR < avgDelta;
        if (is_slowing || is_accelerating) delta = (lastDelta + previousDelta) / 2.0;
        if (is_slowing)
        {
            // Keep counting down while waiting for the next pulse. It would have come by now if the spindle was faster.
            if (lastDelta > delta) delta = lastDelta;
            if (now - newest > delta) delta = now - newest;
        }
    }
    const float rawRPM = 60000000.0 / delta;

    // Jitter suppression
    if (RPM_SMOOTHING_ALPHA > 0.0 && RPM_SMOOTHING_ALPHA < 1.0 && abs((int)rawRPM - (int)this->_rpm) > MIN_RPM_DELTA)
    {
        this->_rpm = RPM_SMOOTHING_ALPHA * rawRPM + (1.0 - RPM_SMOOTHING_ALPHA) * this->_rpm;
            // Exponential smoothing
    }
    else if (abs((int)rawRPM - (int)this->_rpm) > MIN_RPM_DELTA) this->_rpm = rawRPM;
}

/**
 * @brief Interrupt handler to read the State of the Hall sensor to measure Motor RPM
 *
 * @param arg pointer to class instance context (this)
 */
bool IRAM_ATTR Controller::read_hall_sensor(void *arg) 
{
    static byte reg = 0x0;
    static bool last_stable_state = 1;

    // hall sensor will read logical 1 until the magnet gets close to the sensor, when it
    // switches to logical 0. So it is equivalent to a normally closed switch. So will
    // monitor for a stable low signal while our state is high.  

    Controller* _this = reinterpret_cast<Controller *>(arg);
    portENTER_CRITICAL_ISR(&_hall_mux);

    timer_group_clr_intr_status_in_isr(TIMER_GROUP, TIMER_RPM);
                                                // clear the timer interrupt to allow for subsequent processing
    bool val = 0;
    if(I_SPINDLE_PULSE <32) val = (GPIO.in >> I_SPINDLE_PULSE) & 0x1;
    else if (I_SPINDLE_PULSE < 40) val = (GPIO.in1.data >> (I_SPINDLE_PULSE - 32)) & 0x1;
    else val = 0;

    reg = ((reg << 1) | (val ? 1 : 0)) & 0x07;  // Shift in current value, keep last 3 bits
    bool stable_state = (reg == 0x07) ? 1 : (reg == 0x00) ? 0 : last_stable_state;
                                                // Determine stable state from 3-sample debounce

    // Detect falling edge: HIGH → LOW
    if (last_stable_state == 1 && stable_state == 0) 
    {
        uint64_t currentTime = 0;
        timer_get_counter_value(TIMER_GROUP, TIMER_COUNTER, &currentTime); 
            // Read hardware timer, this is a 64bit value, so it rolls over every
            // 584,942 years

        if (_this->_pulse_count < MAX_RPM_PULSES) _this->_pulse_times[_this->_pulse_count++] = currentTime;
        else 
        {
            // Shift left to discard oldest
            memmove((void*)&(_this->_pulse_times[0]), (void*)&(_this->_pulse_times[1]), sizeof(uint64_t) * (MAX_RPM_PULSES - 1));
            _this->_pulse_times[MAX_RPM_PULSES - 1] = currentTime;
        }
        _this->_counter++;
    }
    last_stable_state = stable_state;
    portEXIT_CRITICAL_ISR(&_hall_mux);
    return false;
}

/**
 * @brief Event handler monitoring the Spindle Pulse
 */
void IRAM_ATTR Controller::handle_spindle_pulse()
{    
    static unsigned long hall_debounce_tick = 0;
    uint64_t now = 0;
    portENTER_CRITICAL_ISR(&_hall_mux);
    timer_get_counter_value(TIMER_GROUP, TIMER_COUNTER, &now); 
        // Read hardware timer, this is a 64bit value, so it rolls over every
        // 584,942 years
    if(now - hall_debounce_tick > HALL_DEBOUNCE_DELAY_US)
    {
        hall_debounce_tick = now;

        if (this->_pulse_count < MAX_RPM_PULSES) this->_pulse_times[this->_pulse_count++] = now;
        else 
        {
            // Shift left to discard oldest
            memmove((void*)&this->_pulse_times[0], (void*)&this->_pulse_times[1], sizeof(uint64_t) * (MAX_RPM_PULSES - 1));
            this->_pulse_times[MAX_RPM_PULSES - 1] = now;
        }
    }
    portEXIT_CRITICAL_ISR(&_hall_mux);
}
