/*
 *  Pictures in Y'CbCr brought to 8 bits, 4:2:0, which video encoders take.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifndef YUV_REDUCE_H
#define YUV_REDUCE_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
	const uint8_t *plane[3];
	size_t stride[3]; /* in bytes */
	uint32_t width, height;
	int chroma;		/* 0 grey, 1 4:2:0, 2 4:2:2, 3 4:4:4 */
	int depth[3];	/* above 8, two bytes per sample, the lowest first */
	int interlaced; /* the rows of a field are averaged together */
} YuvSource;

/* The planes follow each other: Y, then Cb and Cr of half the size, rounded up. */
size_t yuv_reduced_size(uint32_t width, uint32_t height);
void yuv_reduce(const YuvSource *in, uint8_t *out);

#endif
