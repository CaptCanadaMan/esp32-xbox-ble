# Third-party dependencies

This library has one runtime dependency. This file is the audit trail for it: what it is, what license it carries, and why I picked it. I keep this because the project this came out of holds itself to a documented supply-chain standard, and a library I'm asking other people to install should hold itself to the same one.

## NimBLE-Arduino

| | |
|---|---|
| Package | `h2zero/NimBLE-Arduino` |
| Version | `2.5.0`, pinned exactly |
| License | Apache-2.0 |
| Source | https://github.com/h2zero/NimBLE-Arduino |
| Registry | https://registry.platformio.org/libraries/h2zero/NimBLE-Arduino |
| Used for | the whole BLE side: scanning, connecting, GATT discovery, and HID report subscription |

NimBLE-Arduino is a mature, actively maintained BLE stack for the ESP32, restructured from Apache's NimBLE for the Arduino-ESP32 framework. It's widely used and the maintainer is contactable, so it isn't a one-weekend project at risk of vanishing.

I pinned it to an exact version on purpose. Bumping it should be a deliberate act: read the release notes, skim the diff for anything that changed in the security or licensing story, and re-run the example on real hardware (pair a controller, confirm it still drives) before trusting the new version.

### Why NimBLE and not Bluepad32

Bluepad32 is the obvious alternative and it's a good library, with broader controller support and rumble. I didn't use it here because it bundles BTstack, whose license carries a clause restricting use to non-commercial or personal benefit. NimBLE-Arduino is Apache-2.0, which keeps this library's licensing simple and unencumbered for anyone who picks it up, including in a commercial context. For a small single-purpose library meant to be shared, that mattered more than the extra features.
