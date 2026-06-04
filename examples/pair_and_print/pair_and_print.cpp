// pair_and_print - the bring-up sketch for esp32-xbox-ble.
//
// Pairs with an Xbox Wireless Controller over BLE and prints its state to the
// serial monitor. This is the first thing to run on a new board: it confirms
// the controller pairs, stays connected, and that the stick and button values
// look right - before you wire any of it to motors.
//
// Steps:
//   1. Flash this to an ESP32.
//   2. Open the serial monitor at 115200 baud.
//   3. Turn the controller on, then hold the pair button (the small button on
//      the top edge next to the USB port) until the Xbox light flashes fast.
//   4. Watch the state go Scanning -> Connecting -> Connected, then move the
//      sticks and press buttons and watch the values change.
//
// If it pairs but the values look wrong, rebuild with -DDEBUG_BLE_BYTES to
// dump the raw HID report bytes. That tells you whether the controller's byte
// layout matches what the parser expects, which is the usual culprit on a
// controller firmware revision that moved things around.

#include <Arduino.h>

#include "xbox_source.h"

static xbox_source::ControllerSource controller;

// Print the connection state, but only when it changes - otherwise the log is
// just a wall of "scanning".
static void report_connection(xbox_source::ConnectionState state) {
    static xbox_source::ConnectionState last =
        xbox_source::ConnectionState::Uninitialized;
    if (state == last) return;
    last = state;
    switch (state) {
        case xbox_source::ConnectionState::Uninitialized: Serial.println("[conn] uninitialized"); break;
        case xbox_source::ConnectionState::Scanning:      Serial.println("[conn] scanning - put the controller in pairing mode"); break;
        case xbox_source::ConnectionState::Connecting:    Serial.println("[conn] connecting..."); break;
        case xbox_source::ConnectionState::Connected:     Serial.println("[conn] connected"); break;
        case xbox_source::ConnectionState::Disconnected:  Serial.println("[conn] disconnected - will re-scan"); break;
    }
}

static void print_state(const xbox_source::ControllerState& s) {
    using namespace xbox_source;

    Serial.printf("L(%+.2f,%+.2f) R(%+.2f,%+.2f) LT %.2f RT %.2f  ",
                  s.left_stick_x, s.left_stick_y,
                  s.right_stick_x, s.right_stick_y,
                  s.left_trigger, s.right_trigger);

    // Name every button currently held.
    struct Named { uint16_t mask; const char* name; };
    static const Named all[] = {
        {ButtonMask::A, "A"}, {ButtonMask::B, "B"}, {ButtonMask::X, "X"}, {ButtonMask::Y, "Y"},
        {ButtonMask::LB, "LB"}, {ButtonMask::RB, "RB"},
        {ButtonMask::VIEW, "View"}, {ButtonMask::MENU, "Menu"}, {ButtonMask::XBOX, "Xbox"},
        {ButtonMask::SHARE, "Share"}, {ButtonMask::L3, "L3"}, {ButtonMask::R3, "R3"},
        {ButtonMask::DPAD_UP, "Up"}, {ButtonMask::DPAD_DOWN, "Down"},
        {ButtonMask::DPAD_LEFT, "Left"}, {ButtonMask::DPAD_RIGHT, "Right"},
    };
    Serial.print("buttons:");
    bool any = false;
    for (const auto& b : all) {
        if (s.buttons & b.mask) { Serial.print(' '); Serial.print(b.name); any = true; }
    }
    if (!any) Serial.print(" (none)");
    Serial.println();
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("esp32-xbox-ble - pair_and_print");

    if (!controller.init()) {
        Serial.println("FATAL: controller.init() failed (NimBLE setup). Halting.");
        while (true) delay(1000);
    }
}

void loop() {
    controller.update();
    report_connection(controller.connection_state());

    if (controller.is_connected()) {
        // Throttle printing to ~10 Hz so the serial monitor stays readable.
        // The controller reports faster than this; latest_state() always
        // hands back the most recent snapshot.
        static uint32_t last_print = 0;
        const uint32_t now = millis();
        if (now - last_print >= 100) {
            last_print = now;
            print_state(controller.latest_state());
        }
    }

    delay(5);
}
