#include "noise.h"

Lfsr32::Lfsr32(uint32_t seed) : state_(seed ? seed : 1)
{
}

uint8_t Lfsr32::nextByte()
{
    // Taps 32, 31, 30, 28, 26, 1 (bits 31, 30, 29, 27, 25, 0).
    uint8_t x = 0;
    for (uint8_t i = 0; i < 8; i++)
    {
        const uint32_t bit = ((state_ >> 31) ^ (state_ >> 30) ^ (state_ >> 29) ^
                              (state_ >> 27) ^ (state_ >> 25) ^ state_) & 1u;
        state_ = (bit << 31) | (state_ >> 1);
        x = (uint8_t)((x << 1) | (state_ & 1u));
    }
    return x;
}

PerlinNoise::PerlinNoise(Lfsr32 &rng, uint8_t width, uint8_t cellSize)
    : rng_(rng), width_(width), cellSize_(cellSize < 2 ? 2 : cellSize)
{
    nodeCount_ = width_ / cellSize_ + 2;

    // Scale gradients so that a dot product fills a 15-bit range in any cell size.
    const int16_t scale = (int16_t)((1 << 15) / cellSize_);
    const int16_t gx[4] = {0, (int16_t)-scale, scale, 0};
    const int16_t gy[4] = {(int16_t)-scale, 0, 0, scale};
    for (uint8_t i = 0; i < 4; i++)
    {
        gx_[i] = gx[i];
        gy_[i] = gy[i];
    }

    shiftNodes();
    shiftNodes();
}

void PerlinNoise::nextRow(uint16_t *out)
{
    // Past the top of the cell: move one cell up. y = 0 of the new cell is
    // the same row as y = cellSize of the old one, so continue from y = 1.
    if (y_ > cellSize_)
    {
        shiftNodes();
        y_ = 1;
    }

    for (uint8_t i = 0; i < width_; i++)
        out[i] = valueAt(i % cellSize_, y_, i / cellSize_);
    y_++;
}

void PerlinNoise::shiftNodes()
{
    for (uint8_t i = 0; i < nodeCount_; i++)
    {
        a0_[i] = a1_[i];
        a1_[i] = rng_.nextByte() % 4;
    }
}

uint16_t PerlinNoise::valueAt(uint8_t x, uint8_t y, uint8_t cell) const
{
    const int32_t n = cellSize_;

    // Dot products: corner gradient . (point - corner).
    const int32_t top0 = gx_[a1_[cell]] * x + gy_[a1_[cell]] * (y - n);
    const int32_t top1 = gx_[a1_[cell + 1]] * (x - n) + gy_[a1_[cell + 1]] * (y - n);
    const int32_t bottom0 = gx_[a0_[cell]] * x + gy_[a0_[cell]] * y;
    const int32_t bottom1 = gx_[a0_[cell + 1]] * (x - n) + gy_[a0_[cell + 1]] * y;

    // Interpolate along X, then along Y.
    const int32_t bottom = bottom0 * (n - x) + bottom1 * x;
    const int32_t top = top0 * (n - x) + top1 * x;
    const int32_t c = (bottom * (n - y) + top * y) / n / n;

    // c is about +-(9 * 2048): shift and scale into 0..4095.
    int32_t out = (c + 9 * 2047) / 9;
    if (out < 0)
        out = 0;
    if (out > 4095)
        out = 4095;
    return (uint16_t)out;
}
