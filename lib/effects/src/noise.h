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
Discrete 2-D Perlin (gradient) noise, integer maths only.

X is the LED index. Y is time: advance() moves along Y in steps of 1/256 row,
so the pattern slides smoothly along the strip, also at very low speeds.

The grid has one random gradient per node, in one of 4 directions:
up, down, left or right. In a cell, each output value is:
  1. the dot product of every corner gradient and the vector from that
     corner to the point;
  2. an interpolation of the 4 products along X, then along Y. The weights
     use a smoothstep "fade" curve, so the pattern has no corners at cell borders;
  3. a rescale into 0..4095 (12 bits).
Positions in a cell are fixed point: 0..4096 means 0..1 cell (Q12).

    a1[cell]                a1[cell+1]      <- next row of nodes (v = 1)
       +------------------------+
       |           .            |
       | . . . . . o (u, v)     |
       |           .            |
       +------------------------+
    a0[cell]                a0[cell+1]      <- current row of nodes (v = 0)

When Y goes past the top of the cell, a1 becomes a0 and a new random row
goes into a1.
*/
class PerlinNoise
{
public:
    static constexpr uint8_t MAX_NODES = 255 / 2 + 2;
    static constexpr int32_t ONE = 4096; // 1.0 in Q12

    // width: number of output values per row.
    // cellSize: distance between grid nodes, in LEDs and in rows. Values below 2 become 2.
    PerlinNoise(Lfsr32 &rng, uint8_t width, uint8_t cellSize);

    // Move along Y by q8Rows / 256 rows.
    void advance(uint32_t q8Rows);

    // Write the 'width' values (0..4095) of the current row to out.
    void row(uint16_t *out) const;

private:
    void shiftNodes();
    uint16_t valueAt(int32_t u, int32_t v, int32_t fadeV, uint8_t cell) const;

    Lfsr32 &rng_;
    uint8_t width_;
    uint8_t cellSize_;
    uint8_t nodeCount_;
    uint32_t yQ8_ = 0; // position in the current cell row, in 1/256 rows: 0 .. cellSize*256-1

    uint8_t a0_[MAX_NODES]; // gradient directions of the current node row
    uint8_t a1_[MAX_NODES]; // gradient directions of the next node row
};
