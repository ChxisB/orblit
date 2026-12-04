/**************************************************************************/
/*  resource_saver_png.cpp                                                */

#include "resource_saver_png.h"

#include "backends/png/png_driver_common.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "scene/resources/image_texture.h"

Error ResourceSaverPNG::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<ImageTexture> texture = in_resource;

	RETURN_VALUE_IF_MSG(texture.is_null(), ERR_INVALID_PARAMETER, "Can't save invalid texture as PNG.");
	RETURN_VALUE_IF_MSG(!texture->get_width(), ERR_INVALID_PARAMETER, "Can't save empty texture as PNG.");

	Ref<Image> img = texture->get_image();

	Error err = save_image(in_path, img);

	return err;
}

Error ResourceSaverPNG::save_image(const String &in_path, const Ref<Image> &in_img) {
	Vector<uint8_t> buffer;
	Error err = PNGDriverCommon::image_to_png(in_img, buffer);
	RETURN_VALUE_IF_MSG(err, err, "Can't convert image to PNG.");
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err, err, vformat("Can't save PNG at path: '%s'.", in_path));

	const uint8_t *reader = buffer.ptr();

	file->store_buffer(reader, buffer.size());
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

Vector<uint8_t> ResourceSaverPNG::save_image_to_buffer(const Ref<Image> &in_img, bool in_fast) {
	Vector<uint8_t> buffer;
	Error err = PNGDriverCommon::image_to_png(in_img, buffer, in_fast);
	RETURN_VALUE_IF_MSG(err, Vector<uint8_t>(), "Can't convert image to PNG.");
	return buffer;
}

bool ResourceSaverPNG::recognize(const Ref<Resource> &in_resource) const {
	return (in_resource.is_valid() && in_resource->is_class("ImageTexture"));
}

void ResourceSaverPNG::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (Object::cast_to<ImageTexture>(*in_resource)) {
		in_extensions->push_back("png");
	}
}

ResourceSaverPNG::ResourceSaverPNG() {
	Image::save_png_func = &save_image;
	Image::save_png_buffer_func = &save_image_to_buffer;
}
