# Security notes

This is a small input library, so this is a short document. It's here because the library parses input that comes from outside the device, and that's worth being clear-eyed about.

## What this is, in trust terms

It's a Bluetooth LE client. It scans for an Xbox controller, connects to it, and decodes the HID reports it sends. So it takes data from something outside your microcontroller and turns it into numbers your code acts on. Two things follow from that.

**The parser treats reports as untrusted.** HID reports arrive over the air and can be short, malformed, or truncated during a flaky connection. `parse_report` checks the report length before reading any field and rejects anything shorter than it expects, rather than reading past the end of the buffer. If you supply your own report layout through `set_layout()`, the same length guard uses it.

**Pairing is "Just Works".** Xbox controllers pair over BLE with no PIN or passkey, so there's no protection against a man-in-the-middle during pairing or against another device impersonating the controller. This is normal for HID controllers and fine for a hobby robot, but if your application has a stricter threat model, that's the gap to know about. There's no bonded or encrypted pairing flow in here.

## What it can't do

The library is input only. It never sends output reports to the controller, and it has no access to anything else on your device. Whatever your code does with the controller input, like driving a motor or firing a relay, sits on your side of the line, which is the right place for those decisions to live.

## Supply chain

One runtime dependency, NimBLE-Arduino, pinned to an exact version and Apache-2.0 licensed. See [THIRDPARTY.md](THIRDPARTY.md) for the audit and the version-bump checklist.

## Reporting something

If you find a security problem, open an issue, or if it's sensitive, reach me through the contact on my GitHub profile. This is a personal project so there's no formal disclosure timeline, but I'll take a real issue seriously.
