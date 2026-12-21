#include <unity.h>
#include "noise.h"

void setUp() {}
void tearDown() {}

void test_lfsr_known_sequence()
{
    // Regression values: the firmware look depends on this exact sequence.
    Lfsr32 rng(21);
    const uint8_t expected[] = {80, 0, 0, 1, 236, 39, 176, 159};
    for (uint8_t value : expected)
        TEST_ASSERT_EQUAL_UINT8(value, rng.nextByte());
}

void test_lfsr_seed_zero_is_not_stuck()
{
    Lfsr32 rng(0);
    bool nonZero = false;
    for (int i = 0; i < 16; i++)
        nonZero |= rng.nextByte() != 0;
    TEST_ASSERT_TRUE(nonZero);
}

void test_lfsr_same_seed_same_sequence()
{
    Lfsr32 a(12345), b(12345);
    for (int i = 0; i < 100; i++)
        TEST_ASSERT_EQUAL_UINT8(a.nextByte(), b.nextByte());
}

void test_lfsr_bytes_are_roughly_uniform()
{
    Lfsr32 rng(7);
    uint32_t buckets[4] = {};
    for (int i = 0; i < 40000; i++)
        buckets[rng.nextByte() % 4]++;
    for (uint32_t count : buckets)
        TEST_ASSERT_UINT32_WITHIN(1000, 10000, count);
}

void test_noise_first_row_regression()
{
    Lfsr32 rng(21);
    PerlinNoise noise(rng, 20, 4);
    uint16_t row[20];
    noise.row(row);
    const uint16_t expected[20] = {2047, 2047, 2047, 2047, 2047, 2047, 2047, 2047, 2047, 2473,
                                   2957, 2815, 2047, 1278, 1136, 1620, 2047, 2047, 2047, 2047};
    TEST_ASSERT_EQUAL_UINT16_ARRAY(expected, row, 20);
}

void test_noise_values_stay_in_12_bits_for_all_cell_sizes()
{
    const uint8_t cellSizes[] = {0, 1, 2, 3, 4, 11, 42, 128, 255};
    for (uint8_t cell : cellSizes)
    {
        Lfsr32 rng(99);
        PerlinNoise noise(rng, 255, cell);
        uint16_t row[255];
        for (int frame = 0; frame < 600; frame++)
        {
            noise.advance(256);
            noise.row(row);
            for (uint16_t value : row)
                TEST_ASSERT_LESS_OR_EQUAL_UINT16(4095, value);
        }
    }
}

void test_noise_grid_nodes_are_mid_value()
{
    // Gradient noise is zero on grid nodes, which maps to the middle value 2047.
    Lfsr32 rng(5);
    PerlinNoise noise(rng, 99, 11);
    uint16_t row[99];
    noise.row(row); // y = 0 is a node row
    for (uint8_t x = 0; x < 99; x += 11)
        TEST_ASSERT_EQUAL_UINT16(2047, row[x]);
}

void test_noise_changes_smoothly_between_rows()
{
    Lfsr32 rng(3);
    PerlinNoise noise(rng, 99, 42);
    uint16_t previous[99], row[99];
    noise.row(previous);
    for (int frame = 0; frame < 500; frame++)
    {
        noise.advance(256);
        noise.row(row);
        for (int i = 0; i < 99; i++)
            TEST_ASSERT_INT_WITHIN(400, previous[i], row[i]);
        for (int i = 0; i < 99; i++)
            previous[i] = row[i];
    }
}

void test_noise_uses_full_range()
{
    Lfsr32 rng(1);
    PerlinNoise noise(rng, 99, 11);
    uint16_t row[99], lo = 4095, hi = 0;
    for (int frame = 0; frame < 2000; frame++)
    {
        noise.advance(256);
        noise.row(row);
        for (uint16_t v : row)
        {
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    }
    TEST_ASSERT_LESS_THAN_UINT16(600, lo);
    TEST_ASSERT_GREATER_THAN_UINT16(3500, hi);
}

void test_noise_small_steps_change_values_a_little()
{
    // 1/256 row per step: the values change by a few units only (of 4095).
    Lfsr32 rng(3);
    PerlinNoise noise(rng, 99, 11);
    uint16_t previous[99], row[99];
    noise.row(previous);
    for (int step = 0; step < 256 * 30; step++)
    {
        noise.advance(1);
        noise.row(row);
        for (int i = 0; i < 99; i++)
        {
            TEST_ASSERT_INT_WITHIN(8, previous[i], row[i]);
            previous[i] = row[i];
        }
    }
}

void test_noise_position_does_not_depend_on_step_size()
{
    Lfsr32 rngA(8), rngB(8);
    PerlinNoise a(rngA, 50, 11), b(rngB, 50, 11);
    for (int i = 0; i < 1000; i++)
        a.advance(7);
    b.advance(7000); // crosses several cells in one call
    uint16_t rowA[50], rowB[50];
    a.row(rowA);
    b.row(rowB);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(rowA, rowB, 50);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_lfsr_known_sequence);
    RUN_TEST(test_lfsr_seed_zero_is_not_stuck);
    RUN_TEST(test_lfsr_same_seed_same_sequence);
    RUN_TEST(test_lfsr_bytes_are_roughly_uniform);
    RUN_TEST(test_noise_first_row_regression);
    RUN_TEST(test_noise_values_stay_in_12_bits_for_all_cell_sizes);
    RUN_TEST(test_noise_grid_nodes_are_mid_value);
    RUN_TEST(test_noise_changes_smoothly_between_rows);
    RUN_TEST(test_noise_uses_full_range);
    RUN_TEST(test_noise_small_steps_change_values_a_little);
    RUN_TEST(test_noise_position_does_not_depend_on_step_size);
    return UNITY_END();
}
