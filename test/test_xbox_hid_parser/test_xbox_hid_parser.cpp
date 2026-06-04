#include <unity.h>
#include <cstring>
#include "xbox_hid_parser.h"

void setUp(void) {}
void tearDown(void) {}

// Construct a stub report of a given length, all zero bytes — useful as
// the baseline "neutral" input the tests can mutate.
static void make_neutral_report(uint8_t* buf, size_t len,
                                const xbox_source::HIDReportLayout& layout) {
    std::memset(buf, 0, len);
    // Sticks should rest at center, not min — write the raw_center value LE.
    auto write_le16 = [&](uint8_t offset, uint16_t value) {
        buf[offset]     = static_cast<uint8_t>(value & 0xFF);
        buf[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
    };
    write_le16(layout.left_stick_x_offset,  layout.stick_raw_center);
    write_le16(layout.left_stick_y_offset,  layout.stick_raw_center);
    write_le16(layout.right_stick_x_offset, layout.stick_raw_center);
    write_le16(layout.right_stick_y_offset, layout.stick_raw_center);
}

// Cycle 1: an under-length report is rejected. The parser must defend
// against truncated reports rather than reading past the end.
static void test_short_report_is_rejected(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t short_report[4] = {0, 0, 0, 0};  // far shorter than min_report_length
    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(short_report, sizeof(short_report),
                                        layout, &state);
    TEST_ASSERT_FALSE(ok);
}

// Cycle 2: a neutral report (sticks at center, triggers at 0, no buttons)
// parses to all-zero ControllerState. Sticks at raw_center map to 0.0.
// We pre-poison the state with garbage to confirm the parser actually
// writes — a default-zero struct passing this test would be a false positive.
static void test_neutral_report_yields_zeroed_state(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);

    xbox_source::ControllerState state;
    state.left_stick_x  = 0.99f;   // garbage values
    state.left_stick_y  = -0.99f;
    state.right_stick_x = 0.5f;
    state.right_stick_y = -0.5f;
    state.left_trigger  = 1.0f;
    state.right_trigger = 1.0f;
    state.buttons       = 0xFFFFu;

    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.left_stick_x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.left_stick_y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.right_stick_x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.right_stick_y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.left_trigger);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.right_trigger);
    TEST_ASSERT_EQUAL(0, state.buttons);
}

// Cycle 3: left stick X at maximum raw (65534, both bytes 0xFE 0xFF) maps
// to approximately +1.0 normalized. Tests the LE byte assembly + center
// removal + normalization in one step.
static void test_left_stick_x_at_raw_max_normalizes_to_positive_one(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // Left stick X = raw 65534 (= max), at offset 0-1
    report[0] = 0xFE;
    report[1] = 0xFF;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, state.left_stick_x);
    // Other sticks should still be at center.
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.left_stick_y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.right_stick_x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, state.right_stick_y);
}

// Cycle 4: left stick X at raw 0 normalizes to approximately -1.0.
// This catches "is the sign right" — center subtraction should yield
// a large negative when raw is below center.
static void test_left_stick_x_at_raw_min_normalizes_to_negative_one(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[0] = 0x00;
    report[1] = 0x00;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, state.left_stick_x);
}

// Cycle 4b: independent stick parsing — set each stick to a distinct value
// and confirm they don't cross-contaminate. Catches byte-offset mistakes
// (e.g. copy-paste using wrong offset for one of the sticks).
static void test_independent_stick_offsets(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    auto write_le16 = [&](uint8_t off, uint16_t v) {
        report[off]     = v & 0xFF;
        report[off + 1] = (v >> 8) & 0xFF;
    };
    write_le16(0, 65534);
    write_le16(2, 0);
    write_le16(4, 49150);
    write_le16(6, 16384);

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.01f,  1.0f, state.left_stick_x);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, state.left_stick_y);
    TEST_ASSERT_FLOAT_WITHIN(0.02f,  0.5f, state.right_stick_x);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, -0.5f, state.right_stick_y);
}

// Cycle 5: triggers normalize from 0..1023 raw to 0..1 float.
static void test_triggers_at_max_normalize_to_one(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // Left trigger raw 1023 at offset 8-9, LE
    report[8]  = 0xFF;
    report[9]  = 0x03;
    // Right trigger raw 1023 at offset 10-11, LE
    report[10] = 0xFF;
    report[11] = 0x03;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, state.left_trigger);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, state.right_trigger);
}

static void test_triggers_at_half_normalize_to_half(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // raw 512 ≈ half of 1023
    report[8]  = 0x00;  // 0x0200 = 512 LE
    report[9]  = 0x02;
    report[10] = 0x00;
    report[11] = 0x02;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, state.left_trigger);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, state.right_trigger);
}

// Cycle 6: buttons. A is bit 0 of byte 13 in the canonical layout.
static void test_button_a_decodes(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[13] = 0x01;  // bit 0 set → button 1 (A)

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::A) != 0);
    // None of the others should be set.
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::B) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::X) != 0);
}

// Multiple buttons in a single byte.
static void test_buttons_lb_rb_decode(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // LB = bit 6 of byte 13, RB = bit 7 of byte 13 → 0xC0
    report[13] = 0xC0;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::LB) != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::RB) != 0);
}

// Buttons spanning into byte 14 (Menu/View/Xbox per our canonical layout).
static void test_menu_button_decodes_from_byte_14(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // Menu is bit 11 in the bitfield → bit 3 of byte 14.
    report[14] = 0x08;

    xbox_source::ControllerState state;
    bool ok = xbox_source::parse_report(report, sizeof(report), layout, &state);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::MENU) != 0);
}

// === Cycle 7: D-pad / hat switch decode ==============================
// Byte 12 holds the standard HID hat value in its low nibble:
//   0 = neutral, 1 = N, 2 = NE, 3 = E, 4 = SE, 5 = S, 6 = SW, 7 = W, 8 = NW
// Diagonals fold into both adjacent direction bits (NW → UP + LEFT etc.)
// so edge detection on a single direction works regardless of whether the
// user presses straight or diagonal.

static void test_dpad_west_decodes_to_left_only(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 7;  // W
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT)  != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_UP)    != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN)  != 0);
}

static void test_dpad_east_decodes_to_right_only(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 3;  // E
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT) != 0);
}

static void test_dpad_north_decodes_to_up_only(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 1;  // N
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_UP)   != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN) != 0);
}

static void test_dpad_south_decodes_to_down_only(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 5;  // S
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_UP)  != 0);
}

// Diagonal coverage — NW must set BOTH UP and LEFT so an edge-fire on
// LEFT triggers even if the user is also holding UP.
static void test_dpad_northwest_decodes_to_up_and_left(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 8;  // NW
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_UP)    != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT)  != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN)  != 0);
}

static void test_dpad_northeast_decodes_to_up_and_right(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 2;  // NE
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_UP)    != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT) != 0);
}

// === Cycle 8: remaining face / system buttons (Tier-2 completeness) ===
// These map per xpadneo's descriptor but were previously unexercised by the
// firmware (which only consumes RB/LT/D-pad) and untested here. Pinning them
// turns "mapped on faith" into "logic-verified" so the parser can ship as a
// general-purpose controller library, not just the rover's slice.

static void test_face_buttons_b_x_y_decode(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // B = bit 1, X = bit 3, Y = bit 4 of byte 13 → 0x02 | 0x08 | 0x10 = 0x1A
    report[13] = 0x1A;

    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::B) != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::X) != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::Y) != 0);
    // A and the bumpers share byte 13 but must stay clear.
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::A)  != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::LB) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::RB) != 0);
}

static void test_view_xbox_l3_r3_decode_from_byte_14(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    // View = bit 10 (byte14 bit2, 0x04), Xbox = bit 12 (byte14 bit4, 0x10),
    // L3 = bit 13 (byte14 bit5, 0x20), R3 = bit 14 (byte14 bit6, 0x40).
    report[14] = 0x04 | 0x10 | 0x20 | 0x40;  // 0x74

    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::VIEW) != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::XBOX) != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::L3)   != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::R3)   != 0);
    // Menu shares byte 14 (bit 3) but wasn't pressed.
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::MENU) != 0);
}

// The Share/Record button lives in its own report byte (15), past the main
// buttons bitfield — previously defined in ButtonMask but never decoded.
static void test_record_button_decodes_from_byte_15(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[15] = 0x01;  // Share/Record = bit 0 of byte 15

    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::SHARE) != 0);
    // Byte 15 must not bleed into the main bitfield.
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::A)    != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::MENU) != 0);
}

static void test_dpad_southwest_decodes_to_down_and_left(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 6;  // SW
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN)  != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT)  != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_UP)    != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
}

static void test_dpad_southeast_decodes_to_down_and_right(void) {
    const auto& layout = xbox_source::kXboxSeriesLayout;
    uint8_t report[16] = {0};
    make_neutral_report(report, sizeof(report), layout);
    report[12] = 4;  // SE
    xbox_source::ControllerState state;
    TEST_ASSERT_TRUE(xbox_source::parse_report(report, sizeof(report), layout, &state));
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_DOWN)  != 0);
    TEST_ASSERT_TRUE((state.buttons & xbox_source::ButtonMask::DPAD_RIGHT) != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_UP)   != 0);
    TEST_ASSERT_FALSE((state.buttons & xbox_source::ButtonMask::DPAD_LEFT) != 0);
}

int main(int /*argc*/, char ** /*argv*/) {
    UNITY_BEGIN();
    RUN_TEST(test_short_report_is_rejected);
    RUN_TEST(test_neutral_report_yields_zeroed_state);
    RUN_TEST(test_left_stick_x_at_raw_max_normalizes_to_positive_one);
    RUN_TEST(test_left_stick_x_at_raw_min_normalizes_to_negative_one);
    RUN_TEST(test_independent_stick_offsets);
    RUN_TEST(test_triggers_at_max_normalize_to_one);
    RUN_TEST(test_triggers_at_half_normalize_to_half);
    RUN_TEST(test_button_a_decodes);
    RUN_TEST(test_buttons_lb_rb_decode);
    RUN_TEST(test_menu_button_decodes_from_byte_14);
    RUN_TEST(test_dpad_west_decodes_to_left_only);
    RUN_TEST(test_dpad_east_decodes_to_right_only);
    RUN_TEST(test_dpad_north_decodes_to_up_only);
    RUN_TEST(test_dpad_south_decodes_to_down_only);
    RUN_TEST(test_dpad_northwest_decodes_to_up_and_left);
    RUN_TEST(test_dpad_northeast_decodes_to_up_and_right);
    RUN_TEST(test_face_buttons_b_x_y_decode);
    RUN_TEST(test_view_xbox_l3_r3_decode_from_byte_14);
    RUN_TEST(test_record_button_decodes_from_byte_15);
    RUN_TEST(test_dpad_southwest_decodes_to_down_and_left);
    RUN_TEST(test_dpad_southeast_decodes_to_down_and_right);
    return UNITY_END();
}
