/**************************************************************************/
/*  mesh_texture.cpp                                                      */

#include "mesh_texture.h"

#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "systems/rendering/rendering_system.h"

int MeshTexture::get_width() const {
	return size.width;
}

int MeshTexture::get_height() const {
	return size.height;
}

RID MeshTexture::get_rid() const {
	return RID();
}

bool MeshTexture::has_alpha() const {
	return false;
}

void MeshTexture::set_mesh(const Ref<Mesh> &in_mesh) {
	mesh = in_mesh;
}

Ref<Mesh> MeshTexture::get_mesh() const {
	return mesh;
}

void MeshTexture::set_image_size(const Size2 &in_size_arg) {
	size = in_size_arg;
}

Size2 MeshTexture::get_image_size() const {
	return size;
}

void MeshTexture::set_base_texture(const Ref<Texture2D> &in_texture) {
	base_texture = in_texture;
}

Ref<Texture2D> MeshTexture::get_base_texture() const {
	return base_texture;
}

void MeshTexture::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if (mesh.is_null() || base_texture.is_null()) {
		return;
	}
	Transform2D xform;
	xform.set_origin(in_pos_arg);
	if (in_transpose) {
		SWAP(xform.columns[0][1], xform.columns[1][0]);
		SWAP(xform.columns[0][0], xform.columns[1][1]);
	}
	RenderingSystem::get_singleton()->canvas_item_add_mesh(in_canvas_item, mesh->get_rid(), xform, in_modulate, base_texture->get_rid());
}

void MeshTexture::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if (mesh.is_null() || base_texture.is_null()) {
		return;
	}
	Transform2D xform;
	Vector2 origin = in_rect_arg.position;
	if (in_rect_arg.size.x < 0) {
		origin.x += size.x;
	}
	if (in_rect_arg.size.y < 0) {
		origin.y += size.y;
	}
	xform.set_origin(origin);
	xform.set_scale(in_rect_arg.size / size);

	if (in_transpose) {
		SWAP(xform.columns[0][1], xform.columns[1][0]);
		SWAP(xform.columns[0][0], xform.columns[1][1]);
	}
	RenderingSystem::get_singleton()->canvas_item_add_mesh(in_canvas_item, mesh->get_rid(), xform, in_modulate, base_texture->get_rid());
}

void MeshTexture::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if (mesh.is_null() || base_texture.is_null()) {
		return;
	}
	Transform2D xform;
	Vector2 origin = in_rect_arg.position;
	if (in_rect_arg.size.x < 0) {
		origin.x += size.x;
	}
	if (in_rect_arg.size.y < 0) {
		origin.y += size.y;
	}
	xform.set_origin(origin);
	xform.set_scale(in_rect_arg.size / size);

	if (in_transpose) {
		SWAP(xform.columns[0][1], xform.columns[1][0]);
		SWAP(xform.columns[0][0], xform.columns[1][1]);
	}
	RenderingSystem::get_singleton()->canvas_item_add_mesh(in_canvas_item, mesh->get_rid(), xform, in_modulate, base_texture->get_rid());
}

bool MeshTexture::get_rect_region(const Rect2 &in_rect_arg, const Rect2 &in_src_rect, Rect2 &out_rect_arg, Rect2 &out_src_rect) const {
	out_rect_arg = in_rect_arg;
	out_src_rect = in_src_rect;
	return true;
}

bool MeshTexture::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	return true;
}

void MeshTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &MeshTexture::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &MeshTexture::get_mesh);
	ClassRegistry::bind_method(D_METHOD("set_image_size", "size"), &MeshTexture::set_image_size);
	ClassRegistry::bind_method(D_METHOD("get_image_size"), &MeshTexture::get_image_size);
	ClassRegistry::bind_method(D_METHOD("set_base_texture", "texture"), &MeshTexture::set_base_texture);
	ClassRegistry::bind_method(D_METHOD("get_base_texture"), &MeshTexture::get_base_texture);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, Mesh::get_static_class_name()), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "base_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_base_texture", "get_base_texture");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "image_size", PROPERTY_HINT_RANGE, "0,16384,1,suffix:px"), "set_image_size", "get_image_size");
}

MeshTexture::MeshTexture() {
}
