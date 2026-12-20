#include <stdlib.h>
#include "makroses.h"

// #include "Arduino.h"

#ifndef RANDOM_GENS
#define RANDOM_GENS

/*
==========================================
One-dimensional random generators
==========================================
*/

class OneDimRandomGenerator
{
public:
    virtual uint8 nextUint8() = 0;
};

/*
Linear-feedback shift register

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
    virtual void nextSequence(uint16 *ptr) = 0;
    virtual void nextSequenceInterpolated(uint16 *ptr, uint8 subPosition) = 0;
};

/*
Perlin Noise discrete implementation.

nextSequence() can be called infinitelly, so output resolution is [outResolution, inf]
Method accepts ptr for uint16 array and fills it with outResolution numbers.

*/

class PerlinNoise : public TwoDimRandomGenerator
{
public:
    PerlinNoise(OneDimRandomGenerator *gen, uint8 outResolution, uint8 cellSize);

    // main method, fills uint16 array with size outResolution
    void nextSequence(uint16 *ptr);

    /*
     aux method, fills uint16 array with size outResolution.
      There are 256 steps, where 0 returns current position, 255 is equivalent to nextSequence method.
      Note, that interpolation happens nside one cell, so after reaching 254 - call nextSequence and start from 0
    */
    void nextSequenceInterpolated(uint16 *ptr, uint8 subPosition);

protected:
    inline void fillRandomAndShift();
    inline int16 caclulateInCell(uint8 ik, uint8 jk, uint8 cell);

private:
    OneDimRandomGenerator *gen = nullptr;
    uint8 outSize = 0, cellSize = 0, arraySize = 0, j = 0;

    // mappings from random int {0,1,2,3} to vector coordinates
    int16 ex[4] = {0, -1, 1, 0};
    int16 ey[4] = {-1, 0, 0, 1};

    uint8 *a0;
    uint8 *a1;
};

#endif
