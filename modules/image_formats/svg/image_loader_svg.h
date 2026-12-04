/**************************************************************************/
/*  image_loader_svg.h                                                    */

#pragma once

#include "core/io/image_loader.h"

class ImageLoaderSVG : public ImageFormatLoader {
	static HashMap<Color, Color> forced_color_map;

	static void _replace_color_property(const HashMap<Color, Color> &in_color_map, const String &in_prefix, String &out_string);

	static Ref<Image> load_mem_svg(const uint8_t *in_svg, int in_size_arg, float in_scale);

public:
	static void set_forced_color_map(const HashMap<Color, Color> &in_color_map);

	static Error create_image_from_utf8_buffer(Ref<Image> in_image_arg, const uint8_t *in_buffer_arg, int in_buffer_size, float in_scale, bool in_upsample);
	static Error create_image_from_utf8_buffer(Ref<Image> in_image_arg, const PackedByteArray &in_buffer_arg, float in_scale, bool in_upsample);

	static Error create_image_from_string(Ref<Image> in_image_arg, String in_string_arg, float in_scale, bool in_upsample, const HashMap<Color, Color> &in_color_map);

	virtual Error load_image(Ref<Image> in_image_arg, Ref<FileAccess> in_fileaccess, BitField<ImageFormatLoader::LoaderFlags> in_flags_arg, float in_scale) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;

	ImageLoaderSVG();
};
