/**************************************************************************/
/*  image_loader_png.cpp                                                  */

#include "image_loader_png.h"

#include "backends/png/png_driver_common.h"

Error ImageLoaderPNG::load_image(Ref<Image> in_image_arg, Ref<FileAccess> f, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale) {
	const uint64_t buffer_size = f->get_length();
	Vector<uint8_t> file_buffer;
	RETURN_IF_ERROR(file_buffer.resize(buffer_size));
	{
		uint8_t *writer = file_buffer.ptrw();
		f->get_buffer(writer, buffer_size);
	}
	const uint8_t *reader = file_buffer.ptr();
	return PNGDriverCommon::png_to_image(reader, buffer_size, in_flags_arg & FLAG_FORCE_LINEAR, in_image_arg);
}

void ImageLoaderPNG::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("png");
}

Ref<Image> ImageLoaderPNG::load_mem_png(const uint8_t *in_png, int in_size_arg) {
	Ref<Image> img;
	img.instantiate();

	// the value of in_force_linear does not matter since it only applies to 16 bit
	Error err = PNGDriverCommon::png_to_image(in_png, in_size_arg, false, img);
	RETURN_VALUE_IF(err, Ref<Image>());

	return img;
}

Ref<Image> ImageLoaderPNG::unpack_mem_png(const uint8_t *in_png, int in_size_arg) {
	RETURN_VALUE_IF(in_size_arg < 4, Ref<Image>());
	RETURN_VALUE_IF(in_png[0] != 'P' || in_png[1] != 'N' || in_png[2] != 'G' || in_png[3] != ' ', Ref<Image>());
	return load_mem_png(&in_png[4], in_size_arg - 4);
}

Ref<Image> ImageLoaderPNG::lossless_unpack_png(const Vector<uint8_t> &in_data_arg) {
	return unpack_mem_png(in_data_arg.ptr(), in_data_arg.size());
}

Vector<uint8_t> ImageLoaderPNG::lossless_pack_png(const Ref<Image> &in_image_arg) {
	Vector<uint8_t> out_buffer;

	// add Orblit's own "PNG " prefix
	if (out_buffer.resize(4) != OK) {
		RETURN_VALUE_AFTER_ERROR(Vector<uint8_t>());
	}

	// scope for writer lifetime
	{
		// must be closed before call to image_to_png
		uint8_t *writer = out_buffer.ptrw();
		memcpy(writer, "PNG ", 4);
	}

	Error err = PNGDriverCommon::image_to_png(in_image_arg, out_buffer);
	if (err) {
		RETURN_VALUE_AFTER_ERROR(Vector<uint8_t>());
	}

	return out_buffer;
}

ImageLoaderPNG::ImageLoaderPNG() {
	Image::_png_mem_loader_func = load_mem_png;
	Image::_png_mem_unpacker_func = unpack_mem_png;
	Image::png_unpacker = lossless_unpack_png;
	Image::png_packer = lossless_pack_png;
}
