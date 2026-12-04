/**************************************************************************/
/*  webp_common.cpp                                                       */

#include "webp_common.h"

#include "core/config/project_settings.h"

#include <webp/decode.h>
#include <webp/encode.h>

namespace WebPCommon {
Vector<uint8_t> _webp_lossy_pack(const Ref<Image> &in_image_arg, float in_quality) {
	RETURN_VALUE_IF(in_image_arg.is_null() || in_image_arg->is_empty(), Vector<uint8_t>());

	return _webp_packer(in_image_arg, CLAMP(in_quality * 100.0f, 0.0f, 100.0f), false);
}

Vector<uint8_t> _webp_lossless_pack(const Ref<Image> &in_image_arg) {
	RETURN_VALUE_IF(in_image_arg.is_null() || in_image_arg->is_empty(), Vector<uint8_t>());

	float compression_factor = GET_PROJECT_SETTING("rendering/textures/webp_compression/lossless_compression_factor");
	compression_factor = CLAMP(compression_factor, 0.0f, 100.0f);

	return _webp_packer(in_image_arg, compression_factor, true);
}

Vector<uint8_t> _webp_packer(const Ref<Image> &in_image_arg, float in_quality, bool in_lossless) {
	int compression_method = GET_PROJECT_SETTING("rendering/textures/webp_compression/compression_method");
	compression_method = CLAMP(compression_method, 0, 6);

	Ref<Image> img = in_image_arg->duplicate();
	if (img->is_compressed()) {
		Error error = img->decompress();
		RETURN_VALUE_IF_MSG(error != OK, Vector<uint8_t>(), "Couldn't decompress image.");
	}
	if (img->detect_alpha() != Image::ALPHA_NONE) {
		img->convert(Image::FORMAT_RGBA8);
	} else {
		img->convert(Image::FORMAT_RGB8);
	}

	Size2 s(img->get_width(), img->get_height());
	Vector<uint8_t> data = img->get_data();
	const uint8_t *r = data.ptr();

	// we need to use the more complex API in order to access specific flags...

	WebPConfig config;
	WebPPicture pic;
	if (!WebPConfigInit(&config) || !WebPPictureInit(&pic)) {
		RETURN_VALUE_AFTER_ERROR(Vector<uint8_t>());
	}

	WebPMemoryWriter wrt;
	if (in_lossless) {
		config.lossless = 1;
		config.exact = 1;
	}
	config.method = compression_method;
	config.quality = in_quality;
	config.use_sharp_yuv = 1;
	pic.use_argb = 1;
	pic.width = s.width;
	pic.height = s.height;
	pic.writer = WebPMemoryWrite;
	pic.custom_ptr = &wrt;
	WebPMemoryWriterInit(&wrt);

	bool success_import = false;
	if (img->get_format() == Image::FORMAT_RGB8) {
		success_import = WebPPictureImportRGB(&pic, r, 3 * s.width);
	} else {
		success_import = WebPPictureImportRGBA(&pic, r, 4 * s.width);
	}
	bool success_encode = false;
	if (success_import) {
		success_encode = WebPEncode(&config, &pic);
	}
	WebPPictureFree(&pic);

	if (!success_encode) {
		WebPMemoryWriterClear(&wrt);
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<uint8_t>(), "WebP packing failed.");
	}

	// copy from wrt
	Vector<uint8_t> dst;
	dst.resize(wrt.size);
	uint8_t *w = dst.ptrw();
	memcpy(w, wrt.mem, wrt.size);
	WebPMemoryWriterClear(&wrt);
	return dst;
}

Ref<Image> _webp_unpack(const Vector<uint8_t> &in_buffer_arg) {
	int size = in_buffer_arg.size();
	RETURN_VALUE_IF(size <= 0, Ref<Image>());
	const uint8_t *r = in_buffer_arg.ptr();

	// A WebP file uses a RIFF header, which starts with "RIFF____WEBP".
	RETURN_VALUE_IF(r[0] != 'R' || r[1] != 'I' || r[2] != 'F' || r[3] != 'F' || r[8] != 'W' || r[9] != 'E' || r[10] != 'B' || r[11] != 'P', Ref<Image>());
	WebPBitstreamFeatures features;
	if (WebPGetFeatures(r, size, &features) != VP8_STATUS_OK) {
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), "Error unpacking WebP image.");
	}

	Vector<uint8_t> dst_image;
	int datasize = features.width * features.height * (features.has_alpha ? 4 : 3);
	dst_image.resize(datasize);

	uint8_t *dst_w = dst_image.ptrw();

	bool errdec = false;
	if (features.has_alpha) {
		errdec = WebPDecodeRGBAInto(r, size, dst_w, datasize, 4 * features.width) == nullptr;
	} else {
		errdec = WebPDecodeRGBInto(r, size, dst_w, datasize, 3 * features.width) == nullptr;
	}

	RETURN_VALUE_IF_MSG(errdec, Ref<Image>(), "Failed decoding WebP image.");

	Ref<Image> img = heap_new(Image(features.width, features.height, false, features.has_alpha ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, dst_image));
	return img;
}

Error webp_load_image_from_buffer(Image *in_image_arg, const uint8_t *in_buffer_arg, int in_buffer_len) {
	RETURN_VALUE_IF_NULL(in_image_arg, ERR_INVALID_PARAMETER);

	WebPBitstreamFeatures features;
	if (WebPGetFeatures(in_buffer_arg, in_buffer_len, &features) != VP8_STATUS_OK) {
		RETURN_VALUE_AFTER_ERROR(ERR_FILE_CORRUPT);
	}

	Vector<uint8_t> dst_image;
	int datasize = features.width * features.height * (features.has_alpha ? 4 : 3);
	dst_image.resize(datasize);
	uint8_t *dst_w = dst_image.ptrw();

	bool errdec = false;
	if (features.has_alpha) {
		errdec = WebPDecodeRGBAInto(in_buffer_arg, in_buffer_len, dst_w, datasize, 4 * features.width) == nullptr;
	} else {
		errdec = WebPDecodeRGBInto(in_buffer_arg, in_buffer_len, dst_w, datasize, 3 * features.width) == nullptr;
	}

	RETURN_VALUE_IF_MSG(errdec, ERR_FILE_CORRUPT, "Failed decoding WebP image.");

	in_image_arg->set_data(features.width, features.height, false, features.has_alpha ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, dst_image);

	return OK;
}
} // namespace WebPCommon
