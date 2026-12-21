#include <unity.h>
#include "color.h"

void setUp() {}
void tearDown() {}

static void assertRgb(uint8_t r, uint8_t g, uint8_t b, Rgb c)
{
    TEST_ASSERT_EQUAL_UINT8(r, c.r);
    TEST_ASSERT_EQUAL_UINT8(g, c.g);
    TEST_ASSERT_EQUAL_UINT8(b, c.b);
}

void test_primary_and_secondary_colors()
{
    assertRgb(255, 0, 0, hsvToRgb(0, 255, 255));      // red
    assertRgb(255, 255, 0, hsvToRgb(255, 255, 255));  // yellow (end of sector 0)
    assertRgb(0, 255, 0, hsvToRgb(512, 255, 255));    // green
    assertRgb(0, 0, 255, hsvToRgb(1024, 255, 255));   // blue
    assertRgb(255, 0, 255, hsvToRgb(1280, 255, 255)); // magenta
}

void test_zero_saturation_is_gray()
{
    for (uint16_t hue = 0; hue < HUE_STEPS; hue += 97)
        assertRgb(77, 77, 77, hsvToRgb(hue, 0, 77));
}

void test_zero_value_is_black()
{
    for (uint16_t hue = 0; hue < HUE_STEPS; hue += 97)
        assertRgb(0, 0, 0, hsvToRgb(hue, 255, 0));
}

void test_hue_wheel_is_continuous()
{
    // Neighbour hues never differ by more than a few steps on any channel,
    // including the wrap from 1535 back to 0.
    for (uint16_t hue = 0; hue < HUE_STEPS; hue++)
    {
        const Rgb a = hsvToRgb(hue, 255, 255);
        const Rgb b = hsvToRgb((uint16_t)((hue + 1) % HUE_STEPS), 255, 255);
        TEST_ASSERT_INT_WITHIN(2, a.r, b.r);
        TEST_ASSERT_INT_WITHIN(2, a.g, b.g);
        TEST_ASSERT_INT_WITHIN(2, a.b, b.b);
    }
}

void test_full_saturation_keeps_one_channel_at_value()
{
    for (uint16_t hue = 0; hue < HUE_STEPS; hue += 13)
    {
        const Rgb c = hsvToRgb(hue, 255, 200);
        const uint8_t maxChannel = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
        const uint8_t minChannel = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b);
        TEST_ASSERT_EQUAL_UINT8(200, maxChannel);
        TEST_ASSERT_EQUAL_UINT8(0, minChannel);
    }
}

void test_matches_the_formula_with_divisions()
{
    // hsvToRgb() replaces "/ 255" by shifts. Compare with the plain formula for
    // every sat, val and position in the sector. Sector 0 gives (val, t, p),
    // sector 3 gives (p, q, val), so all three channels are checked.
    for (uint16_t sat = 1; sat < 256; sat++)
        for (uint16_t val = 0; val < 256; val++)
            for (uint16_t frac = 0; frac < 256; frac++)
            {
                const uint8_t p = (uint8_t)(val * (255 - sat) / 255);
                const uint8_t q = (uint8_t)(val * (255 - sat * frac / 255) / 255);
                const uint8_t t = (uint8_t)(val * (255 - sat * (255 - frac) / 255) / 255);
                const Rgb a = hsvToRgb(frac, (uint8_t)sat, (uint8_t)val);
                const Rgb b = hsvToRgb((uint16_t)(768 + frac), (uint8_t)sat, (uint8_t)val);
                if (a.g != t || a.b != p || b.r != p || b.g != q)
                    TEST_FAIL_MESSAGE("hsvToRgb differs from the formula with divisions");
            }
}

void test_wrap_hue()
{
    TEST_ASSERT_EQUAL_UINT16(0, wrapHue(0));
    TEST_ASSERT_EQUAL_UINT16(1535, wrapHue(1535));
    TEST_ASSERT_EQUAL_UINT16(0, wrapHue(1536));
    TEST_ASSERT_EQUAL_UINT16(1535, wrapHue(-1));
    TEST_ASSERT_EQUAL_UINT16(100, wrapHue(100 + 3 * 1536));
    TEST_ASSERT_EQUAL_UINT16(100, wrapHue(100 - 3 * 1536));
}

void test_hue_delta_takes_shorter_way()
{
    TEST_ASSERT_EQUAL_INT16(10, hueDelta(100, 110));
    TEST_ASSERT_EQUAL_INT16(-10, hueDelta(110, 100));
    TEST_ASSERT_EQUAL_INT16(20, hueDelta(1530, 14));  // across 0, forwards
    TEST_ASSERT_EQUAL_INT16(-20, hueDelta(14, 1530)); // across 0, backwards
    TEST_ASSERT_EQUAL_INT16(768, hueDelta(0, 768));   // exactly opposite
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_primary_and_secondary_colors);
    RUN_TEST(test_zero_saturation_is_gray);
    RUN_TEST(test_zero_value_is_black);
    RUN_TEST(test_hue_wheel_is_continuous);
    RUN_TEST(test_full_saturation_keeps_one_channel_at_value);
    RUN_TEST(test_matches_the_formula_with_divisions);
    RUN_TEST(test_wrap_hue);
    RUN_TEST(test_hue_delta_takes_shorter_way);
    return UNITY_END();
}
