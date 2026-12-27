/*
 *  The calls of libde265 that may throw, for lack of memory or on a damaged
 *  stream: the exception stops here, and becomes an error.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifndef DE265_GUARD_H
#define DE265_GUARD_H

#include <libde265/de265.h>

#ifdef __cplusplus
extern "C" {
#endif

de265_decoder_context *guard_new_decoder(void);
de265_error guard_push_NAL(de265_decoder_context *decoder, const void *data, int length, de265_PTS pts);
de265_error guard_flush_data(de265_decoder_context *decoder);
/* after an exception, there is nothing more to decode */
de265_error guard_decode(de265_decoder_context *decoder, int *more);

#ifdef __cplusplus
}
#endif

#endif
