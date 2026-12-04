/**************************************************************************/
/*  resource_saver_png.h                                                  */

#pragma once

#include "core/io/image.h"
#include "core/io/resource_saver.h"

class ResourceSaverPNG : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceSaverPNG, ResourceFormatSaver);

public:
	static Error save_image(const String &in_path, const Ref<Image> &in_img);
	static Vector<uint8_t> save_image_to_buffer(const Ref<Image> &in_img, bool in_fast = false);

	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;

	ResourceSaverPNG();
};
