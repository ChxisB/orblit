/**************************************************************************/
/*  texture_rendering_device.cpp                                                        */

#ifdef RD_ENABLED
#include "texture_rendering_device.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system.h"

////////////////////////////////////////////////////////////////////////////
// Texture2DRD

void Texture2DRD::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture_rd_rid", "texture_rd_rid"), &Texture2DRD::set_texture_rd_rid);
	ClassRegistry::bind_method(D_METHOD("get_texture_rd_rid"), &Texture2DRD::get_texture_rd_rid);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "texture_rd_rid", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_texture_rd_rid", "get_texture_rd_rid");
}

int Texture2DRD::get_width() const {
	return size.width;
}

int Texture2DRD::get_height() const {
	return size.height;
}

RID Texture2DRD::get_rid() const {
	if (texture_rid.is_null()) {
		// We are in trouble, create something temporary.
		texture_rid = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}

	return texture_rid;
}

bool Texture2DRD::has_alpha() const {
	return false;
}

Ref<Image> Texture2DRD::get_image() const {
	RETURN_VALUE_IF_NULL(RS::get_singleton(), Ref<Image>());
	if (texture_rid.is_valid()) {
		return RS::get_singleton()->texture_2d_get(texture_rid);
	} else {
		return Ref<Image>();
	}
}

void Texture2DRD::set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RS::get_singleton());

	if (in_texture_rd_rid.is_valid()) {
		RS::get_singleton()->call_on_render_thread(member_callable(this, &Texture2DRD::_set_texture_rd_rid).bind(in_texture_rd_rid));
	} else if (texture_rid.is_valid()) {
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
		size = Size2i();

		notify_property_list_changed();
		emit_changed();
	}
}

void Texture2DRD::_set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RenderingDevice::get_singleton());
	RETURN_IF(!RenderingDevice::get_singleton()->texture_is_valid(in_texture_rd_rid));

	RenderingDevice::TextureFormat tf = RenderingDevice::get_singleton()->texture_get_format(in_texture_rd_rid);
	RETURN_IF(tf.texture_type != RenderingDevice::TEXTURE_TYPE_2D);
	RETURN_IF(tf.depth > 1);
	RETURN_IF(tf.array_layers > 1);

	size.width = tf.width;
	size.height = tf.height;

	texture_rd_rid = in_texture_rd_rid;

	if (texture_rid.is_valid()) {
		RS::get_singleton()->texture_replace(texture_rid, RS::get_singleton()->texture_rd_create(in_texture_rd_rid));
	} else {
		texture_rid = RS::get_singleton()->texture_rd_create(in_texture_rd_rid);
	}

	notify_property_list_changed();
	emit_changed();
}

RID Texture2DRD::get_texture_rd_rid() const {
	return texture_rd_rid;
}

Texture2DRD::Texture2DRD() {
	size = Size2i();
}

Texture2DRD::~Texture2DRD() {
	if (texture_rid.is_valid()) {
		RETURN_IF_NULL(RS::get_singleton());
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
	}
}

////////////////////////////////////////////////////////////////////////////
// TextureLayeredRD

void TextureLayeredRD::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture_rd_rid", "texture_rd_rid"), &TextureLayeredRD::set_texture_rd_rid);
	ClassRegistry::bind_method(D_METHOD("get_texture_rd_rid"), &TextureLayeredRD::get_texture_rd_rid);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "texture_rd_rid", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_texture_rd_rid", "get_texture_rd_rid");
}

TextureLayered::LayeredType TextureLayeredRD::get_layered_type() const {
	return layer_type;
}

Image::Format TextureLayeredRD::get_format() const {
	return image_format;
}

int TextureLayeredRD::get_width() const {
	return size.width;
}

int TextureLayeredRD::get_height() const {
	return size.height;
}

int TextureLayeredRD::get_layers() const {
	return (int)layers;
}

bool TextureLayeredRD::has_mipmaps() const {
	return mipmaps > 1;
}

RID TextureLayeredRD::get_rid() const {
	if (texture_rid.is_null()) {
		// We are in trouble, create something temporary.
		texture_rid = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}

	return texture_rid;
}

Ref<Image> TextureLayeredRD::get_layer_data(int in_layer) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer, (int)layers, Ref<Image>());
	return RS::get_singleton()->texture_2d_layer_get(texture_rid, in_layer);
}

void TextureLayeredRD::set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RS::get_singleton());

	if (in_texture_rd_rid.is_valid()) {
		RS::get_singleton()->call_on_render_thread(member_callable(this, &TextureLayeredRD::_set_texture_rd_rid).bind(in_texture_rd_rid));
	} else if (texture_rid.is_valid()) {
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
		image_format = Image::FORMAT_MAX;
		size = Size2i();
		layers = 0;
		mipmaps = 0;

		notify_property_list_changed();
		emit_changed();
	}
}

void TextureLayeredRD::_set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RenderingDevice::get_singleton());
	RETURN_IF(!RenderingDevice::get_singleton()->texture_is_valid(in_texture_rd_rid));

	RenderingSystemEnums::TextureLayeredType rs_layer_type;
	RenderingDevice::TextureFormat tf = RenderingDevice::get_singleton()->texture_get_format(in_texture_rd_rid);
	RETURN_IF(tf.texture_type != RenderingDevice::TEXTURE_TYPE_2D_ARRAY && tf.texture_type != RenderingDevice::TEXTURE_TYPE_CUBE && tf.texture_type != RenderingDevice::TEXTURE_TYPE_CUBE_ARRAY);
	RETURN_IF(tf.depth > 1);
	switch (layer_type) {
		case LAYERED_TYPE_2D_ARRAY: {
			RETURN_IF(tf.array_layers <= 1);
			rs_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY;
		} break;
		case LAYERED_TYPE_CUBEMAP: {
			RETURN_IF(tf.array_layers != 6);
			rs_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP;
		} break;
		case LAYERED_TYPE_CUBEMAP_ARRAY: {
			RETURN_IF((tf.array_layers == 0) || ((tf.array_layers % 6) != 0));
			rs_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY;
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("Unknown layer type selected");
		} break;
	}

	size.width = tf.width;
	size.height = tf.height;
	layers = tf.array_layers;
	mipmaps = tf.mipmaps;

	texture_rd_rid = in_texture_rd_rid;

	if (texture_rid.is_valid()) {
		RS::get_singleton()->texture_replace(texture_rid, RS::get_singleton()->texture_rd_create(in_texture_rd_rid, rs_layer_type));
	} else {
		texture_rid = RS::get_singleton()->texture_rd_create(in_texture_rd_rid, rs_layer_type);
	}

	image_format = RS::get_singleton()->texture_get_format(texture_rid);

	notify_property_list_changed();
	emit_changed();
}

RID TextureLayeredRD::get_texture_rd_rid() const {
	return texture_rd_rid;
}

TextureLayeredRD::TextureLayeredRD(LayeredType in_layer_type) {
	layer_type = in_layer_type;
	size = Size2i();
	image_format = Image::FORMAT_MAX;
	layers = 0;
	mipmaps = 0;
}

TextureLayeredRD::~TextureLayeredRD() {
	if (texture_rid.is_valid()) {
		RETURN_IF_NULL(RS::get_singleton());
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
	}
}

////////////////////////////////////////////////////////////////////////////
// Texture3DRD

void Texture3DRD::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture_rd_rid", "texture_rd_rid"), &Texture3DRD::set_texture_rd_rid);
	ClassRegistry::bind_method(D_METHOD("get_texture_rd_rid"), &Texture3DRD::get_texture_rd_rid);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "texture_rd_rid", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_texture_rd_rid", "get_texture_rd_rid");
}

Image::Format Texture3DRD::get_format() const {
	return image_format;
}

int Texture3DRD::get_width() const {
	return size.x;
}

int Texture3DRD::get_height() const {
	return size.y;
}

int Texture3DRD::get_depth() const {
	return size.z;
}

bool Texture3DRD::has_mipmaps() const {
	return mipmaps > 1;
}

RID Texture3DRD::get_rid() const {
	if (texture_rid.is_null()) {
		// We are in trouble, create something temporary.
		texture_rid = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}

	return texture_rid;
}

void Texture3DRD::set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RS::get_singleton());

	if (in_texture_rd_rid.is_valid()) {
		RS::get_singleton()->call_on_render_thread(member_callable(this, &Texture3DRD::_set_texture_rd_rid).bind(in_texture_rd_rid));
	} else if (texture_rid.is_valid()) {
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
		image_format = Image::FORMAT_MAX;
		size = Vector3i();
		mipmaps = 0;

		notify_property_list_changed();
		emit_changed();
	}
}

void Texture3DRD::_set_texture_rd_rid(RID in_texture_rd_rid) {
	RETURN_IF_NULL(RenderingDevice::get_singleton());
	RETURN_IF(!RenderingDevice::get_singleton()->texture_is_valid(in_texture_rd_rid));

	RenderingDevice::TextureFormat tf = RenderingDevice::get_singleton()->texture_get_format(in_texture_rd_rid);
	RETURN_IF(tf.texture_type != RenderingDevice::TEXTURE_TYPE_3D);
	RETURN_IF(tf.array_layers > 1);

	size.x = tf.width;
	size.y = tf.height;
	size.z = tf.depth;
	mipmaps = tf.mipmaps;

	texture_rd_rid = in_texture_rd_rid;

	if (texture_rid.is_valid()) {
		RS::get_singleton()->texture_replace(texture_rid, RS::get_singleton()->texture_rd_create(in_texture_rd_rid));
	} else {
		texture_rid = RS::get_singleton()->texture_rd_create(in_texture_rd_rid);
	}

	image_format = RS::get_singleton()->texture_get_format(texture_rid);

	notify_property_list_changed();
	emit_changed();
}

RID Texture3DRD::get_texture_rd_rid() const {
	return texture_rd_rid;
}

Texture3DRD::Texture3DRD() {
	image_format = Image::FORMAT_MAX;
	size = Vector3i();
	mipmaps = 0;
}

Texture3DRD::~Texture3DRD() {
	if (texture_rid.is_valid()) {
		RETURN_IF_NULL(RS::get_singleton());
		RS::get_singleton()->free_rid(texture_rid);
		texture_rid = RID();
	}
}
#endif // RD_ENABLED
