/**************************************************************************/
/*  resource_saver_webp.cpp                                               */

#include "resource_saver_webp.h"

#include "webp_common.h"

#include "core/io/file_access.h"
#include "core/io/image.h"
#include "scene/resources/image_texture.h"

Error ResourceSaverWebP::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Ref<ImageTexture> texture = in_resource;

	RETURN_VALUE_IF_MSG(texture.is_null(), ERR_INVALID_PARAMETER, "Can't save invalid texture as WebP.");
	RETURN_VALUE_IF_MSG(!texture->get_width(), ERR_INVALID_PARAMETER, "Can't save empty texture as WebP.");

	Ref<Image> img = texture->get_image();

	Error err = save_image(in_path, img);

	return err;
}

Error ResourceSaverWebP::save_image(const String &in_path, const Ref<Image> &in_img, const bool in_lossy, const float in_quality) {
	Vector<uint8_t> buffer = save_image_to_buffer(in_img, in_lossy, in_quality);
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err, err, vformat("Can't save WebP at path: '%s'.", in_path));

	const uint8_t *reader = buffer.ptr();

	file->store_buffer(reader, buffer.size());
	if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

Vector<uint8_t> ResourceSaverWebP::save_image_to_buffer(const Ref<Image> &in_img, const bool in_lossy, const float in_quality) {
	Vector<uint8_t> buffer;
	if (in_lossy) {
		buffer = WebPCommon::_webp_lossy_pack(in_img, in_quality);
	} else {
		buffer = WebPCommon::_webp_lossless_pack(in_img);
	}
	return buffer;
}

bool ResourceSaverWebP::recognize(const Ref<Resource> &in_resource) const {
	return (in_resource.is_valid() && in_resource->is_class("ImageTexture"));
}

void ResourceSaverWebP::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (Object::cast_to<ImageTexture>(*in_resource)) {
		in_extensions->push_back("webp");
	}
}

ResourceSaverWebP::ResourceSaverWebP() {
	Image::save_webp_func = &save_image;
	Image::save_webp_buffer_func = &save_image_to_buffer;
}
