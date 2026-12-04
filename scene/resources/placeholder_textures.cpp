/**************************************************************************/
/*  placeholder_textures.cpp                                              */

#include "placeholder_textures.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

void PlaceholderTexture2D::set_size(Size2 in_size_arg) {
	size = in_size_arg;
	emit_changed();
}

int PlaceholderTexture2D::get_width() const {
	return size.width;
}

int PlaceholderTexture2D::get_height() const {
	return size.height;
}

bool PlaceholderTexture2D::has_alpha() const {
	return false;
}

Ref<Image> PlaceholderTexture2D::get_image() const {
	return Ref<Image>();
}

RID PlaceholderTexture2D::get_rid() const {
	if (rid.is_null()) {
		rid = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}
	return rid;
}

void PlaceholderTexture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &PlaceholderTexture2D::set_size);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
}

PlaceholderTexture2D::PlaceholderTexture2D() {
}

PlaceholderTexture2D::~PlaceholderTexture2D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (rid.is_valid()) {
		RS::get_singleton()->free_rid(rid);
	}
}

///////////////////////////////////////////////

void PlaceholderTexture3D::set_size(const Vector3i &in_size_arg) {
	size = in_size_arg;
	emit_changed();
}

Vector3i PlaceholderTexture3D::get_size() const {
	return size;
}

Image::Format PlaceholderTexture3D::get_format() const {
	return Image::FORMAT_RGB8;
}

int PlaceholderTexture3D::get_width() const {
	return size.x;
}

int PlaceholderTexture3D::get_height() const {
	return size.y;
}

int PlaceholderTexture3D::get_depth() const {
	return size.z;
}

bool PlaceholderTexture3D::has_mipmaps() const {
	return false;
}

Vector<Ref<Image>> PlaceholderTexture3D::get_data() const {
	return Vector<Ref<Image>>();
}

RID PlaceholderTexture3D::get_rid() const {
	if (rid.is_null()) {
		rid = RenderingSystem::get_singleton()->texture_3d_placeholder_create();
	}
	return rid;
}

void PlaceholderTexture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &PlaceholderTexture3D::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &PlaceholderTexture3D::get_size);
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3I, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
}

PlaceholderTexture3D::PlaceholderTexture3D() {
}
PlaceholderTexture3D::~PlaceholderTexture3D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (rid.is_valid()) {
		RS::get_singleton()->free_rid(rid);
	}
}

/////////////////////////////////////////////////

void PlaceholderTextureLayered::set_size(const Size2i &in_size_arg) {
	size = in_size_arg;
	emit_changed();
}

Size2i PlaceholderTextureLayered::get_size() const {
	return size;
}

void PlaceholderTextureLayered::set_layers(int in_layers) {
	layers = in_layers;
}

Image::Format PlaceholderTextureLayered::get_format() const {
	return Image::FORMAT_RGB8;
}

TextureLayered::LayeredType PlaceholderTextureLayered::get_layered_type() const {
	return layered_type;
}

int PlaceholderTextureLayered::get_width() const {
	return size.x;
}

int PlaceholderTextureLayered::get_height() const {
	return size.y;
}

int PlaceholderTextureLayered::get_layers() const {
	return layers;
}

bool PlaceholderTextureLayered::has_mipmaps() const {
	return false;
}

Ref<Image> PlaceholderTextureLayered::get_layer_data(int in_layer) const {
	return Ref<Image>();
}

RID PlaceholderTextureLayered::get_rid() const {
	if (rid.is_null()) {
		rid = RS::get_singleton()->texture_2d_layered_placeholder_create(RenderingSystemEnums::TextureLayeredType(layered_type));
	}
	return rid;
}

void PlaceholderTextureLayered::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &PlaceholderTextureLayered::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &PlaceholderTextureLayered::get_size);
	ClassRegistry::bind_method(D_METHOD("set_layers", "layers"), &PlaceholderTextureLayered::set_layers);
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layers", PROPERTY_HINT_RANGE, "1,4096"), "set_layers", "get_layers");
}

PlaceholderTextureLayered::PlaceholderTextureLayered(LayeredType in_type_arg) {
	layered_type = in_type_arg;
}
PlaceholderTextureLayered::~PlaceholderTextureLayered() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (rid.is_valid()) {
		RS::get_singleton()->free_rid(rid);
	}
}
