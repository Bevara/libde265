/*
 *  Pictures in Y'CbCr brought to 8 bits, 4:2:0: see yuv_reduce.h.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */

#include <string.h>

#include "yuv_reduce.h"

size_t yuv_reduced_size(uint32_t width, uint32_t height)
{
	return (size_t)width * height + 2 * (size_t)((width + 1) / 2) * ((height + 1) / 2);
}

static uint32_t sample(const uint8_t *row, uint32_t x, int wide)
{
	return wide ? row[2 * x] | ((uint32_t)row[2 * x + 1] << 8) : row[x];
}

static uint8_t to_8_bits(uint32_t sum, int shift)
{
	const uint32_t v = shift ? (sum + (1u << (shift - 1))) >> shift : sum;
	return (uint8_t)((v > 255) ? 255 : v);
}

void yuv_reduce(const YuvSource *in, uint8_t *out)
{
	const uint32_t w = in->width, h = in->height, cw = (w + 1) / 2, ch = (h + 1) / 2;
	uint32_t x, y;
	int c, wide = in->depth[0] > 8, shift = in->depth[0] - 8;
	for (y = 0; y < h; y++, out += w)
	{
		const uint8_t *row = in->plane[0] + y * in->stride[0];
		if (!wide)
			memcpy(out, row, w);
		else
			for (x = 0; x < w; x++)
				out[x] = to_8_bits(sample(row, x, 1), shift);
	}
	for (c = 1; c < 3; c++)
	{
		wide = in->depth[c] > 8;
		shift = in->depth[c] - 8;
		for (y = 0; y < ch; y++, out += cw)
		{
			uint32_t first = y, second = y;
			const uint8_t *a, *b;
			if (!in->chroma)
			{
				memset(out, 128, cw);
				continue;
			}
			if (in->chroma > 1)
			{
				/* two rows for one, of the same field: 0 and 2, 1 and 3, 4 and 6... */
				first = in->interlaced ? (y & ~1u) * 2 + (y & 1) : 2 * y;
				second = first + (in->interlaced ? 2 : 1);
				if (first >= h)
					first = h - 1;
				if (second >= h)
					second = first;
			}
			a = in->plane[c] + first * in->stride[c];
			b = in->plane[c] + second * in->stride[c];
			if (in->chroma == 1)
			{
				for (x = 0; x < cw; x++)
					out[x] = to_8_bits(sample(a, x, wide), shift);
			}
			else if (in->chroma == 2)
			{
				for (x = 0; x < cw; x++)
					out[x] = to_8_bits(sample(a, x, wide) + sample(b, x, wide), shift + 1);
			}
			else
			{
				/* the colour of 4:2:0 is level with the even columns */
				for (x = 0; x < cw; x++)
				{
					const uint32_t at = 2 * x, left = at ? at - 1 : 0, right = (at + 1 < w) ? at + 1 : at;
					out[x] = to_8_bits(sample(a, left, wide) + 2 * sample(a, at, wide) + sample(a, right, wide)
									   + sample(b, left, wide) + 2 * sample(b, at, wide) + sample(b, right, wide), shift + 3);
				}
			}
		}
	}
}
