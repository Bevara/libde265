/*
 *  The calls of libde265 that may throw: see de265_guard.h.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#include "de265_guard.h"

extern "C" de265_decoder_context *guard_new_decoder(void)
{
	try
	{
		return de265_new_decoder();
	}
	catch (...)
	{
		return nullptr;
	}
}

extern "C" de265_error guard_push_NAL(de265_decoder_context *decoder, const void *data, int length, de265_PTS pts)
{
	try
	{
		return de265_push_NAL(decoder, data, length, pts, nullptr);
	}
	catch (...)
	{
		return DE265_ERROR_OUT_OF_MEMORY;
	}
}

extern "C" de265_error guard_flush_data(de265_decoder_context *decoder)
{
	try
	{
		return de265_flush_data(decoder);
	}
	catch (...)
	{
		return DE265_ERROR_OUT_OF_MEMORY;
	}
}

extern "C" de265_error guard_decode(de265_decoder_context *decoder, int *more)
{
	try
	{
		return de265_decode(decoder, more);
	}
	catch (...)
	{
		*more = 0;
		return DE265_ERROR_OUT_OF_MEMORY;
	}
}
