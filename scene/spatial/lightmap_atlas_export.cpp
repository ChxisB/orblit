/**************************************************************************/
/*  lightmap_atlas_export.cpp                                             */

#include "lightmap_atlas_export.h"

#include "core/io/config_file.h"
#include "core/io/resource_loader.h"

namespace {

Vector<Ref<Image>> lightmap_baked_slices(const Lightmapper &in_lightmapper, bool in_shadowmask) {
	Vector<Ref<Image>> slices;
	slices.resize(in_shadowmask ? in_lightmapper.get_shadowmask_texture_count() : in_lightmapper.get_bake_texture_count());
	for (int i = 0; i < slices.size(); i++) {
		slices.set(i, in_shadowmask ? in_lightmapper.get_shadowmask_texture(i) : in_lightmapper.get_bake_texture(i));
	}
	return slices;
}

// One tall image holding the slices from in_first on, top to bottom.
Ref<Image> lightmap_stack_slices(const Vector<Ref<Image>> &in_slices, int in_first, int in_count) {
	const int width = in_slices[0]->get_width();
	const int height = in_slices[0]->get_height();
	Ref<Image> stacked = Image::create_empty(width, height * in_count, false, in_slices[0]->get_format());
	for (int i = 0; i < in_count; i++) {
		stacked->blit_rect(in_slices[in_first + i], Rect2i(0, 0, width, height), Point2i(0, height * i));
	}
	return stacked;
}

// Makes the importer cut the image back into one layer per slice.
void lightmap_write_import_config(const String &in_atlas_path, int in_slice_count) {
	const String config_path = in_atlas_path + ".import";
	Ref<ConfigFile> config;
	config.instantiate();
	// Keeps whatever else an earlier import set.
	if (FileAccess::exists(config_path)) {
		config->load(config_path);
	}

	config->set_value("remap", "importer", "2d_array_texture");
	config->set_value("remap", "type", "CompressedTexture2DArray");
	// The compression mode is the one setting left to the user.
	if (!config->has_section_key("params", "compress/mode")) {
		config->set_value("params", "compress/mode", 2);
	}
	config->set_value("params", "compress/channel_pack", 1);
	config->set_value("params", "mipmaps/generate", false);
	config->set_value("params", "slices/horizontal", 1);
	config->set_value("params", "slices/vertical", in_slice_count);
	config->save(config_path);
}

} // namespace

LightmapGI::BakeError lightmap_export_atlas(const Ref<Lightmapper> &in_lightmapper, const LightmapAtlasExport &in_export, TypedArray<TextureLayered> &r_textures) {
	const Vector<Ref<Image>> slices = lightmap_baked_slices(**in_lightmapper, in_export.is_shadowmask);
	const int slice_count = slices.size();
	// A texture holds only so many pixels, so many slices need several.
	const int slices_per_texture = Image::MAX_PIXELS / (slices[0]->get_width() * slices[0]->get_height());
	const int texture_count = Math::ceil(slice_count / (float)slices_per_texture);
	r_textures.resize(texture_count);

	for (int i = 0; i < texture_count; i++) {
		const int first = i * slices_per_texture;
		const int count = MIN(slices_per_texture, slice_count - first);
		Ref<Image> texture_image = lightmap_stack_slices(slices, first, count);

		const String stem = texture_count > 1 ? in_export.base_name + "_" + itos(i) : in_export.base_name;
		const String atlas_path = stem + (in_export.is_shadowmask ? ".png" : ".exr");
		lightmap_write_import_config(atlas_path, count);

		if (in_export.downscale) {
			texture_image->resize(texture_image->get_width() / in_export.supersampling_factor, texture_image->get_height() / in_export.supersampling_factor, Image::INTERPOLATE_TRILINEAR);
		}
		const Error save_err = in_export.is_shadowmask ? texture_image->save_png(atlas_path) : texture_image->save_exr(atlas_path, false);
		RETURN_VALUE_IF(save_err, LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);

		ResourceLoader::import(atlas_path);
		// An atlas that is already loaded picks the change up on the next refocus.
		Ref<TextureLayered> t = ResourceLoader::load(atlas_path);
		RETURN_VALUE_IF(t.is_null(), LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);
		r_textures[i] = t;
	}

	return LightmapGI::BAKE_ERROR_OK;
}
