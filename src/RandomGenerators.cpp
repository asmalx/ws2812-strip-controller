#include "RandomGenerators.h"

/*
===================================================
One-dimensional random generators implementations
===================================================
*/
/*
Linear-feedback shift register

*/

LFSR32::LFSR32(uint8 seed)
{
	this->state |= seed;
};

uint8 LFSR32::nextUint8()
{
	uint8 x = 0;
	for (uint8 i = 0; i < 8; i++)
	{
		state = ((((state >> 31) ^ (state >> 30) ^ (state >> 29) ^ (state >> 27) ^ (state >> 25) ^ state) & 0x00000001) << 31) | (state >> 1);
		x = (x << 1) | (state & 0x00000001);
	}
	return x;
};

/*
===================================================
Two-dimensional random generators implementations
===================================================
*/

/*
Perlin Noise discrete implementation.
*/

PerlinNoise::PerlinNoise(OneDimRandomGenerator *gen, uint8 outResolution, uint8 cellSize)
{
	this->gen = gen;
	this->outSize = outResolution;
	this->cellSize = cellSize;
	this->arraySize = outResolution / cellSize + 2; // noise array size
	this->a0 = (uint8 *)malloc(sizeof(uint8) * arraySize);
	this->a1 = (uint8 *)malloc(sizeof(uint8) * arraySize);
	// fill both arrays with random nums
	fillRandomAndShift();
	fillRandomAndShift();

	// scaler for normalization in-cell value to full range (15-bit)
	int16 scaler = 0;
	scaler = (1 << 15) / cellSize;
	ex[1] = -scaler;
	ex[2] = scaler;
	ey[0] = -scaler;
	ey[3] = scaler;
};
/*
	Cij are dot products of random vectors Eij and local oordinate vectors Rij

	Vectors directions showed at pic below.
	Eij vectors are random vectors and can have only 4 directions: E(0, 1), E(1, 0), E(0, -1), E(-1, 0).
	Local point vectors are vectors from vertices of cell to target point.

	Random value calculation performed sequntially by steps:
	1. Defining cell number.
	2. Inside cell, calculate dot products of random vectors E and local point vector O(ik, jk)
	3. Interpolate values over horizontal axis, using lerp.
		c0 = lerp(y0=c00, y1=c01, x=ik)
		c1 = lerp(y0=c10, y1=c11, x=ik)
	4. Interpolate values over vertical axis.

			[CELL PICTURE]										[GRID PICTURE]

	Ei,j	  		<--cellSize-->  Ei+1,j		  c00       c01
	+--------------------------------+				+-------+-------+-------+-------+-------+
	| \			.			      /  |				|		|		|		|		|		|
	|   \		.			   /	 |				|		|		|		|		|		|
	|	 \		.		    /		 |				+-------+-------+-------+-------+-------+
	|	  \		.		 /			 |			  c10       c11
	|	   \	.	   /			 |
	|	    \	.	 /				 |			Cell:  <0>     <1>     <2>     <3>     <4>
	|		 \	.  /				 |
	|		   \ /					 |
	| . . . . .	o . . . . . . . . . .| jk				c00(0, N), c01(N,N), c10(0,0), c11(N,0)
	|		  /	.  \				 |
	|	    /	.      \			 |
	|	  /		.	       \		 |
	|   /		.		    	\	 |
	| /			.			   	   \ |
	+--------------------------------+
	Ei,j+1		ik				  Ei+1,j+1

	WARN: due to integer truncation reccomended minimal cell size is 4.
	Smaller values don't guarantee full range of 12 bit.


*/
inline int16 PerlinNoise::caclulateInCell(uint8 ik, uint8 jk, uint8 cell)
{
	/*
	a) Calculate dot products of random vectors Eij and local coordinate vectors Oij
	b) Interpolate over horizontal axis lerp(c00, c01, ik), lerp(c10, c11, ik)
	c) Interpolate over vertical axis

	* Dot products is discrete, it biased by cellSize, to avoid negative values and
	can't exceed +-cellSize value. (+-255 max)

	* To increase precision of interpolation, we scale dot product values to 15-bit range,
	but arguments of lerp has size no more than 16 bit (+-MAX_INT16/2)
	*/

	int32 c00 = (ex[a1[cell]] * ik + ey[a1[cell]] * (jk - cellSize));
	int32 c01 = (ex[a1[cell + 1]] * (ik - cellSize) + ey[a1[cell + 1]] * (jk - cellSize));
	int32 c10 = (ex[a0[cell]] * ik + ey[a0[cell]] * jk);
	int32 c11 = (ex[a0[cell + 1]] * (ik - cellSize) + ey[a0[cell + 1]] * jk);

	int32 c1 = c10 * (cellSize - ik) + c11 * ik;
	int32 c0 = c00 * (cellSize - ik) + c01 * ik;

	int32 c = (c1 * (cellSize - jk) + c0 * jk) / cellSize / cellSize;
	/*
	Yes, it's shitty part. We should normalize output by 16/9, to get full range.
	But still there are integer-related errors. So we reduce output range to 12-bit
	*/
	int32 out = (c + 9 * 2047) / 9;
	if (out < 0)
		out = 0;
	if (out > 4095)
		out = 4095;
	return (int16)out;
	return out;
};

// fills given array with 12-bit values.
void PerlinNoise::nextSequence(uint16 *ptr)
{
	// we moved out from cell in vertical direction, need to recalc next and move by one cell forward
	if (j > cellSize)
	{
		fillRandomAndShift();
		j = 1;
	}

	for (uint8 i = 0; i < outSize; i++)
		*(ptr + i) = (caclulateInCell(i % cellSize, j, i / cellSize));
	j = j + 1;
};

void PerlinNoise::nextSequenceInterpolated(uint16 *ptr, uint8 subPosition)
{
	for (uint8 i = 0; i < outSize; i++)
	{
		uint32 currentNode = caclulateInCell(i % cellSize, j, i / cellSize);
		uint32 nextNode = caclulateInCell(i % cellSize, ((j + 1) % cellSize) + 1, i / cellSize);
		*(ptr + i) = (uint16)((subPosition * nextNode + (256 - subPosition) * currentNode) >> 8);
	}
};

inline void PerlinNoise::fillRandomAndShift()
{
	for (uint8 i = 0; i < arraySize; i++)
	{
		*(a0 + i) = *(a1 + i);
		*(a1 + i) = gen->nextUint8() % 4;
	};
};
