#pragma once
#include <stdint.h>

// 32-bit linear-feedback shift register: a small, fast pseudo-random source.
class Lfsr32
{
public:
    // Seed 0 would lock the register at zero, so it is replaced by 1.
    explicit Lfsr32(uint32_t seed);

    uint8_t nextByte();

private:
    uint32_t state_;
};

/*
Discrete 2-D Perlin (gradient) noise, produced one row at a time.

X is the LED index, Y is time: every nextRow() call returns the next row,
so the pattern slides smoothly along the strip.

The grid has one random gradient per node, in one of 4 directions:
up, down, left or right. In a cell, each output value is:
  1. the dot product of every corner gradient and the vector from that
     corner to the point;
  2. a linear interpolation of the 4 products along X, then along Y;
  3. a rescale into 0..4095 (12 bits).

    a1[cell]                a1[cell+1]      <- next row of nodes (y = cellSize)
       +------------------------+
       |           .            |
       | . . . . . o (x, y)     |
       |           .            |
       +------------------------+
    a0[cell]                a0[cell+1]      <- current row of nodes (y = 0)

When y goes past the top of the cell, a1 becomes a0 and a new random row
goes into a1.
*/
class PerlinNoise
{
public:
    static constexpr uint8_t MAX_NODES = 255 / 2 + 2;

    // width: number of output values per row.
    // cellSize: distance between grid nodes, in LEDs. Values below 2 become 2;
    // 4 or more gives the full output range.
    PerlinNoise(Lfsr32 &rng, uint8_t width, uint8_t cellSize);

    // Write the next row of 'width' values (0..4095) to out.
    void nextRow(uint16_t *out);

private:
    void shiftNodes();
    int32_t dot(uint8_t direction, int32_t dx, int32_t dy) const;
    uint16_t valueAt(uint8_t x, uint8_t y, uint8_t cell) const;

    Lfsr32 &rng_;
    uint8_t width_;
    uint8_t cellSize_;
    uint8_t nodeCount_;
    uint8_t y_ = 0;
    int32_t gradientLength_; // so that a dot product fills a 15-bit range

    uint8_t a0_[MAX_NODES]; // gradient directions of the current node row
    uint8_t a1_[MAX_NODES]; // gradient directions of the next node row
};
