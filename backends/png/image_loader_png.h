/**************************************************************************/
/*  image_loader_png.h                                                    */

#pragma once

#include "core/io/image_loader.h"

class ImageLoaderPNG : public ImageFormatLoader {
private:
	static Vector<uint8_t> lossless_pack_png(const Ref<Image> &in_image_arg);
	static Ref<Image> lossless_unpack_png(const Vector<uint8_t> &in_data_arg);
	static Ref<Image> unpack_mem_png(const uint8_t *in_png, int in_size_arg);
	static Ref<Image> load_mem_png(const uint8_t *in_png, int in_size_arg);

public:
	virtual Error load_image(Ref<Image> in_image_arg, Ref<FileAccess> f, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale);
	virtual void get_recognized_extensions(List<String> *in_extensions) const;
	ImageLoaderPNG();
};
