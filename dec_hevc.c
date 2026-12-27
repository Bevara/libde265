/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / HEVC video decoder filter
 *  based on libde265 (https://github.com/strukturag/libde265)
 *
 *  Pairs with a container demuxer (e.g. isobmff) that provides framed,
 *  length-prefixed HEVC access units with an out-of-band HVCC decoder
 *  config (GF_PROP_PID_DECODER_CONFIG) - this filter does not parse
 *  Annex-B start codes itself.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <gpac/mpeg4_odf.h>
#include <string.h>
#include <stdio.h>

#include <libde265/de265.h>
#include "de265_guard.h"
#include "yuv_reduce.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;

	de265_decoder_context *decoder;
	Bool decoder_ready;

	u32 nalu_size_length;
	u32 width, height;
	u32 pixfmt, chroma, depth;
	Bool native;	   /* no reduction to 8 bits, 4:2:0 */
	Bool colour_known; /* the source declares its colours: they pass through */
	Bool is_playing;
} GF_HEVCDecCtx;

/* On a pid whose pictures are taken as they are coded. Without it they leave on 8
 * bits in 4:2:0, the only format that the video encoders take. */
#define PID_NATIVE GF_4CC('N', 'A', 'T', 'V')
/* the pictures of a HEIF file, that yuvrgb takes as they are */
#define PID_GRID_COLS GF_4CC('H', 'G', 'C', 'O')

/* Pixel format for a chroma format (0 grey, 1 4:2:0, 2 4:2:2, 3 4:4:4) and a depth.
 * Grey goes out as 4:2:0: a grey pid has no way to the encoders. Any depth above
 * 8 goes out as 10 bits. */
static u32 hevcdec_pixfmt(const GF_HEVCDecCtx *ctx, u32 chroma, u32 depth)
{
	if (!ctx->native)
		return GF_PIXEL_YUV;
	switch (chroma)
	{
	case 2: return depth > 8 ? GF_PIXEL_YUV422_10 : GF_PIXEL_YUV422;
	case 3: return depth > 8 ? GF_PIXEL_YUV444_10 : GF_PIXEL_YUV444;
	default: return depth > 8 ? GF_PIXEL_YUV_10 : GF_PIXEL_YUV;
	}
}

static GF_Err hevcdec_push_param_sets(GF_HEVCDecCtx *ctx, const GF_PropertyValue *dsi)
{
	GF_HEVCConfig *cfg;
	u32 i, j;
	de265_error err;

	cfg = gf_odf_hevc_cfg_read(dsi->value.data.ptr, dsi->value.data.size, GF_FALSE);
	if (!cfg) return GF_NON_COMPLIANT_BITSTREAM;

	ctx->nalu_size_length = cfg->nal_unit_size;
	ctx->chroma = cfg->chromaFormat;
	ctx->depth = cfg->luma_bit_depth;

	for (i = 0; i < gf_list_count(cfg->param_array); i++)
	{
		GF_NALUFFParamArray *ar = (GF_NALUFFParamArray *)gf_list_get(cfg->param_array, i);
		for (j = 0; j < gf_list_count(ar->nalus); j++)
		{
			GF_NALUFFParam *sl = (GF_NALUFFParam *)gf_list_get(ar->nalus, j);
			err = guard_push_NAL(ctx->decoder, sl->data, sl->size, 0);
			if (!de265_isOK(err))
			{
				GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[HEVCDec] Failed to push param set NAL: %s\n", de265_get_error_text(err)));
			}
		}
	}
	gf_odf_hevc_cfg_del(cfg);
	return GF_OK;
}

static GF_Err hevcdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	const GF_PropertyValue *dsi;
	GF_HEVCDecCtx *ctx = (GF_HEVCDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		if (ctx->decoder)
		{
			de265_free_decoder(ctx->decoder);
			ctx->decoder = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	/* whole access units: the reframer behind a transport stream sends NAL units
	 * one by one, with the time on the first only */
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
	{
		ctx->opid = gf_filter_pid_new(filter);
	}

	gf_filter_pid_copy_properties(ctx->opid, ctx->ipid);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));

	if (!ctx->decoder)
	{
		ctx->decoder = guard_new_decoder();
		if (!ctx->decoder) return GF_OUT_OF_MEM;
	}

	dsi = gf_filter_pid_get_property(pid, GF_PROP_PID_DECODER_CONFIG);
	if (dsi && dsi->value.data.size)
	{
		GF_Err e = hevcdec_push_param_sets(ctx, dsi);
		if (e) return e;
	}
	/* what the configuration announces; the pictures correct it */
	ctx->native = (gf_filter_pid_get_property(pid, PID_NATIVE) || gf_filter_pid_get_property(pid, PID_GRID_COLS)) ? GF_TRUE : GF_FALSE;
	ctx->pixfmt = hevcdec_pixfmt(ctx, ctx->chroma, ctx->depth);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(ctx->pixfmt));
	ctx->colour_known = gf_filter_pid_get_property(pid, GF_PROP_PID_COLR_MX) ? GF_TRUE : GF_FALSE;

	return GF_OK;
}

static Bool hevcdec_process_event(GF_Filter *filter, const GF_FilterEvent *evt)
{
	GF_HEVCDecCtx *ctx = (GF_HEVCDecCtx *)gf_filter_get_udta(filter);
	switch (evt->base.type)
	{
	case GF_FEVT_PLAY:
		ctx->is_playing = GF_TRUE;
		return GF_FALSE;
	case GF_FEVT_STOP:
		ctx->is_playing = GF_FALSE;
		return GF_FALSE;
	default:
		return GF_FALSE;
	}
}

/* Copies a plane; above 8 bits the samples become 10 bits, whatever the stream has. */
static u8 *hevcdec_put_plane(u8 *output, const de265_image *img, int c, u32 w, u32 h, Bool wide)
{
	s32 stride;
	u32 x, y;
	const u8 *plane = de265_get_image_plane(img, c, &stride);
	int depth = de265_get_bits_per_pixel(img, c);

	for (y = 0; y < h; y++, plane += stride)
	{
		if (!wide)
		{
			memcpy(output, plane, w);
			output += w;
			continue;
		}
		if (depth == 10)
		{
			memcpy(output, plane, w * 2);
			output += w * 2;
			continue;
		}
		for (x = 0; x < w; x++, output += 2)
		{
			u32 v = depth > 8 ? plane[2 * x] | (plane[2 * x + 1] << 8) : plane[x];
			v = depth > 10 ? v >> (depth - 10) : v << (10 - depth);
			output[0] = v & 0xFF;
			output[1] = v >> 8;
		}
	}
	return output;
}

static void hevcdec_send_reduced(GF_HEVCDecCtx *ctx, const de265_image *img, u32 chroma)
{
	GF_FilterPacket *dst_pck;
	YuvSource in;
	u8 *output;
	int c;
	memset(&in, 0, sizeof(in));
	in.width = (u32)de265_get_image_width(img, 0);
	in.height = (u32)de265_get_image_height(img, 0);
	in.chroma = (int)chroma;
	for (c = 0; c < (chroma ? 3 : 1); c++)
	{
		int stride;
		in.plane[c] = de265_get_image_plane(img, c, &stride);
		in.stride[c] = (size_t)stride;
		in.depth[c] = de265_get_bits_per_pixel(img, c);
	}
	dst_pck = gf_filter_pck_new_alloc(ctx->opid, (u32)yuv_reduced_size(in.width, in.height), &output);
	if (!dst_pck) return;
	yuv_reduce(&in, output);
	gf_filter_pck_set_cts(dst_pck, (u64)de265_get_image_PTS(img));
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);
}

static void hevcdec_send_frame(GF_HEVCDecCtx *ctx, const de265_image *img)
{
	GF_FilterPacket *dst_pck;
	u8 *output;
	u32 i;
	u32 w = de265_get_image_width(img, 0);
	u32 h = de265_get_image_height(img, 0);
	u32 chroma = (u32)de265_get_chroma_format(img);
	Bool wide = (de265_get_bits_per_pixel(img, 0) > 8 || (chroma && de265_get_bits_per_pixel(img, 1) > 8)) ? GF_TRUE : GF_FALSE;
	u32 bytes = (wide && ctx->native) ? 2 : 1;
	u32 cw = chroma ? (u32)de265_get_image_width(img, 1) : (w + 1) / 2;
	u32 ch = chroma ? (u32)de265_get_image_height(img, 1) : (h + 1) / 2;
	u32 pixfmt = hevcdec_pixfmt(ctx, chroma, wide ? 10 : 8);
	u32 matrix = (u32)de265_get_image_matrix_coefficients(img);
	Bool full_range = de265_get_image_full_range_flag(img) ? GF_TRUE : GF_FALSE;

	if ((w != ctx->width) || (h != ctx->height) || (pixfmt != ctx->pixfmt))
	{
		ctx->width = w;
		ctx->height = h;
		ctx->pixfmt = pixfmt;
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(w));
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(h));
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(w * bytes));
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(pixfmt));
		if (!ctx->colour_known)
		{
			/* 2 is "unspecified" */
			if (matrix != 2)
				gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_COLR_MX, &PROP_UINT(matrix));
			gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_COLR_RANGE, &PROP_BOOL(full_range));
		}
	}

	if (!ctx->native)
	{
		hevcdec_send_reduced(ctx, img, chroma);
		return;
	}
	dst_pck = gf_filter_pck_new_alloc(ctx->opid, (w * h + 2 * cw * ch) * bytes, &output);
	if (!dst_pck) return;

	output = hevcdec_put_plane(output, img, 0, w, h, wide);
	if (chroma)
	{
		output = hevcdec_put_plane(output, img, 1, cw, ch, wide);
		hevcdec_put_plane(output, img, 2, cw, ch, wide);
	}
	else if (!wide)
	{
		memset(output, 128, 2 * cw * ch);
	}
	else
	{
		for (i = 0; i < 2 * cw * ch; i++, output += 2)
		{
			output[0] = 0;
			output[1] = 2;
		}
	}

	gf_filter_pck_set_cts(dst_pck, (u64)de265_get_image_PTS(img));
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);
}

static void hevcdec_flush_pictures(GF_HEVCDecCtx *ctx)
{
	const de265_image *img;
	while ((img = de265_get_next_picture(ctx->decoder)) != NULL)
	{
		hevcdec_send_frame(ctx, img);
	}
}

static GF_Err hevcdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck;
	u8 *data;
	u32 size, pos;
	u64 cts;
	de265_error err;
	int more;
	GF_HEVCDecCtx *ctx = (GF_HEVCDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			guard_flush_data(ctx->decoder);
			more = 1;
			while (more)
			{
				err = guard_decode(ctx->decoder, &more);
				if (!de265_isOK(err)) break;
				hevcdec_flush_pictures(ctx);
			}
			hevcdec_flush_pictures(ctx);
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = (u8 *)gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}
	cts = gf_filter_pck_get_cts(pck);

	pos = 0;
	while (pos + ctx->nalu_size_length <= size)
	{
		u32 i, nal_len = 0;
		for (i = 0; i < ctx->nalu_size_length; i++)
		{
			nal_len = (nal_len << 8) | data[pos + i];
		}
		pos += ctx->nalu_size_length;
		if (pos + nal_len > size) break;

		err = guard_push_NAL(ctx->decoder, data + pos, nal_len, (de265_PTS)cts);
		if (!de265_isOK(err))
		{
			GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[HEVCDec] Failed to push NAL: %s\n", de265_get_error_text(err)));
		}
		pos += nal_len;
	}

	gf_filter_pid_drop_packet(ctx->ipid);

	more = 1;
	while (more)
	{
		err = guard_decode(ctx->decoder, &more);
		if (err == DE265_ERROR_WAITING_FOR_INPUT_DATA)
		{
			more = 0;
			break;
		}
		if (!de265_isOK(err)) break;
		hevcdec_flush_pictures(ctx);
	}
	hevcdec_flush_pictures(ctx);

	return GF_OK;
}

static void hevcdec_finalize(GF_Filter *filter)
{
	GF_HEVCDecCtx *ctx = (GF_HEVCDecCtx *)gf_filter_get_udta(filter);
	if (ctx->decoder)
	{
		de265_free_decoder(ctx->decoder);
		ctx->decoder = NULL;
	}
}

static const GF_FilterCapability HEVCDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_CODECID, GF_CODECID_HEVC),
		CAP_BOOL(GF_CAPS_INPUT_EXCLUDED, GF_PROP_PID_UNFRAMED, GF_TRUE),
		//base track of a tiled picture: without its tiles, that tileagg puts back, there is nothing to decode
		CAP_BOOL(GF_CAPS_INPUT_EXCLUDED, GF_PROP_PID_TILE_BASE, GF_TRUE),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister HEVCDecoderRegister = {
	.name = "hevcdec265",
	GF_FS_SET_DESCRIPTION("HEVC video decoder")
		GF_FS_SET_HELP("This filter decodes HEVC video elementary streams using libde265.")
			.private_size = sizeof(GF_HEVCDecCtx),
	/* after a filter that knows more of the stream, as liblcevc */
	.priority = 1,
	SETCAPS(HEVCDecCaps),
	.configure_pid = hevcdec_configure_pid,
	.process = hevcdec_process,
	.process_event = hevcdec_process_event,
	.finalize = hevcdec_finalize,
};

const GF_FilterRegister * EMSCRIPTEN_KEEPALIVE hevcdec265_register(GF_FilterSession *session)
{
	return &HEVCDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_hevcdec265(void) {
    gf_filter_auto_register("hevcdec265", hevcdec265_register);
}
