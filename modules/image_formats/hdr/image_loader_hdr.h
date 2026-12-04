/**************************************************************************/
/*  image_loader_hdr.h                                                    */

#pragma once

#include "core/io/image_loader.h"

class ImageLoaderHDR : public ImageFormatLoader {
public:
	virtual Error load_image(Ref<Image> in_image_arg, Ref<FileAccess> f, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale);
	virtual void get_recognized_extensions(List<String> *in_extensions) const;

	ImageLoaderHDR();
};
