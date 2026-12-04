/**************************************************************************/
/*  canvas_texture.cpp                                                    */

#include "core/object/bind_lists.h"
#include "core/object/class_registry.h"
#include "scene/stage/canvas_item.h"
#include "systems/rendering/rendering_system.h"

/* MAPS */

void CanvasTexture::set_diffuse_texture(const Ref<Texture2D> &in_diffuse) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_diffuse.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	_set_channel(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE, in_diffuse);
}

void CanvasTexture::set_normal_texture(const Ref<Texture2D> &in_normal) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_normal.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	_set_channel(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL, in_normal);
}

void CanvasTexture::set_specular_texture(const Ref<Texture2D> &in_specular) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_specular.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	_set_channel(RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR, in_specular);
}

void CanvasTexture::_set_channel(RenderingSystemEnums::CanvasTextureChannel in_channel, const Ref<Texture2D> &in_texture) {
	if (channels[in_channel] == in_texture) {
		return;
	}
	channels[in_channel] = in_texture;
	const RID rid = in_texture.is_valid() ? in_texture->get_rid() : RID();
	RenderingSystem::get_singleton()->canvas_texture_set_channel(canvas_texture, in_channel, rid);
	emit_changed();
}

/* SHADING AND SAMPLING */

void CanvasTexture::set_specular_color(const Color &in_color) {
	if (specular == in_color) {
		return;
	}
	specular = in_color;
	_push_shading_parameters();
}

void CanvasTexture::set_specular_shininess(real_t in_shininess) {
	if (shininess == in_shininess) {
		return;
	}
	shininess = in_shininess;
	_push_shading_parameters();
}

void CanvasTexture::_push_shading_parameters() {
	RenderingSystem::get_singleton()->canvas_texture_set_shading_parameters(canvas_texture, specular, shininess);
	emit_changed();
}

void CanvasTexture::set_texture_filter(CanvasItem::TextureFilter in_filter) {
	if (texture_filter == in_filter) {
		return;
	}
	texture_filter = in_filter;
	RenderingSystem::get_singleton()->canvas_texture_set_texture_filter(canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter(in_filter));
	emit_changed();
}

void CanvasTexture::set_texture_repeat(CanvasItem::TextureRepeat in_repeat) {
	if (texture_repeat == in_repeat) {
		return;
	}
	texture_repeat = in_repeat;
	RenderingSystem::get_singleton()->canvas_texture_set_texture_repeat(canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat(in_repeat));
	emit_changed();
}

/* TEXTURE INTERFACE */

int CanvasTexture::get_width() const {
	return _diffuse().is_valid() ? _diffuse()->get_width() : 1;
}

int CanvasTexture::get_height() const {
	return _diffuse().is_valid() ? _diffuse()->get_height() : 1;
}

bool CanvasTexture::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	return _diffuse().is_valid() && _diffuse()->is_pixel_opaque(in_x_arg, in_y_arg);
}

bool CanvasTexture::has_alpha() const {
	return _diffuse().is_valid() && _diffuse()->has_alpha();
}

Ref<Image> CanvasTexture::get_image() const {
	return _diffuse().is_valid() ? _diffuse()->get_image() : Ref<Image>();
}

RID CanvasTexture::get_rid() const {
	return canvas_texture;
}

/* LIFETIME */

void CanvasTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_diffuse_texture", "texture"), &CanvasTexture::set_diffuse_texture);
	ClassRegistry::bind_method(D_METHOD("get_diffuse_texture"), &CanvasTexture::get_diffuse_texture);
	ClassRegistry::bind_method(D_METHOD("set_normal_texture", "texture"), &CanvasTexture::set_normal_texture);
	ClassRegistry::bind_method(D_METHOD("get_normal_texture"), &CanvasTexture::get_normal_texture);
	ClassRegistry::bind_method(D_METHOD("set_specular_texture", "texture"), &CanvasTexture::set_specular_texture);
	ClassRegistry::bind_method(D_METHOD("get_specular_texture"), &CanvasTexture::get_specular_texture);
	ClassRegistry::bind_method(D_METHOD("set_specular_color", "color"), &CanvasTexture::set_specular_color);
	ClassRegistry::bind_method(D_METHOD("get_specular_color"), &CanvasTexture::get_specular_color);
	ClassRegistry::bind_method(D_METHOD("set_specular_shininess", "shininess"), &CanvasTexture::set_specular_shininess);
	ClassRegistry::bind_method(D_METHOD("get_specular_shininess"), &CanvasTexture::get_specular_shininess);
	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "filter"), &CanvasTexture::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &CanvasTexture::get_texture_filter);
	ClassRegistry::bind_method(D_METHOD("set_texture_repeat", "repeat"), &CanvasTexture::set_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_texture_repeat"), &CanvasTexture::get_texture_repeat);

	const StringName owner = get_static_class_name();
	const String texture_class = Texture2D::get_static_class_name();
	add_bound_group(owner, "Diffuse", "diffuse_",
			{ { { Variant::OBJECT, "diffuse_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_class }, "set_diffuse_texture", "get_diffuse_texture" } });
	add_bound_group(owner, "NormalMap", "normal_",
			{ { { Variant::OBJECT, "normal_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_class }, "set_normal_texture", "get_normal_texture" } });
	add_bound_group(owner, "Specular", "specular_",
			{ { { Variant::OBJECT, "specular_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_class }, "set_specular_texture", "get_specular_texture" },
					{ { Variant::COLOR, "specular_color", PROPERTY_HINT_COLOR_NO_ALPHA }, "set_specular_color", "get_specular_color" },
					{ { Variant::FLOAT, "specular_shininess", PROPERTY_HINT_RANGE, "0,1,0.01" }, "set_specular_shininess", "get_specular_shininess" } });
	add_bound_group(owner, "Texture", "texture_",
			{ { { Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Inherit,Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic" }, "set_texture_filter", "get_texture_filter" },
					{ { Variant::INT, "texture_repeat", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled,Mirror" }, "set_texture_repeat", "get_texture_repeat" } });
}

CanvasTexture::CanvasTexture() {
	canvas_texture = RenderingSystem::get_singleton()->canvas_texture_create();
}

CanvasTexture::~CanvasTexture() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(canvas_texture);
}
