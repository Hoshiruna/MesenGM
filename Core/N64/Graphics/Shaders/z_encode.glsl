/* Copyright (c) 2020 Themaister
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef Z_ENCODE_H_
#define Z_ENCODE_H_

// Each successive Z range halves the step except for the last two.
const int ZShift[8] = int[8](6, 5, 4, 3, 2, 1, 0, 0);

int z_decompress(u16 packedDepth)
{
    int code = int(packedDepth);
    int rangeIndex = code >> 11;
    int start = 0x40000 - (0x40000 >> rangeIndex);
    return start + ((code & 0x7ff) << ZShift[rangeIndex]);
}

u16 z_compress(int depth)
{
    int rangeIndex = clamp(17 - findMSB(max(0x3ffff - depth, 1)), 0, 7);
    int fraction = (depth >> ZShift[rangeIndex]) & 0x7ff;
    return u16((rangeIndex << 11) | fraction);
}

int dz_decompress(int dz)
{
	return 1 << dz;
}

int dz_compress(int dz)
{
	return max(findMSB(dz), 0);
}

#endif
