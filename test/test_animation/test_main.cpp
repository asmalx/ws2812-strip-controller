#include <unity.h>
#include <string.h>
#include "animation.h"

void setUp() {}
void tearDown() {}

static constexpr uint8_t LEDS = 99;

// Indices in MODES.
static constexpr uint8_t CLOUD = 0;
static constexpr uint8_t BICOLOR = 1;
static constexpr uint8_t FIREWORKS = 2;

static uint32_t fnv1a(uint32_t hash, uint8_t byte)
{
    return (hash ^ byte) * 16777619u;
}

// Checksum of 500 frames, 200 ms apart, at the default speed (1 row per frame), in one mode.
static uint32_t renderHash(uint8_t mode, Settings s = Settings())
{
    s.setModesMask(1 << mode);
    s.setModePeriod(3600);
    s.setColorPeriod(6); // the checksums below were made with this colour time
    Animation a(LEDS, 21, 0);
    Rgb out[LEDS];
    uint32_t hash = 2166136261u;
    for (uint32_t frame = 0; frame < 500; frame++)
    {
        a.update(frame * 200, s);
        a.render(out);
        for (const Rgb &c : out)
        {
            hash = fnv1a(hash, c.r);
            hash = fnv1a(hash, c.g);
            hash = fnv1a(hash, c.b);
        }
    }
    return hash;
}

void test_render_regression()
{
    // If an intended change to an effect breaks this, update the values.
    TEST_ASSERT_EQUAL_HEX32(0xe40e31e0, renderHash(CLOUD));
    TEST_ASSERT_EQUAL_HEX32(0x9708de8e, renderHash(BICOLOR));
    // The old "saturation" mode: clouds without color spread, with pale areas.
    Settings saturation;
    saturation.setParam(CLOUD, 1, 0);
    saturation.setParam(CLOUD, 2, 100);
    TEST_ASSERT_EQUAL_HEX32(0xff47b8e7, renderHash(CLOUD, saturation));
}

void test_mode_table()
{
    TEST_ASSERT_EQUAL_STRING("clouds", MODES[CLOUD]->name);
    TEST_ASSERT_EQUAL_STRING("bicolor", MODES[BICOLOR]->name);
    TEST_ASSERT_EQUAL_STRING("fireworks", MODES[FIREWORKS]->name);
    for (uint8_t i = 0; i < MODE_COUNT; i++)
    {
        TEST_ASSERT_NOT_NULL(MODES[i]->render);
        TEST_ASSERT_GREATER_THAN(0, strlen(MODES[i]->name));
        for (uint8_t j = 0; j < i; j++)
            TEST_ASSERT_TRUE_MESSAGE(strcmp(MODES[i]->name, MODES[j]->name) != 0, "mode names must be unique");
    }
}

// Runs for every mode, also for new ones: with 1, 10 and 99 LEDs, and with the
// mode settings at default, min and max, a mode writes only ledCount colours.
void test_every_mode_writes_only_led_count_colors()
{
    const Rgb canary = {1, 2, 3};
    const uint8_t ledCounts[] = {1, 10, 99};
    for (uint8_t mode = 0; mode < MODE_COUNT; mode++)
        for (uint8_t n : ledCounts)
            for (int variant = 0; variant < 3; variant++) // default, min, max
            {
                Settings s;
                s.setModePeriod(3600);
                s.setModesMask(1L << mode);
                for (uint8_t i = 0; i < MAX_PARAMS && variant > 0; i++)
                    s.setParam(mode, i, variant == 1 ? -32768 : 32767);
                Animation a(n, 5, 0);
                Rgb out[100];
                out[n] = canary;
                for (uint32_t t = 0; t < 20000; t += 20)
                {
                    a.update(t, s);
                    a.render(out);
                }
                TEST_ASSERT_EQUAL_UINT8(mode, a.mode());
                TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&canary, &out[n], sizeof(Rgb), MODES[mode]->name);
            }
}

void test_next_enabled_mode()
{
    TEST_ASSERT_EQUAL_UINT8(1, nextEnabledMode(0, 0x07));
    TEST_ASSERT_EQUAL_UINT8(2, nextEnabledMode(1, 0x07));
    TEST_ASSERT_EQUAL_UINT8(0, nextEnabledMode(2, 0x07));
    TEST_ASSERT_EQUAL_UINT8(2, nextEnabledMode(0, 0x04));
    TEST_ASSERT_EQUAL_UINT8(0, nextEnabledMode(0, 0x01)); // only mode: stays
    TEST_ASSERT_EQUAL_UINT8(0, nextEnabledMode(2, 0x05)); // skips disabled mode 1
    TEST_ASSERT_EQUAL_UINT8(0, nextEnabledMode(1, 0x00)); // empty mask
}

void test_ease_in_out()
{
    TEST_ASSERT_EQUAL_UINT32(0, easeInOutQ16(0));
    TEST_ASSERT_EQUAL_UINT32(32768, easeInOutQ16(32768));
    TEST_ASSERT_EQUAL_UINT32(65536, easeInOutQ16(65536));
    uint32_t previous = 0;
    for (uint32_t p = 0; p <= 65536; p += 256)
    {
        const uint32_t value = easeInOutQ16(p);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(previous, value);
        previous = value;
    }
    TEST_ASSERT_LESS_THAN_UINT32(1000, easeInOutQ16(4096)); // slow start
}

void test_mode_switches_after_period()
{
    Settings s;
    s.setModesMask(0x07);
    s.setModePeriod(10);
    Animation a(LEDS, 1, 0);
    a.update(9999, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
    a.update(10000, s);
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode());
    a.update(20000, s);
    TEST_ASSERT_EQUAL_UINT8(FIREWORKS, a.mode());
    a.update(30000, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
}

void test_disabled_mode_is_left_at_once()
{
    Settings s;
    s.setModesMask(0x01);
    s.setModePeriod(3600);
    Animation a(LEDS, 1, 0);
    a.update(100, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
    s.setModesMask(0x04);
    a.update(200, s);
    TEST_ASSERT_EQUAL_UINT8(FIREWORKS, a.mode());
}

void test_shorter_mode_period_applies_at_once()
{
    Settings s;
    s.setModesMask(0x03);
    s.setModePeriod(3600);
    Animation a(LEDS, 1, 0);
    a.update(5000, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
    s.setModePeriod(5);
    a.update(5001, s);
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode());
}

void test_hue_reaches_target_in_one_period_for_long_periods()
{
    // The old drift had a speed limit, so periods above ~40 s were all the same.
    Settings s;
    s.setColorPeriod(1800);
    Animation a(LEDS, 4, 0);
    const uint16_t start = a.hue();

    a.update(1, s);
    a.update(900000, s); // half way: about half of the distance
    const uint16_t middle = a.hue();
    a.update(1799999, s);
    const uint16_t nearEnd = a.hue();
    a.update(1800000, s); // target reached, new transition starts
    const uint16_t target = a.hue();

    const int16_t total = hueDelta(start, target);
    TEST_ASSERT_INT_WITHIN(2, total / 2, hueDelta(start, middle));
    TEST_ASSERT_INT_WITHIN(1, total, hueDelta(start, nearEnd));
}

void test_hue_moves_smoothly()
{
    Settings s;
    s.setColorPeriod(6);
    Animation a(LEDS, 9, 0);
    uint16_t previous = a.hue();
    for (uint32_t t = 0; t < 60000; t += 20)
    {
        a.update(t, s);
        // At most 768 steps in 6 s: never more than ~8 steps per 20 ms.
        TEST_ASSERT_INT_WITHIN(8, 0, hueDelta(previous, a.hue()));
        previous = a.hue();
    }
}

void test_hue_handles_millis_wraparound()
{
    Settings s;
    s.setColorPeriod(10);
    const uint32_t start = 0xFFFFFFFFu - 4000;
    Animation a(LEDS, 2, start);
    uint16_t previous = a.hue();
    for (uint32_t step = 0; step < 1000; step++)
    {
        a.update(start + step * 10, s); // crosses 2^32
        TEST_ASSERT_INT_WITHIN(8, 0, hueDelta(previous, a.hue()));
        previous = a.hue();
    }
}

static bool isHueAtSomeBrightness(const Rgb &c, uint16_t hue)
{
    for (int val = 0; val <= 255; val++)
    {
        const Rgb e = hsvToRgb(hue, 255, (uint8_t)val);
        if (e.r == c.r && e.g == c.g && e.b == c.b)
            return true;
    }
    return false;
}

void test_bicolor_uses_only_two_hues()
{
    Settings s;
    s.setModesMask(1 << BICOLOR);
    s.setColorPeriod(1800);
    Animation a(LEDS, 11, 0);
    a.update(0, s);
    Rgb out[LEDS];
    a.render(out);
    const uint16_t complement = wrapHue(a.hue() + HUE_STEPS / 2);
    for (const Rgb &c : out)
        TEST_ASSERT_TRUE(isHueAtSomeBrightness(c, a.hue()) || isHueAtSomeBrightness(c, complement));
}

void test_rows_are_exposed_for_prototyping()
{
    Animation a(LEDS, 21, 0);
    Rgb out[LEDS];
    a.render(out);
    TEST_ASSERT_EQUAL_UINT8(LEDS, a.ledCount());
    uint32_t sum = 0;
    for (uint8_t i = 0; i < LEDS; i++)
    {
        TEST_ASSERT_LESS_OR_EQUAL_UINT16(4095, a.coarseRow()[i]);
        TEST_ASSERT_LESS_OR_EQUAL_UINT16(4095, a.fineRow()[i]);
        sum += a.coarseRow()[i] + a.fineRow()[i];
    }
    TEST_ASSERT_GREATER_THAN_UINT32(0, sum);
}

static void rowsAfter(Animation &a, uint16_t *coarse)
{
    Rgb out[LEDS];
    a.render(out);
    for (uint8_t i = 0; i < LEDS; i++)
        coarse[i] = a.coarseRow()[i];
}

void test_noise_position_depends_on_time_only()
{
    Settings s;
    s.setParam(0, 0, 137); // cloud speed
    Animation often(LEDS, 6, 0), once(LEDS, 6, 0);
    for (uint32_t t = 0; t <= 59997; t += 7) // updates at any rate
        often.update(t, s);
    for (uint32_t t = 0; t <= 59997; t += 700)
        once.update(t, s);
    once.update(59997, s); // the same end time
    uint16_t a[LEDS], b[LEDS];
    rowsAfter(often, a);
    rowsAfter(once, b);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(a, b, LEDS);
}

void test_long_stop_does_not_jump()
{
    // After a stop of 1 hour, the noise moves as for 1 second only.
    Settings s;
    s.setParam(0, 0, 5000); // cloud speed, max
    Animation stopped(LEDS, 6, 0), normal(LEDS, 6, 0);
    stopped.update(3600000, s);
    normal.update(1000, s);
    uint16_t a[LEDS], b[LEDS];
    rowsAfter(stopped, a);
    rowsAfter(normal, b);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(b, a, LEDS);
}

void test_noise_speed_comes_from_the_mode()
{
    Settings s;
    s.setParam(0, 0, 1234);
    TEST_ASSERT_EQUAL_INT16(1234, noiseSpeed(0, s.params[0]));
    TEST_ASSERT_EQUAL_INT16(DEFAULT_NOISE_SPEED, noiseSpeed(3, s.params[3])); // fireworks: no speed setting

    // A slower cloud moves the noise less.
    Settings slow;
    slow.setParam(0, 0, 100);
    Animation fast(LEDS, 6, 0), slowAnim(LEDS, 6, 0);
    fast.update(1000, s);
    slowAnim.update(1000, slow);
    uint16_t a[LEDS], b[LEDS];
    rowsAfter(fast, a);
    rowsAfter(slowAnim, b);
    TEST_ASSERT_FALSE(memcmp(a, b, sizeof(a)) == 0);
}

// Mode settings with random variation: the cycle starts every mode in turn.
static void cycleAll(uint8_t variation, void (*check)(uint8_t mode, const int16_t *params, const Settings &s))
{
    Settings s;
    s.setModesMask((1L << MODE_COUNT) - 1);
    s.setModePeriod(1);
    s.setVariation(variation);
    Animation a(LEDS, 3, 0);
    for (uint32_t t = 1000; t <= 3 * MODE_COUNT * 1000UL; t += 1000)
    {
        a.update(t, s);
        check(a.mode(), a.params(), s);
    }
}

void test_no_variation_keeps_the_user_settings()
{
    cycleAll(0, [](uint8_t mode, const int16_t *params, const Settings &s) {
        TEST_ASSERT_EQUAL_INT16_ARRAY(s.params[mode], params, MAX_PARAMS);
    });
}

void test_full_variation_stays_in_the_random_range()
{
    static uint16_t changed;
    changed = 0;
    cycleAll(100, [](uint8_t mode, const int16_t *params, const Settings &s) {
        for (uint8_t i = 0; i < MAX_PARAMS && MODES[mode]->params[i].name; i++)
        {
            const Param &p = MODES[mode]->params[i];
            const bool whole = p.randomMin == 0 && p.randomMax == 0;
            TEST_ASSERT_TRUE_MESSAGE(params[i] >= (whole ? p.min : p.randomMin), MODES[mode]->name);
            TEST_ASSERT_TRUE_MESSAGE(params[i] <= (whole ? p.max : p.randomMax), MODES[mode]->name);
            if (params[i] != s.params[mode][i])
                changed++;
        }
    });
    TEST_ASSERT_GREATER_THAN(20, changed);
}

void test_vary_param_moves_part_of_the_way()
{
    const Param p = {"x", 0, 1000, 500, 0, 0, 100, 200};
    Lfsr32 rng(9);
    for (int k = 0; k < 50; k++)
    {
        const int16_t v = varyParam(p, 500, 50, rng); // half way from 500 to 100..200
        TEST_ASSERT_TRUE(v >= 300 && v <= 350);
    }
    TEST_ASSERT_EQUAL_INT16(500, varyParam(p, 500, 0, rng));
}

void test_show_and_slider_use_the_user_settings()
{
    Settings s;
    s.setModesMask(0x03);
    s.setModePeriod(1);
    s.setVariation(100);
    Animation a(LEDS, 3, 0);
    a.update(1000, s); // the cycle starts bicolor with random settings
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode());
    s.setParam(BICOLOR, 1, 1234); // the user moves one slider
    a.update(1100, s);
    TEST_ASSERT_EQUAL_INT16(1234, a.params()[1]);
    a.show(CLOUD); // "Show": the user settings, no variation
    a.update(1200, s);
    TEST_ASSERT_EQUAL_INT16_ARRAY(s.params[CLOUD], a.params(), MAX_PARAMS);
}

void test_next_starts_the_next_mode_with_variation()
{
    Settings s;
    s.setModesMask(0x05); // clouds and fireworks
    s.setModePeriod(3600);
    s.setVariation(100);
    Animation a(LEDS, 4, 0);
    a.update(100, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
    a.next();
    a.update(200, s);
    TEST_ASSERT_EQUAL_UINT8(FIREWORKS, a.mode());
    TEST_ASSERT_FALSE(memcmp(s.params[FIREWORKS], a.params(), sizeof(int16_t) * MAX_PARAMS) == 0);
    a.update(3600050, s); // the mode time started again at the press (100 ms)
    TEST_ASSERT_EQUAL_UINT8(FIREWORKS, a.mode());
    a.next(); // back to the first checked mode
    a.update(3600200, s);
    TEST_ASSERT_EQUAL_UINT8(CLOUD, a.mode());
}

void test_show_starts_a_mode_at_once()
{
    Settings s;
    s.setModesMask(0x03);
    s.setModePeriod(3600);
    Animation a(LEDS, 1, 0);
    a.update(100, s);
    a.show(BICOLOR);
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode());
    a.update(200, s);
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode()); // stays: the period starts again
    a.show(MODE_COUNT);                         // unknown: no change
    TEST_ASSERT_EQUAL_UINT8(BICOLOR, a.mode());
}

void test_render_clears_the_strip_first()
{
    // A mode only adds light; old colours must not stay.
    Settings s;
    s.setModesMask(1 << 3); // the first effect after the 3 noise modes
    Animation a(LEDS, 1, 0);
    Rgb out[LEDS];
    for (Rgb &c : out)
        c = {9, 9, 9};
    a.update(0, s);
    a.render(out); // first frame: nothing drawn yet in fireworks
    for (const Rgb &c : out)
        TEST_ASSERT_TRUE(c.r == 0 && c.g == 0 && c.b == 0);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_render_regression);
    RUN_TEST(test_mode_table);
    RUN_TEST(test_every_mode_writes_only_led_count_colors);
    RUN_TEST(test_next_enabled_mode);
    RUN_TEST(test_ease_in_out);
    RUN_TEST(test_mode_switches_after_period);
    RUN_TEST(test_disabled_mode_is_left_at_once);
    RUN_TEST(test_shorter_mode_period_applies_at_once);
    RUN_TEST(test_hue_reaches_target_in_one_period_for_long_periods);
    RUN_TEST(test_hue_moves_smoothly);
    RUN_TEST(test_hue_handles_millis_wraparound);
    RUN_TEST(test_bicolor_uses_only_two_hues);
    RUN_TEST(test_rows_are_exposed_for_prototyping);
    RUN_TEST(test_noise_position_depends_on_time_only);
    RUN_TEST(test_long_stop_does_not_jump);
    RUN_TEST(test_noise_speed_comes_from_the_mode);
    RUN_TEST(test_no_variation_keeps_the_user_settings);
    RUN_TEST(test_full_variation_stays_in_the_random_range);
    RUN_TEST(test_vary_param_moves_part_of_the_way);
    RUN_TEST(test_show_and_slider_use_the_user_settings);
    RUN_TEST(test_next_starts_the_next_mode_with_variation);
    RUN_TEST(test_show_starts_a_mode_at_once);
    RUN_TEST(test_render_clears_the_strip_first);
    return UNITY_END();
}
