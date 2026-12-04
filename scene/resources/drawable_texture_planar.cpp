/**************************************************************************/
/*  drawable_texture_planar.cpp                                               */

#include "drawable_texture_planar.h"

#include "core/object/class_registry.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/material.h"
#include "systems/rendering/rendering_system.h"

DrawableTexture2D::DrawableTexture2D() {
	default_material = RS::get_singleton()->texture_drawable_get_default_material();
}

DrawableTexture2D::~DrawableTexture2D() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RenderingSystem::get_singleton()->free_rid(texture);
	}
}

// Initialize Texture Resource with a call to rendering server. Overwrite existing.
void DrawableTexture2D::_initialize() {
	if (texture.is_valid()) {
		RID new_texture = RS::get_singleton()->texture_drawable_create(width, height, (RenderingSystemEnums::TextureDrawableFormat)format, base_color, mipmaps);
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = RS::get_singleton()->texture_drawable_create(width, height, (RenderingSystemEnums::TextureDrawableFormat)format, base_color, mipmaps);
	}
}

// Setup basic parameters on the Drawable Texture
void DrawableTexture2D::setup(int in_width_arg, int in_height_arg, DrawableFormat in_format_arg, const Color &in_color, bool in_use_mipmaps) {
	RETURN_IF_MSG(in_width_arg <= 0 || in_width_arg > 16384, "Texture dimensions have to be in the 1 to 16384 range.");
	RETURN_IF_MSG(in_height_arg <= 0 || in_height_arg > 16384, "Texture dimensions have to be in the 1 to 16384 range.");
	width = in_width_arg;
	height = in_height_arg;
	format = in_format_arg;
	mipmaps = in_use_mipmaps;
	base_color = in_color;
	_initialize();
	notify_property_list_changed();
	emit_changed();
}

int DrawableTexture2D::get_width() const {
	return width;
}

int DrawableTexture2D::get_height() const {
	return height;
}

void DrawableTexture2D::set_drawable_format(DrawableFormat in_format_arg) {
	if (format == in_format_arg) {
		return;
	}
	format = in_format_arg;
	notify_property_list_changed();
	emit_changed();
}

DrawableTexture2D::DrawableFormat DrawableTexture2D::get_drawable_format() const {
	return format;
}

Image::Format DrawableTexture2D::get_format() const {
	switch (format) {
		case DRAWABLE_FORMAT_RGBA8:
			return Image::FORMAT_RGBA8;
		case DRAWABLE_FORMAT_RGBA8_SRGB:
			return Image::FORMAT_RGBA8;
		case DRAWABLE_FORMAT_RGBAH:
			return Image::FORMAT_RGBAH;
		case DRAWABLE_FORMAT_RGBAF:
			return Image::FORMAT_RGBAF;
		default:
			return Image::FORMAT_RGBA8;
	}
}

void DrawableTexture2D::set_use_mipmaps(bool in_mipmaps) {
	if (mipmaps == in_mipmaps) {
		return;
	}
	mipmaps = in_mipmaps;
	notify_property_list_changed();
	emit_changed();
}

bool DrawableTexture2D::get_use_mipmaps() const {
	return mipmaps;
}

RID DrawableTexture2D::get_rid() const {
	if (texture.is_null()) {
		// We are in trouble, create something temporary.
		// 4, 4, false, Image::FORMAT_RGBA8
		texture = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}
	return texture;
}

void DrawableTexture2D::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if ((width | height) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, Size2(width, height)), texture, false, in_modulate, in_transpose);
}

void DrawableTexture2D::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if ((width | height) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, texture, in_tile, in_modulate, in_transpose);
}

void DrawableTexture2D::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if ((width | height) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

// Perform a blit operation from the given source to the given rect on self.
void DrawableTexture2D::blit_rect(const Rect2i in_rect_arg, const Ref<Texture2D> &in_source, const Color &in_modulate, int in_mipmap, const Ref<Material> &in_material) {
	// Use user Shader if exists.
	RID material = default_material;
	if (in_material.is_valid()) {
		material = in_material->get_rid();
		if (in_material->get_shader_mode() != Shader::MODE_TEXTURE_BLIT) {
			PRINT_WARNING("ShaderMaterial passed to blit_rect() is not a texture_blit shader. Using default instead.");
		}
	}

	// Rendering server expects textureParameters as a TypedArray[RID]
	Array textures;
	textures.push_back(texture);

	if (in_source.is_valid()) {
		RETURN_IF_MSG(texture == in_source->get_rid(), "Cannot use self as a source.");
	}
	Array src_textures;
	if (Ref<AtlasTexture>(in_source).is_valid()) {
		PRINT_WARNING("AtlasTexture not supported as a source for blit_rect. Using default White.");
		src_textures.push_back(RID());
	} else {
		src_textures.push_back(in_source);
	}

	RS::get_singleton()->texture_drawable_blit_rect(textures, in_rect_arg, material, in_modulate, src_textures, in_mipmap);
	notify_property_list_changed();
}

// Perform a blit operation from the given sources to the given rect on self and extra targets
void DrawableTexture2D::blit_rect_multi(const Rect2i in_rect_arg, const TypedArray<Texture2D> &in_sources, const TypedArray<DrawableTexture2D> &in_extra_targets, const Color &in_modulate, int in_mipmap, const Ref<Material> &in_material) {
	RID material = default_material;
	if (in_material.is_valid()) {
		material = in_material->get_rid();
		if (in_material->get_shader_mode() != Shader::MODE_TEXTURE_BLIT) {
			PRINT_WARNING("ShaderMaterial passed to blit_rect_multi() is not a texture_blit shader. Using default instead.");
		}
	}

	// Rendering server expects textureParameters as a TypedArray[RID]
	Array textures;
	textures.push_back(texture);
	int i = 0;
	while (i < in_extra_targets.size()) {
		textures.push_back(RID(in_extra_targets[i]));
		i += 1;
	}
	i = 0;
	Array src_textures;
	while (i < in_sources.size()) {
		if (Ref<AtlasTexture>(in_sources[i]).is_valid()) {
			PRINT_WARNING("AtlasTexture not supported as a source for blit_rect. Using default White.");
			src_textures.push_back(RID());
		} else {
			src_textures.push_back(RID(in_sources[i]));
		}
		RETURN_IF_MSG(textures.has(RID(src_textures[i])), "Cannot use self as a source.");
		i += 1;
	}

	RS::get_singleton()->texture_drawable_blit_rect(textures, in_rect_arg, material, in_modulate, src_textures, in_mipmap);
	notify_property_list_changed();
}

Ref<Image> DrawableTexture2D::get_image() const {
	if (texture.is_valid()) {
		return RS::get_singleton()->texture_2d_get(texture);
	} else {
		return Ref<Image>();
	}
}

void DrawableTexture2D::generate_mipmaps() {
	if (texture.is_valid()) {
		RS::get_singleton()->texture_drawable_generate_mipmaps(texture);
	}
}

void DrawableTexture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_format", "format"), &DrawableTexture2D::set_drawable_format);
	ClassRegistry::bind_method(D_METHOD("set_use_mipmaps", "mipmaps"), &DrawableTexture2D::set_use_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_use_mipmaps"), &DrawableTexture2D::get_use_mipmaps);

	ClassRegistry::bind_method(D_METHOD("setup", "width", "height", "format", "color", "use_mipmaps"), &DrawableTexture2D::setup, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("blit_rect", "rect", "source", "modulate", "mipmap", "material"), &DrawableTexture2D::blit_rect, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(0), DEFVAL(Ref<Material>()));
	ClassRegistry::bind_method(D_METHOD("blit_rect_multi", "rect", "sources", "extra_targets", "modulate", "mipmap", "material"), &DrawableTexture2D::blit_rect_multi, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(0), DEFVAL(Ref<Material>()));
	ClassRegistry::bind_method(D_METHOD("generate_mipmaps"), &DrawableTexture2D::generate_mipmaps);

	BIND_ENUM_VALUE(DRAWABLE_FORMAT_RGBA8);
	BIND_ENUM_VALUE(DRAWABLE_FORMAT_RGBA8_SRGB);
	BIND_ENUM_VALUE(DRAWABLE_FORMAT_RGBAH);
	BIND_ENUM_VALUE(DRAWABLE_FORMAT_RGBAF);
}
