#include <unity.h>
#include "modes.h"
#include "settings.h"

void setUp() {}
void tearDown() {}

void test_defaults()
{
    Settings s;
    TEST_ASSERT_EQUAL_UINT16(300, s.colorPeriodSec);
    TEST_ASSERT_EQUAL_UINT16(6000, s.modePeriodSec);
    TEST_ASSERT_EQUAL_UINT32((1UL << MODE_COUNT) - 1, s.modesMask); // all modes
}

void test_noise_speed_is_a_mode_setting()
{
    // Each noise mode has its own speed: setting 0, 0.01..50 rows/s, default 5.
    Settings s;
    for (uint8_t m = 0; m < 2; m++) // clouds, bicolor
    {
        const Param &p = MODES[m]->params[0];
        TEST_ASSERT_TRUE(p.flags & PARAM_NOISE_SPEED);
        TEST_ASSERT_TRUE(p.flags & PARAM_LOG);
        TEST_ASSERT_EQUAL_INT16(500, s.params[m][0]);
    }
    s.setParam(0, 0, 0);
    TEST_ASSERT_EQUAL_INT16(1, s.params[0][0]);
    s.setParam(0, 0, 100000);
    TEST_ASSERT_EQUAL_INT16(5000, s.params[0][0]);
    TEST_ASSERT_EQUAL_INT16(500, s.params[1][0]); // the other modes do not change
}

void test_periods_are_clamped()
{
    Settings s;
    s.setColorPeriod(0);
    TEST_ASSERT_EQUAL_UINT16(1, s.colorPeriodSec);
    s.setColorPeriod(100000);
    TEST_ASSERT_EQUAL_UINT16(1800, s.colorPeriodSec);
    s.setModePeriod(-1);
    TEST_ASSERT_EQUAL_UINT16(1, s.modePeriodSec);
    s.setModePeriod(70000); // more than uint16 max: must not wrap around
    TEST_ASSERT_EQUAL_UINT16(7200, s.modePeriodSec);
}

void test_modes_mask_never_empty()
{
    Settings s;
    const uint32_t all = (1UL << MODE_COUNT) - 1;
    s.setModesMask(0);
    TEST_ASSERT_EQUAL_UINT32(1, s.modesMask);
    s.setModesMask(6);
    TEST_ASSERT_EQUAL_UINT32(6, s.modesMask);
    s.setModesMask(0x7FFFFFFF);
    TEST_ASSERT_EQUAL_UINT32(all, s.modesMask);
    s.setModesMask(-3);
    TEST_ASSERT_EQUAL_UINT32(1, s.modesMask);
    s.setModesMask(1L << MODE_COUNT); // only an unknown mode
    TEST_ASSERT_EQUAL_UINT32(1, s.modesMask);
}

void test_mode_params_have_defaults_and_limits()
{
    Settings s;
    for (uint8_t m = 0; m < MODE_COUNT; m++)
        for (uint8_t i = 0; i < MAX_PARAMS && MODES[m]->params[i].name; i++)
        {
            const Param &p = MODES[m]->params[i];
            TEST_ASSERT_TRUE_MESSAGE(p.min <= p.standard && p.standard <= p.max, MODES[m]->name);
            if (p.randomMin || p.randomMax) // the random range is inside min..max
                TEST_ASSERT_TRUE_MESSAGE(p.min <= p.randomMin && p.randomMin <= p.randomMax && p.randomMax <= p.max,
                                         MODES[m]->name);
            TEST_ASSERT_EQUAL_INT16(p.standard, s.params[m][i]);
            s.setParam(m, i, -100000);
            TEST_ASSERT_EQUAL_INT16(p.min, s.params[m][i]);
            s.setParam(m, i, 100000);
            TEST_ASSERT_EQUAL_INT16(p.max, s.params[m][i]);
        }
}

void test_variation_is_clamped()
{
    Settings s;
    TEST_ASSERT_EQUAL_UINT8(0, s.variation);
    s.setVariation(150);
    TEST_ASSERT_EQUAL_UINT8(100, s.variation);
    s.setVariation(-5);
    TEST_ASSERT_EQUAL_UINT8(0, s.variation);
}

void test_unknown_params_are_ignored()
{
    Settings s;
    const Settings before = s;
    s.setParam(MODE_COUNT, 0, 5);
    s.setParam(0, MAX_PARAMS, 5);
    s.setParam(0, 3, 5); // "cloud" has 2 settings only
    TEST_ASSERT_EQUAL_MEMORY(&before, &s, sizeof(Settings));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_defaults);
    RUN_TEST(test_noise_speed_is_a_mode_setting);
    RUN_TEST(test_periods_are_clamped);
    RUN_TEST(test_modes_mask_never_empty);
    RUN_TEST(test_mode_params_have_defaults_and_limits);
    RUN_TEST(test_variation_is_clamped);
    RUN_TEST(test_unknown_params_are_ignored);
    return UNITY_END();
}
