#include <unity.h>
#include "modes.h"
#include "settings.h"

void setUp() {}
void tearDown() {}

void test_defaults()
{
    Settings s;
    TEST_ASSERT_EQUAL_UINT8(5, s.frameRateHz);
    TEST_ASSERT_EQUAL_UINT16(6, s.colorPeriodSec);
    TEST_ASSERT_EQUAL_UINT16(10, s.modePeriodSec);
    TEST_ASSERT_EQUAL_UINT8(1, s.modesMask);
}

void test_frame_rate_is_clamped()
{
    Settings s;
    s.setFrameRate(0);
    TEST_ASSERT_EQUAL_UINT8(5, s.frameRateHz);
    s.setFrameRate(60);
    TEST_ASSERT_EQUAL_UINT8(60, s.frameRateHz);
    s.setFrameRate(1000);
    TEST_ASSERT_EQUAL_UINT8(255, s.frameRateHz);
    s.setFrameRate(-7);
    TEST_ASSERT_EQUAL_UINT8(5, s.frameRateHz);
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
    TEST_ASSERT_EQUAL_UINT16(3600, s.modePeriodSec);
}

void test_modes_mask_never_empty()
{
    Settings s;
    s.setModesMask(0);
    TEST_ASSERT_EQUAL_UINT8(1, s.modesMask);
    s.setModesMask(6);
    TEST_ASSERT_EQUAL_UINT8(6, s.modesMask);
    s.setModesMask(255);
    TEST_ASSERT_EQUAL_UINT8(7, s.modesMask);
    s.setModesMask(-3);
    TEST_ASSERT_EQUAL_UINT8(1, s.modesMask);
    s.setModesMask(1 << MODE_COUNT); // only an unknown mode
    TEST_ASSERT_EQUAL_UINT8(1, s.modesMask);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_defaults);
    RUN_TEST(test_frame_rate_is_clamped);
    RUN_TEST(test_periods_are_clamped);
    RUN_TEST(test_modes_mask_never_empty);
    return UNITY_END();
}
