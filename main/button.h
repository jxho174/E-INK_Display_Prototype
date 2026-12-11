// Button on GPIO13 (to GND, internal pull-up, pressed = 0)
#pragma once

// Starts a task that watches the button and sends EV_BUTTON_SHORT / EV_BUTTON_LONG
// (long = held 2 s, sent while still held) to g_events.
void button_start(void);
