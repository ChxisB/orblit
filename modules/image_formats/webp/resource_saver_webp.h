/**************************************************************************/
/*  resource_saver_webp.h                                                 */

#pragma once

#include "core/io/image.h"
#include "core/io/resource_saver.h"

class ResourceSaverWebP : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceSaverWebP, ResourceFormatSaver);

public:
	static Error save_image(const String &in_path, const Ref<Image> &in_img, const bool in_lossy = false, const float in_quality = 0.75f);
	static Vector<uint8_t> save_image_to_buffer(const Ref<Image> &in_img, const bool in_lossy = false, const float in_quality = 0.75f);

	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;

	ResourceSaverWebP();
};
