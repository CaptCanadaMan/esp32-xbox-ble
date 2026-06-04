# esp32-xbox-ble

Connect an ESP32 to an Xbox Wireless Controller over Bluetooth LE and read its input: both sticks, both triggers, the D-pad, and every button.

Input only for now. It reads the controller; it doesn't drive rumble or the LED yet (see [Limitations](#limitations)).

---

## Why this exists

*This came out of my own robot. I'm building an ESP32 rover and wanted to drive it around with an Xbox controller, which meant working out how to pair one over BLE and decode its HID reports. A friend building his own ESP32 robot got stuck on exactly that pairing step, so I pulled this part out of my firmware into its own library to share it. I'm still fairly new to putting my own code out in public, so if something here is wrong or could be done better, I'd genuinely like to hear it.*

Pairing an Xbox controller to an ESP32 over BLE is fiddlier than it sounds. The controller advertises a standard BLE HID service, but you still have to scan for it, connect, run GATT service discovery, subscribe to the right report characteristic, and then make sense of the raw HID bytes that come back. Get a step wrong and it either won't connect, or it connects and hands you numbers that don't mean anything.

This library does those steps for you. You call `init()` once and `update()` in your loop, and you read a `ControllerState` with the sticks and buttons already decoded into sensible ranges. The BLE plumbing sits behind a small class, and the byte-level parsing is a separate piece you can read and check on its own.

---

## What it reads

Everything the controller sends:

- Both analog sticks, as floats from -1.0 to 1.0, centered at 0
- Both triggers, as floats from 0.0 to 1.0
- The D-pad, including diagonals
- Every button: A, B, X, Y, the bumpers (LB/RB), View, Menu, the Xbox/Guide button, the Share button, and the stick clicks (L3/R3)

It doesn't send anything back to the controller, so rumble, the LED, and the battery readout aren't covered. That's a deliberate line for the first version (see [Limitations](#limitations)).

Built and checked against the Xbox Series X|S controller over BLE. Other Xbox controllers that speak BLE HID may work, possibly with a different byte layout - the parser lets you supply your own.

---

## Install

PlatformIO. Add it to your project's `lib_deps`:

```ini
lib_deps =
    https://github.com/CaptCanadaMan/esp32-xbox-ble.git
    h2zero/NimBLE-Arduino@2.5.0
```

The library declares NimBLE-Arduino as a dependency in its manifest, so PlatformIO will pull it in on its own. The second line pins it explicitly, which I'd do anyway so you know exactly what you're building against.

---

## Quick start

There's a complete sketch in [`examples/pair_and_print`](examples/pair_and_print/pair_and_print.cpp). Flash it, open the serial monitor at 115200, and put the controller in pairing mode (hold the small pair button on the top edge until the Xbox light flashes quickly).

You should see something like:

```
esp32-xbox-ble - pair_and_print
[conn] scanning - put the controller in pairing mode
[conn] connecting...
[conn] connected
L(+0.00,+0.00) R(+0.00,+0.00) LT 0.00 RT 0.00  buttons: (none)
L(-0.82,+0.13) R(+0.00,+0.00) LT 0.00 RT 0.00  buttons: A
```

If it connects but the numbers look wrong, that's almost always the HID byte layout. See [Bring-up notes](#bring-up-notes).

---

## Using it

The whole surface is small:

```cpp
#include "xbox_source.h"

static xbox_source::ControllerSource controller;

void setup() {
    controller.init();          // start NimBLE, begin scanning
}

void loop() {
    controller.update();        // pump the state machine, call this regularly

    if (controller.is_connected()) {
        auto s = controller.latest_state();
        // s.left_stick_y is forward/back, -1.0 to 1.0
        // s.buttons is a bitfield, test it against the masks
        if (s.buttons & xbox_source::ButtonMask::A) {
            // A is held
        }
    }
}
```

`ControllerState` fields:

| Field | Type | Range |
|---|---|---|
| `left_stick_x`, `left_stick_y` | float | -1.0 to 1.0, centered at 0 |
| `right_stick_x`, `right_stick_y` | float | -1.0 to 1.0, centered at 0 |
| `left_trigger`, `right_trigger` | float | 0.0 to 1.0 |
| `buttons` | uint16_t | bitfield, test against `ButtonMask` |

`ButtonMask` values: `A B X Y LB RB VIEW MENU XBOX SHARE L3 R3 DPAD_UP DPAD_DOWN DPAD_LEFT DPAD_RIGHT`. A diagonal on the D-pad sets both adjacent bits, so up-left sets `DPAD_UP` and `DPAD_LEFT` together.

There's no deadzone or button-edge helper in here. That's your application's call and it's only a few lines, so I left the deadzone and "just pressed" logic in my robot's own code rather than guess at what yours wants.

---

## Bring-up notes

A few things worth knowing the first time you do this:

**Pairing.** The controller uses BLE "Just Works" pairing, so there's no PIN or passkey. Put it in pairing mode (hold the pair button until the light flashes fast) and the scan picks it up by name. If the controller is already paired to a phone or console, turn that off first or it may grab the controller before you do.

**The byte layout.** The parser decodes the HID report using a documented byte layout for the Series X|S controller, taken from the [xpadneo](https://github.com/atar-axis/xpadneo) project's reverse-engineering. Controller firmware revisions occasionally move bytes around. If a stick or button reads wrong, build with `-DDEBUG_BLE_BYTES` and the library prints the raw report bytes on every update. Press one button at a time, watch which byte changes, and supply a corrected layout to `set_layout()` without touching the parser.

**It's a BLE client.** The ESP32 connects out to the controller as the host. That's a different job from making the ESP32 pretend to be a controller, which this doesn't do.

---

## What's tested, and what isn't

I'd rather be straight about this than imply it's all bench-proven.

- **The parser has unit tests**, 21 of them, run on your computer with `pio test -e native` and no hardware needed. They cover both sticks, both triggers, every button, and the D-pad including diagonals, against the documented layout.
- **Some inputs are confirmed on real hardware.** The parts my own rover drives with got exercised on a physical controller and board: both sticks, both triggers, the right bumper, the left trigger, and left/right on the D-pad.
- **The rest is mapped from spec, not yet pressed on hardware by me.** A, B, X, Y, LB, View, Menu, Xbox, Share, L3, R3, and up/down on the D-pad are decoded per the documented layout and covered by the unit tests, but I haven't personally confirmed each one on a physical controller. If you press one and it's wrong, that's a real bug and I'd like an issue with what you saw.

The pairing code itself can't be unit-tested off-hardware, since it talks to NimBLE, so it's covered by running the example on a real board the same way I validate it for my robot.

---

## Limitations

- **Input only.** No rumble, no LED control, no battery level. Sending output reports back to the controller is a clean next step and something I'd like to add, just not in this first version.
- **Series X|S layout by default.** Other Xbox BLE controllers may use a different HID byte layout. The parser takes a custom layout, but I've only validated the Series X|S one.
- **Just Works pairing only.** No bonded or encrypted pairing flow. Fine for a controller on a hobby robot, worth knowing if your threat model is stricter (see [SECURITY.md](SECURITY.md)).
- **One controller at a time.**

---

## Credit and related projects

- **[xpadneo](https://github.com/atar-axis/xpadneo)** is the Linux driver project whose reverse-engineered HID documentation is where the byte layout came from. If this library saved you time, that's a good chunk of why.
- **[NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino)** is the BLE stack this is built on. Apache-2.0, well maintained.
- **[Bluepad32](https://github.com/ricardoquesada/bluepad32)** is a much broader gamepad library for the ESP32 that supports many controllers, including Xbox, and does rumble. If you need more than one controller type, look there first. I went with a small single-purpose library partly to keep the dependency and licensing simple for my own project (more on that in [THIRDPARTY.md](THIRDPARTY.md)).

---

## License

[MIT](LICENSE). Copyright 2026 Andrew Horsburgh.
