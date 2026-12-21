#ifndef RANDOM_GENS
#define RANDOM_GENS

#include <stdlib.h>
#include "makroses.h"

/*
==========================================
One-dimensional random generators
==========================================
*/

class OneDimRandomGenerator
{
public:
    virtual ~OneDimRandomGenerator() {}
    virtual uint8 nextUint8() = 0;
};

/*
Linear-feedback shift register.
A zero state would never change, so seed 0 is replaced by 1.
*/
class LFSR32 : public OneDimRandomGenerator
{
public:
    LFSR32(uint8 seed);

    uint8 nextUint8();

private:
    uint32 state = 0;
};

/*
==========================================
Two-dimensional random generators
==========================================
*/

class TwoDimRandomGenerator
{
public:
    virtual ~TwoDimRandomGenerator() {}
    virtual void nextSequence(uint16 *ptr) = 0;
};

/*
Perlin Noise discrete implementation.

nextSequence() can be called infinitelly, so output resolution is [outResolution, inf]
Method accepts ptr for uint16 array and fills it with outResolution numbers.
cellSize must be >= 2 (smaller values are raised to 2); 4+ is recommended.

*/

class PerlinNoise : public TwoDimRandomGenerator
{
public:
    PerlinNoise(OneDimRandomGenerator *gen, uint8 outResolution, uint8 cellSize);
    ~PerlinNoise();

    // Owns heap buffers: not copyable.
    PerlinNoise(const PerlinNoise &) = delete;
    PerlinNoise &operator=(const PerlinNoise &) = delete;

    // main method, fills uint16 array with size outResolution
    void nextSequence(uint16 *ptr);

protected:
    inline void fillRandomAndShift();
    inline int16 caclulateInCell(uint8 ik, uint8 jk, uint8 cell);

private:
    OneDimRandomGenerator *gen = nullptr;
    uint8 outSize = 0, cellSize = 0, arraySize = 0, j = 0;

    // mappings from random int {0,1,2,3} to vector coordinates
    int16 ex[4] = {0, -1, 1, 0};
    int16 ey[4] = {-1, 0, 0, 1};

    uint8 *a0 = nullptr;
    uint8 *a1 = nullptr;
};

#endif
