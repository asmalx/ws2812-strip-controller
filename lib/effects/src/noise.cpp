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

namespace
{
// Dot product of a unit gradient (direction 0..3: down, left, right, up) and (dx, dy).
int32_t dot(uint8_t direction, int32_t dx, int32_t dy)
{
    switch (direction)
    {
    case 0: return -dy;
    case 1: return -dx;
    case 2: return dx;
    default: return dy;
    }
}

// Smoothstep 3t^2 - 2t^3, t in Q12 (0..4096). Its slope is 0 at both ends, so the
// noise has no sharp corners at cell borders. Every product fits in 32 bits.
int32_t fade(int32_t t)
{
    const int32_t t2 = (t * t) >> 12;
    return (t2 * (3 * PerlinNoise::ONE - 2 * t)) >> 12;
}

// a + (b - a) * t, with t in Q12 (0..4096). The values stay below 2^13,
// so the product fits in 32 bits.
int32_t lerp(int32_t a, int32_t b, int32_t t)
{
    return a + (((b - a) * t) >> 12);
}
} // namespace

PerlinNoise::PerlinNoise(Lfsr32 &rng, uint8_t width, uint8_t cellSize)
    : rng_(rng),
      width_(width),
      cellSize_(cellSize < 2 ? 2 : cellSize),
      nodeCount_((uint8_t)(width_ / cellSize_ + 2))
{
    shiftNodes();
    shiftNodes();
}

void PerlinNoise::advance(uint32_t q8Rows)
{
    yQ8_ += q8Rows;
    const uint32_t cellQ8 = (uint32_t)cellSize_ * 256;
    while (yQ8_ >= cellQ8)
    {
        shiftNodes();
        yQ8_ -= cellQ8;
    }
}

void PerlinNoise::row(uint16_t *out) const
{
    const int32_t v = (int32_t)((yQ8_ << 4) / cellSize_); // Q8 rows -> Q12 cells
    const int32_t fadeV = fade(v);
    // u = x * ONE / cellSize, made by steps without a division per LED
    // (the ESP8266 has no hardware divider): quotient + remainder, exact.
    const int32_t uStep = ONE / cellSize_;
    const uint16_t remStep = ONE % cellSize_;
    uint8_t x = 0, cell = 0;
    uint16_t rem = 0;
    int32_t u = 0;
    for (uint8_t i = 0; i < width_; i++)
    {
        out[i] = valueAt(u, v, fadeV, cell);
        if (++x == cellSize_)
        {
            x = 0;
            cell++;
            u = 0;
            rem = 0;
            continue;
        }
        u += uStep;
        rem += remStep;
        if (rem >= cellSize_)
        {
            rem -= cellSize_;
            u++;
        }
    }
}

void PerlinNoise::shiftNodes()
{
    for (uint8_t i = 0; i < nodeCount_; i++)
    {
        a0_[i] = a1_[i];
        a1_[i] = rng_.nextByte() % 4;
    }
}

uint16_t PerlinNoise::valueAt(int32_t u, int32_t v, int32_t fadeV, uint8_t cell) const
{
    // Dot products: corner gradient . (point - corner). Each is -ONE..ONE.
    const int32_t bottom0 = dot(a0_[cell], u, v);
    const int32_t bottom1 = dot(a0_[cell + 1], u - ONE, v);
    const int32_t top0 = dot(a1_[cell], u, v - ONE);
    const int32_t top1 = dot(a1_[cell + 1], u - ONE, v - ONE);

    // Interpolate along X, then along Y, with the fade curve as weight.
    const int32_t fadeU = fade(u);
    const int32_t bottom = lerp(bottom0, bottom1, fadeU);
    const int32_t top = lerp(top0, top1, fadeU);
    const int32_t c = lerp(bottom, top, fadeV);

    // c is about -ONE/2..ONE/2 in practice: scale by 8/9 (3641/4096) and centre on 2047.
    int32_t out = 2047 + ((c * 3641) >> 12);
    if (out < 0)
        out = 0;
    if (out > 4095)
        out = 4095;
    return (uint16_t)out;
}
