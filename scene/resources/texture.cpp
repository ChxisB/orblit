/**************************************************************************/
/*  texture.cpp                                                           */

#include "texture.h"

#include "core/object/class_registry.h"
#include "scene/resources/placeholder_textures.h"
#include "systems/rendering/rendering_system.h"

Ref<Image> Texture2D::get_image() const {
	Ref<Image> ret;
	ORBLIT_VIRTUAL_CALL(_get_image, ret);
	return ret;
}

Image::Format Texture2D::get_format() const {
	Image::Format ret = Image::FORMAT_MAX;
	ORBLIT_VIRTUAL_CALL(_get_format, ret);
	return ret;
}

int Texture2D::get_mipmap_count() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_mipmap_count, ret);
	return ret;
}

bool Texture2D::has_mipmaps() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_mipmaps, ret);
	return ret;
}

int Texture2D::get_width() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_width, ret);
	return ret;
}

int Texture2D::get_height() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_height, ret);
	return ret;
}

Size2 Texture2D::get_size() const {
	return Size2(get_width(), get_height());
}

bool Texture2D::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_is_pixel_opaque, in_x_arg, in_y_arg, ret);
	return ret;
}

bool Texture2D::has_alpha() const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_has_alpha, ret);
	return ret;
}

void Texture2D::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if (ORBLIT_VIRTUAL_CALL(_draw, in_canvas_item, in_pos_arg, in_modulate, in_transpose)) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, get_size()), get_rid(), false, in_modulate, in_transpose);
}

void Texture2D::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if (ORBLIT_VIRTUAL_CALL(_draw_rect, in_canvas_item, in_rect_arg, in_tile, in_modulate, in_transpose)) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, get_rid(), in_tile, in_modulate, in_transpose);
}

void Texture2D::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if (ORBLIT_VIRTUAL_CALL(_draw_rect_region, in_canvas_item, in_rect_arg, in_src_rect, in_modulate, in_transpose, in_clip_uv)) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, get_rid(), in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

bool Texture2D::get_rect_region(const Rect2 &in_rect_arg, const Rect2 &in_src_rect, Rect2 &out_rect_arg, Rect2 &out_src_rect) const {
	out_rect_arg = in_rect_arg;
	out_src_rect = in_src_rect;
	return true;
}

Ref<Resource> Texture2D::create_placeholder() const {
	Ref<PlaceholderTexture2D> placeholder;
	placeholder.instantiate();
	placeholder->set_size(get_size());
	return placeholder;
}

void Texture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_format"), &Texture2D::get_format);
	ClassRegistry::bind_method(D_METHOD("get_mipmap_count"), &Texture2D::get_mipmap_count);
	ClassRegistry::bind_method(D_METHOD("get_width"), &Texture2D::get_width);
	ClassRegistry::bind_method(D_METHOD("get_height"), &Texture2D::get_height);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Texture2D::get_size);
	ClassRegistry::bind_method(D_METHOD("has_alpha"), &Texture2D::has_alpha);
	ClassRegistry::bind_method(D_METHOD("has_mipmaps"), &Texture2D::has_mipmaps);
	ClassRegistry::bind_method(D_METHOD("draw", "canvas_item", "position", "modulate", "transpose"), &Texture2D::draw, DEFVAL(Color(1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_rect", "canvas_item", "rect", "tile", "modulate", "transpose"), &Texture2D::draw_rect, DEFVAL(Color(1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_rect_region", "canvas_item", "rect", "src_rect", "modulate", "transpose", "clip_uv"), &Texture2D::draw_rect_region, DEFVAL(Color(1, 1, 1)), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_image"), &Texture2D::get_image);
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Texture2D::create_placeholder);

	ADD_GROUP("", "");

	ORBLIT_VIRTUAL_BIND(_get_image);
	ORBLIT_VIRTUAL_BIND(_get_format);
	ORBLIT_VIRTUAL_BIND(_get_mipmap_count);
	ORBLIT_VIRTUAL_BIND(_get_width);
	ORBLIT_VIRTUAL_BIND(_get_height);
	ORBLIT_VIRTUAL_BIND(_is_pixel_opaque, "x", "y");
	ORBLIT_VIRTUAL_BIND(_has_alpha);
	ORBLIT_VIRTUAL_BIND(_has_mipmaps);

	ORBLIT_VIRTUAL_BIND(_draw, "to_canvas_item", "pos", "modulate", "transpose")
	ORBLIT_VIRTUAL_BIND(_draw_rect, "to_canvas_item", "rect", "tile", "modulate", "transpose")
	ORBLIT_VIRTUAL_BIND(_draw_rect_region, "to_canvas_item", "rect", "src_rect", "modulate", "transpose", "clip_uv");
}

Texture2D::Texture2D() {
}

TypedArray<Image> Texture3D::_get_datai() const {
	Vector<Ref<Image>> data = get_data();

	TypedArray<Image> ret;
	ret.resize(data.size());
	for (int i = 0; i < data.size(); i++) {
		ret[i] = data[i];
	}
	return ret;
}

Image::Format Texture3D::get_format() const {
	Image::Format ret = Image::FORMAT_MAX;
	ORBLIT_VIRTUAL_CALL(_get_format, ret);
	return ret;
}

int Texture3D::get_width() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_width, ret);
	return ret;
}

int Texture3D::get_height() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_height, ret);
	return ret;
}

int Texture3D::get_depth() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_depth, ret);
	return ret;
}

bool Texture3D::has_mipmaps() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_mipmaps, ret);
	return ret;
}

Vector<Ref<Image>> Texture3D::get_data() const {
	TypedArray<Image> ret;
	ORBLIT_VIRTUAL_CALL(_get_data, ret);
	Vector<Ref<Image>> data;
	data.resize(ret.size());
	for (int i = 0; i < data.size(); i++) {
		data.write[i] = ret[i];
	}
	return data;
}

void Texture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_format"), &Texture3D::get_format);
	ClassRegistry::bind_method(D_METHOD("get_width"), &Texture3D::get_width);
	ClassRegistry::bind_method(D_METHOD("get_height"), &Texture3D::get_height);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &Texture3D::get_depth);
	ClassRegistry::bind_method(D_METHOD("has_mipmaps"), &Texture3D::has_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_data"), &Texture3D::_get_datai);
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Texture3D::create_placeholder);

	ORBLIT_VIRTUAL_BIND(_get_format);
	ORBLIT_VIRTUAL_BIND(_get_width);
	ORBLIT_VIRTUAL_BIND(_get_height);
	ORBLIT_VIRTUAL_BIND(_get_depth);
	ORBLIT_VIRTUAL_BIND(_has_mipmaps);
	ORBLIT_VIRTUAL_BIND(_get_data);
}

Ref<Resource> Texture3D::create_placeholder() const {
	Ref<PlaceholderTexture3D> placeholder;
	placeholder.instantiate();
	placeholder->set_size(Vector3i(get_width(), get_height(), get_depth()));
	return placeholder;
}

Image::Format TextureLayered::get_format() const {
	Image::Format ret = Image::FORMAT_MAX;
	ORBLIT_VIRTUAL_CALL(_get_format, ret);
	return ret;
}

TextureLayered::LayeredType TextureLayered::get_layered_type() const {
	uint32_t ret = LAYERED_TYPE_2D_ARRAY;
	ORBLIT_VIRTUAL_CALL(_get_layered_type, ret);
	return (LayeredType)ret;
}

int TextureLayered::get_width() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_width, ret);
	return ret;
}

int TextureLayered::get_height() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_height, ret);
	return ret;
}

int TextureLayered::get_layers() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_layers, ret);
	return ret;
}

bool TextureLayered::has_mipmaps() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_mipmaps, ret);
	return ret;
}

Ref<Image> TextureLayered::get_layer_data(int in_layer) const {
	Ref<Image> ret;
	ORBLIT_VIRTUAL_CALL(_get_layer_data, in_layer, ret);
	return ret;
}

void TextureLayered::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_format"), &TextureLayered::get_format);
	ClassRegistry::bind_method(D_METHOD("get_layered_type"), &TextureLayered::get_layered_type);
	ClassRegistry::bind_method(D_METHOD("get_width"), &TextureLayered::get_width);
	ClassRegistry::bind_method(D_METHOD("get_height"), &TextureLayered::get_height);
	ClassRegistry::bind_method(D_METHOD("get_layers"), &TextureLayered::get_layers);
	ClassRegistry::bind_method(D_METHOD("has_mipmaps"), &TextureLayered::has_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_layer_data", "layer"), &TextureLayered::get_layer_data);

	BIND_ENUM_VALUE(LAYERED_TYPE_2D_ARRAY);
	BIND_ENUM_VALUE(LAYERED_TYPE_CUBEMAP);
	BIND_ENUM_VALUE(LAYERED_TYPE_CUBEMAP_ARRAY);

	ORBLIT_VIRTUAL_BIND(_get_format);
	ORBLIT_VIRTUAL_BIND(_get_layered_type);
	ORBLIT_VIRTUAL_BIND(_get_width);
	ORBLIT_VIRTUAL_BIND(_get_height);
	ORBLIT_VIRTUAL_BIND(_get_layers);
	ORBLIT_VIRTUAL_BIND(_has_mipmaps);
	ORBLIT_VIRTUAL_BIND(_get_layer_data, "layer_index");
}
