/**************************************************************************/
/*  sprite_spatial.cpp                                                    */

#include "sprite_spatial.h"

#include "core/config/engine.h"
#include "core/math/triangle_mesh.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/atlas_texture.h"
#include "systems/rendering/rendering_system.h"

// The corners of a rect in the plane that faces the axis. A 2D rect grows downward and a 3D one
// upward, so they run (0, h), (w, h), (w, 0) and (0, 0).
static void _get_quad(const Rect2 &in_rect, real_t in_pixel_size, Vector3::Axis in_axis, Vector3 (&out_corners)[4]) {
	const Vector2 points[4] = {
		(in_rect.position + Vector2(0, in_rect.size.y)) * in_pixel_size,
		(in_rect.position + in_rect.size) * in_pixel_size,
		(in_rect.position + Vector2(in_rect.size.x, 0)) * in_pixel_size,
		in_rect.position * in_pixel_size,
	};

	int x_axis = (in_axis + 1) % 3;
	int y_axis = (in_axis + 2) % 3;
	if (in_axis != Vector3::AXIS_Z) {
		SWAP(x_axis, y_axis);
	}
	for (int i = 0; i < 4; i++) {
		Vector3 corner;
		// The front of the X and Y planes mirrors one of the two directions.
		corner[x_axis] = in_axis == Vector3::AXIS_X ? -points[i].x : points[i].x;
		corner[y_axis] = in_axis == Vector3::AXIS_Y ? -points[i].y : points[i].y;
		out_corners[i] = corner;
	}
}

static AABB _get_bounds(const Vector3 (&in_corners)[4]) {
	AABB bounds(in_corners[0], Vector3());
	for (int i = 1; i < 4; i++) {
		bounds.expand_to(in_corners[i]);
	}
	return bounds;
}

// Packs an octahedral encoding into the two 16 bit halves the vertex format holds.
static uint32_t _pack_octahedral(const Vector2 &in_encoded) {
	const uint32_t x = (uint16_t)CLAMP(in_encoded.x * 65535, 0, 65535);
	const uint32_t y = (uint16_t)CLAMP(in_encoded.y * 65535, 0, 65535);
	return x | (y << 16);
}

static uint32_t _pack_tangent(const Plane &in_tangent) {
	const uint32_t packed = _pack_octahedral(in_tangent.normal.octahedron_tangent_encode(in_tangent.d));
	// (0, 1) and (1, 1) decode alike, but (0, 1) reads as a compressed surface.
	return packed == 4294901760 ? 4294967295 : packed;
}

Color SpriteBase3D::_get_color_accum() {
	if (color_dirty) {
		color_accum = (parent_sprite ? parent_sprite->_get_color_accum() : Color(1, 1, 1, 1)) * modulate;
		color_dirty = false;
	}
	return color_accum;
}

void SpriteBase3D::_propagate_color_changed() {
	if (color_dirty) {
		return;
	}
	color_dirty = true;
	_queue_redraw();
	for (SpriteBase3D *child : children) {
		child->_propagate_color_changed();
	}
}

// Sprites tint the sprites below them, so each one keeps a link to its sprite parent.
void SpriteBase3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_im_update();
		} break;

		case NOTIFICATION_PARENTED: {
			parent_sprite = Object::cast_to<SpriteBase3D>(get_parent());
			if (parent_sprite) {
				parent_link = parent_sprite->children.push_back(this);
				_propagate_color_changed();
			}
		} break;

		case NOTIFICATION_UNPARENTED: {
			if (parent_sprite) {
				parent_sprite->children.erase(parent_link);
				parent_link = nullptr;
				parent_sprite = nullptr;
				_propagate_color_changed();
			}
		} break;
	}
}

Point2 SpriteBase3D::_get_origin(const Size2 &in_size) const {
	return centered ? offset - in_size / 2 : offset;
}

void SpriteBase3D::_get_uvs(const Rect2 &in_src_rect, const Vector2 &in_texture_size, Vector2 (&out_uvs)[4]) const {
	out_uvs[0] = in_src_rect.position / in_texture_size;
	out_uvs[1] = (in_src_rect.position + Vector2(in_src_rect.size.x, 0)) / in_texture_size;
	out_uvs[2] = (in_src_rect.position + in_src_rect.size) / in_texture_size;
	out_uvs[3] = (in_src_rect.position + Vector2(0, in_src_rect.size.y)) / in_texture_size;

	if (hflip) {
		SWAP(out_uvs[0], out_uvs[1]);
		SWAP(out_uvs[2], out_uvs[3]);
	}
	if (vflip) {
		SWAP(out_uvs[0], out_uvs[3]);
		SWAP(out_uvs[1], out_uvs[2]);
	}
}

// A sprite that turns to the camera can reach any point within its furthest corner.
void SpriteBase3D::_widen_for_billboard(AABB &io_bounds, const Rect2 &in_rect) const {
	const real_t across = MAX(Math::abs(in_rect.position.x) * pixel_size, (in_rect.position.x + in_rect.size.x) * pixel_size);
	const real_t along = MAX(Math::abs(in_rect.position.y) * pixel_size, (in_rect.position.y + in_rect.size.y) * pixel_size);

	if (billboard_mode == StandardMaterial3D::BILLBOARD_ENABLED) {
		const real_t reach = MAX(across, along);
		io_bounds.position = Vector3(-reach, -reach, -reach);
		io_bounds.size = Vector3(reach * 2.0, reach * 2.0, reach * 2.0);
	} else if (billboard_mode == StandardMaterial3D::BILLBOARD_FIXED_Y) {
		const real_t reach = axis == Vector3::AXIS_Y ? MAX(across, along) : across;
		io_bounds.position.x = -reach;
		io_bounds.position.z = -reach;
		io_bounds.size.x = reach * 2.0;
		io_bounds.size.z = reach * 2.0;
	}
}

// Writes straight into the surface buffers. All but position and UV is stored compressed.
void SpriteBase3D::_write_quad(const Vector3 (&in_corners)[4], const Vector2 (&in_uvs)[4]) {
	Vector3 normal;
	normal[axis] = 1.0;
	const uint32_t packed_normal = _pack_octahedral(normal.octahedron_encode());
	const uint32_t packed_tangent = _pack_tangent(axis == Vector3::AXIS_X ? Plane(0, 0, -1, 1) : Plane(1, 0, 0, 1));

	const Color color = _get_color_accum();
	const uint8_t packed_color[4] = {
		uint8_t(CLAMP(color.r * 255.0, 0.0, 255.0)),
		uint8_t(CLAMP(color.g * 255.0, 0.0, 255.0)),
		uint8_t(CLAMP(color.b * 255.0, 0.0, 255.0)),
		uint8_t(CLAMP(color.a * 255.0, 0.0, 255.0))
	};

	uint8_t *vertices = vertex_buffer.ptrw();
	uint8_t *attributes = attribute_buffer.ptrw();
	for (int i = 0; i < 4; i++) {
		const float uv[2] = { (float)in_uvs[i].x, (float)in_uvs[i].y };
		const float position[3] = { (float)in_corners[i].x, (float)in_corners[i].y, (float)in_corners[i].z };
		uint8_t *attribute = &attributes[i * attrib_stride];
		uint8_t *normal_tangent = &vertices[i * normal_tangent_stride];

		memcpy(&vertices[i * vertex_stride + mesh_surface_offsets[RenderingSystemEnums::ARRAY_VERTEX]], position, sizeof(float) * 3);
		memcpy(&normal_tangent[mesh_surface_offsets[RenderingSystemEnums::ARRAY_NORMAL]], &packed_normal, 4);
		memcpy(&normal_tangent[mesh_surface_offsets[RenderingSystemEnums::ARRAY_TANGENT]], &packed_tangent, 4);
		memcpy(&attribute[mesh_surface_offsets[RenderingSystemEnums::ARRAY_TEX_UV]], uv, 8);
		memcpy(&attribute[mesh_surface_offsets[RenderingSystemEnums::ARRAY_COLOR]], packed_color, 4);
	}
}

BaseMaterial3D::Transparency SpriteBase3D::_get_transparency() const {
	if (!flags[FLAG_TRANSPARENT]) {
		return BaseMaterial3D::Transparency::TRANSPARENCY_DISABLED;
	}
	switch (alpha_cut) {
		case ALPHA_CUT_DISCARD:
			return BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_SCISSOR;
		case ALPHA_CUT_OPAQUE_PREPASS:
			return BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_DEPTH_PRE_PASS;
		case ALPHA_CUT_HASH:
			return BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_HASH;
		default:
			return BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA;
	}
}

void SpriteBase3D::_update_material(const Ref<Texture2D> &in_texture, bool in_repeats) {
	RS::get_singleton()->material_set_param(material, "alpha_scissor_threshold", alpha_scissor_threshold);
	RS::get_singleton()->material_set_param(material, "alpha_hash_scale", alpha_hash_scale);
	RS::get_singleton()->material_set_param(material, "alpha_antialiasing_edge", alpha_antialiasing_edge);

	// Sprites share the built in shaders, one for each combination of these settings.
	RID shader_rid;
	StandardMaterial3D::get_material_for_2d(flags[FLAG_SHADED], _get_transparency(), flags[FLAG_DOUBLE_SIDED], billboard_mode == StandardMaterial3D::BILLBOARD_ENABLED, billboard_mode == StandardMaterial3D::BILLBOARD_FIXED_Y, false, flags[FLAG_DISABLE_DEPTH_TEST], flags[FLAG_FIXED_SIZE], texture_filter, alpha_antialiasing_mode, in_repeats, &shader_rid);

	if (last_shader != shader_rid) {
		RS::get_singleton()->material_set_shader(material, shader_rid);
		last_shader = shader_rid;
	}
	if (last_texture != in_texture->get_rid()) {
		RS::get_singleton()->material_set_param(material, "texture_albedo", in_texture->get_rid());
		RS::get_singleton()->material_set_param(material, "albedo_texture_size", Vector2i(in_texture->get_width(), in_texture->get_height()));
		last_texture = in_texture->get_rid();
	}
	if (alpha_cut == ALPHA_CUT_DISABLED) {
		RS::get_singleton()->material_set_render_priority(material, render_priority);
		RS::get_singleton()->mesh_surface_set_material(mesh, 0, material);
	}
}

void SpriteBase3D::draw_texture_rect(Ref<Texture2D> in_texture, Rect2 in_dst_rect, Rect2 in_src_rect) {
	RETURN_IF(in_texture.is_null());

	Rect2 rect;
	Rect2 src_rect;
	if (!in_texture->get_rect_region(in_dst_rect, in_src_rect, rect, src_rect)) {
		return;
	}
	if (rect.size.x == 0 || rect.size.y == 0) {
		return;
	}
	// Mirror the rect inside the destination, so margins stay on their side once Y points up.
	rect.position.y = (in_dst_rect.position.y + in_dst_rect.size.y) - ((rect.position.y + rect.size.y) - in_dst_rect.position.y);

	// An atlas texture takes its UVs from the whole atlas.
	Vector2 texture_size = in_texture->get_size();
	const Ref<AtlasTexture> atlas_texture = in_texture;
	if (atlas_texture.is_valid()) {
		texture_size = Vector2(atlas_texture->get_atlas()->get_width(), atlas_texture->get_atlas()->get_height());
	}
	Vector2 uvs[4];
	_get_uvs(src_rect, texture_size, uvs);
	const bool repeats = (MIN(uvs[0].x, uvs[2].x) < 0.0) || (MIN(uvs[0].y, uvs[2].y) < 0.0) || (MAX(uvs[0].x, uvs[2].x) > 1.0) || (MAX(uvs[0].y, uvs[2].y) > 1.0);

	Vector3 corners[4];
	_get_quad(rect, pixel_size, axis, corners);
	_write_quad(corners, uvs);
	AABB bounds = _get_bounds(corners);
	_widen_for_billboard(bounds, rect);

	RS::get_singleton()->mesh_surface_update_vertex_region(mesh, 0, 0, vertex_buffer);
	RS::get_singleton()->mesh_surface_update_attribute_region(mesh, 0, 0, attribute_buffer);
	RS::get_singleton()->mesh_set_custom_aabb(mesh, bounds);
	set_aabb(bounds);

	_update_material(in_texture, repeats);
}

void SpriteBase3D::set_centered(bool in_center) {
	_set_and_redraw(centered, in_center);
}

bool SpriteBase3D::is_centered() const {
	return centered;
}

void SpriteBase3D::set_offset(const Point2 &in_offset_arg) {
	_set_and_redraw(offset, in_offset_arg);
}

Point2 SpriteBase3D::get_offset() const {
	return offset;
}

void SpriteBase3D::set_flip_h(bool in_flip) {
	_set_and_redraw(hflip, in_flip);
}

bool SpriteBase3D::is_flipped_h() const {
	return hflip;
}

void SpriteBase3D::set_flip_v(bool in_flip) {
	_set_and_redraw(vflip, in_flip);
}

bool SpriteBase3D::is_flipped_v() const {
	return vflip;
}

void SpriteBase3D::set_modulate(const Color &in_color) {
	if (modulate == in_color) {
		return;
	}
	modulate = in_color;
	_propagate_color_changed();
	_queue_redraw();
}

Color SpriteBase3D::get_modulate() const {
	return modulate;
}

void SpriteBase3D::set_render_priority(int in_priority) {
	RETURN_IF(in_priority < RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN || in_priority > RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX);
	_set_and_redraw(render_priority, in_priority);
}

int SpriteBase3D::get_render_priority() const {
	return render_priority;
}

void SpriteBase3D::set_pixel_size(real_t in_amount) {
	_set_and_redraw(pixel_size, in_amount);
}

real_t SpriteBase3D::get_pixel_size() const {
	return pixel_size;
}

void SpriteBase3D::set_axis(Vector3::Axis in_axis) {
	RETURN_IF_BAD_INDEX(in_axis, 3);
	_set_and_redraw(axis, in_axis);
}

Vector3::Axis SpriteBase3D::get_axis() const {
	return axis;
}

void SpriteBase3D::_im_update() {
	if (!redraw_needed) {
		return;
	}
	_draw();
	redraw_needed = false;
	pending_update = false;
}

// Draws once at the end of the frame, however many settings changed.
void SpriteBase3D::_queue_redraw() {
	redraw_needed = true;
	if (!is_inside_stage() || pending_update) {
		return;
	}
	triangle_mesh.unref();
	update_gizmos();

	pending_update = true;
	member_callable(this, &SpriteBase3D::_im_update).call_deferred();
}

AABB SpriteBase3D::get_aabb() const {
	return aabb;
}

Ref<TriangleMesh> SpriteBase3D::generate_triangle_mesh() const {
	if (triangle_mesh.is_valid()) {
		return triangle_mesh;
	}
	const Rect2 rect = get_item_rect();
	if (rect.size.x == 0 || rect.size.y == 0) {
		return Ref<TriangleMesh>();
	}

	Vector3 corners[4];
	_get_quad(rect, pixel_size, axis, corners);

	// Two triangles that share the diagonal from the first corner.
	Vector<Vector3> faces = { corners[0], corners[1], corners[2], corners[0], corners[2], corners[3] };
	triangle_mesh.instantiate();
	triangle_mesh->create(faces);
	return triangle_mesh;
}

void SpriteBase3D::set_draw_flag(DrawFlags p_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(p_flag, FLAG_MAX);
	_set_and_redraw(flags[p_flag], in_enable);
}

bool SpriteBase3D::get_draw_flag(DrawFlags p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, FLAG_MAX, false);
	return flags[p_flag];
}

void SpriteBase3D::set_alpha_cut_mode(AlphaCutMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, ALPHA_CUT_MAX);
	_set_and_redraw(alpha_cut, in_mode);
}

SpriteBase3D::AlphaCutMode SpriteBase3D::get_alpha_cut_mode() const {
	return alpha_cut;
}

void SpriteBase3D::set_alpha_hash_scale(float in_hash_scale) {
	_set_and_redraw(alpha_hash_scale, in_hash_scale);
}

float SpriteBase3D::get_alpha_hash_scale() const {
	return alpha_hash_scale;
}

void SpriteBase3D::set_alpha_scissor_threshold(float in_threshold) {
	_set_and_redraw(alpha_scissor_threshold, in_threshold);
}

float SpriteBase3D::get_alpha_scissor_threshold() const {
	return alpha_scissor_threshold;
}

void SpriteBase3D::set_alpha_antialiasing(BaseMaterial3D::AlphaAntiAliasing in_alpha_aa) {
	_set_and_redraw(alpha_antialiasing_mode, in_alpha_aa);
}

BaseMaterial3D::AlphaAntiAliasing SpriteBase3D::get_alpha_antialiasing() const {
	return alpha_antialiasing_mode;
}

void SpriteBase3D::set_alpha_antialiasing_edge(float in_edge) {
	_set_and_redraw(alpha_antialiasing_edge, in_edge);
}

float SpriteBase3D::get_alpha_antialiasing_edge() const {
	return alpha_antialiasing_edge;
}

void SpriteBase3D::set_billboard_mode(StandardMaterial3D::BillboardMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, 3); // Particle billboards are not available to sprites.
	_set_and_redraw(billboard_mode, in_mode);
}

StandardMaterial3D::BillboardMode SpriteBase3D::get_billboard_mode() const {
	return billboard_mode;
}

void SpriteBase3D::set_texture_filter(StandardMaterial3D::TextureFilter in_filter) {
	_set_and_redraw(texture_filter, in_filter);
}

StandardMaterial3D::TextureFilter SpriteBase3D::get_texture_filter() const {
	return texture_filter;
}

void SpriteBase3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_centered", "centered"), &SpriteBase3D::set_centered);
	ClassRegistry::bind_method(D_METHOD("is_centered"), &SpriteBase3D::is_centered);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &SpriteBase3D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &SpriteBase3D::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_flip_h", "flip_h"), &SpriteBase3D::set_flip_h);
	ClassRegistry::bind_method(D_METHOD("is_flipped_h"), &SpriteBase3D::is_flipped_h);

	ClassRegistry::bind_method(D_METHOD("set_flip_v", "flip_v"), &SpriteBase3D::set_flip_v);
	ClassRegistry::bind_method(D_METHOD("is_flipped_v"), &SpriteBase3D::is_flipped_v);

	ClassRegistry::bind_method(D_METHOD("set_modulate", "modulate"), &SpriteBase3D::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &SpriteBase3D::get_modulate);

	ClassRegistry::bind_method(D_METHOD("set_render_priority", "priority"), &SpriteBase3D::set_render_priority);
	ClassRegistry::bind_method(D_METHOD("get_render_priority"), &SpriteBase3D::get_render_priority);

	ClassRegistry::bind_method(D_METHOD("set_pixel_size", "pixel_size"), &SpriteBase3D::set_pixel_size);
	ClassRegistry::bind_method(D_METHOD("get_pixel_size"), &SpriteBase3D::get_pixel_size);

	ClassRegistry::bind_method(D_METHOD("set_axis", "axis"), &SpriteBase3D::set_axis);
	ClassRegistry::bind_method(D_METHOD("get_axis"), &SpriteBase3D::get_axis);

	ClassRegistry::bind_method(D_METHOD("set_draw_flag", "flag", "enabled"), &SpriteBase3D::set_draw_flag);
	ClassRegistry::bind_method(D_METHOD("get_draw_flag", "flag"), &SpriteBase3D::get_draw_flag);

	ClassRegistry::bind_method(D_METHOD("set_alpha_cut_mode", "mode"), &SpriteBase3D::set_alpha_cut_mode);
	ClassRegistry::bind_method(D_METHOD("get_alpha_cut_mode"), &SpriteBase3D::get_alpha_cut_mode);

	ClassRegistry::bind_method(D_METHOD("set_alpha_scissor_threshold", "threshold"), &SpriteBase3D::set_alpha_scissor_threshold);
	ClassRegistry::bind_method(D_METHOD("get_alpha_scissor_threshold"), &SpriteBase3D::get_alpha_scissor_threshold);

	ClassRegistry::bind_method(D_METHOD("set_alpha_hash_scale", "threshold"), &SpriteBase3D::set_alpha_hash_scale);
	ClassRegistry::bind_method(D_METHOD("get_alpha_hash_scale"), &SpriteBase3D::get_alpha_hash_scale);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing", "alpha_aa"), &SpriteBase3D::set_alpha_antialiasing);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing"), &SpriteBase3D::get_alpha_antialiasing);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing_edge", "edge"), &SpriteBase3D::set_alpha_antialiasing_edge);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing_edge"), &SpriteBase3D::get_alpha_antialiasing_edge);

	ClassRegistry::bind_method(D_METHOD("set_billboard_mode", "mode"), &SpriteBase3D::set_billboard_mode);
	ClassRegistry::bind_method(D_METHOD("get_billboard_mode"), &SpriteBase3D::get_billboard_mode);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "mode"), &SpriteBase3D::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &SpriteBase3D::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("get_item_rect"), &SpriteBase3D::get_item_rect);
	ClassRegistry::bind_method(D_METHOD("generate_triangle_mesh"), &SpriteBase3D::generate_triangle_mesh);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "centered"), "set_centered", "is_centered");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_h"), "set_flip_h", "is_flipped_h");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_v"), "set_flip_v", "is_flipped_v");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "modulate"), "set_modulate", "get_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pixel_size", PROPERTY_HINT_RANGE, "0.0001,128,0.0000001,suffix:m"), "set_pixel_size", "get_pixel_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "axis", PROPERTY_HINT_ENUM, "X-Axis,Y-Axis,Z-Axis"), "set_axis", "get_axis");
	ADD_GROUP("Flags", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "billboard", PROPERTY_HINT_ENUM, "Disabled,Enabled,Y-Billboard"), "set_billboard_mode", "get_billboard_mode");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "transparent"), "set_draw_flag", "get_draw_flag", FLAG_TRANSPARENT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "shaded"), "set_draw_flag", "get_draw_flag", FLAG_SHADED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "double_sided"), "set_draw_flag", "get_draw_flag", FLAG_DOUBLE_SIDED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "no_depth_test"), "set_draw_flag", "get_draw_flag", FLAG_DISABLE_DEPTH_TEST);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "fixed_size"), "set_draw_flag", "get_draw_flag", FLAG_FIXED_SIZE);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alpha_cut", PROPERTY_HINT_ENUM, "Disabled,Discard,Opaque Pre-Pass,Alpha Hash"), "set_alpha_cut_mode", "get_alpha_cut_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_scissor_threshold", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_alpha_scissor_threshold", "get_alpha_scissor_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_hash_scale", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_alpha_hash_scale", "get_alpha_hash_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alpha_antialiasing_mode", PROPERTY_HINT_ENUM, "Disabled,Alpha Edge Blend,Alpha Edge Clip"), "set_alpha_antialiasing", "get_alpha_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_antialiasing_edge", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_alpha_antialiasing_edge", "get_alpha_antialiasing_edge");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_priority", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN) + "," + itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX) + ",1"), "set_render_priority", "get_render_priority");

	BIND_ENUM_VALUE(FLAG_TRANSPARENT);
	BIND_ENUM_VALUE(FLAG_SHADED);
	BIND_ENUM_VALUE(FLAG_DOUBLE_SIDED);
	BIND_ENUM_VALUE(FLAG_DISABLE_DEPTH_TEST);
	BIND_ENUM_VALUE(FLAG_FIXED_SIZE);
	BIND_ENUM_VALUE(FLAG_MAX);

	BIND_ENUM_VALUE(ALPHA_CUT_DISABLED);
	BIND_ENUM_VALUE(ALPHA_CUT_DISCARD);
	BIND_ENUM_VALUE(ALPHA_CUT_OPAQUE_PREPASS);
	BIND_ENUM_VALUE(ALPHA_CUT_HASH);
}

// Four corners at the origin. Drawing fills in the real values.
static Array _make_blank_quad_arrays() {
	PackedVector3Array positions;
	PackedVector3Array normals;
	PackedFloat32Array tangents;
	PackedColorArray colors;
	PackedVector2Array uvs;
	positions.resize(4);
	normals.resize(4);
	tangents.resize(16);
	colors.resize(4);
	uvs.resize(4);
	positions.fill(Vector3());
	normals.fill(Vector3(0.0, 0.0, 1.0));
	colors.fill(Color(1.0, 1.0, 1.0, 1.0));
	uvs.fill(Vector2());
	for (int i = 0; i < 16; i++) {
		tangents.write[i] = (i % 4 == 0 || i % 4 == 3) ? 1.0 : 0.0;
	}

	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = positions;
	arrays[RenderingSystemEnums::ARRAY_NORMAL] = normals;
	arrays[RenderingSystemEnums::ARRAY_TANGENT] = tangents;
	arrays[RenderingSystemEnums::ARRAY_COLOR] = colors;
	arrays[RenderingSystemEnums::ARRAY_TEX_UV] = uvs;
	arrays[RenderingSystemEnums::ARRAY_INDEX] = PackedInt32Array({ 0, 1, 2, 0, 2, 3 });
	return arrays;
}

SpriteBase3D::SpriteBase3D() {
	flags[FLAG_TRANSPARENT] = true;
	flags[FLAG_DOUBLE_SIDED] = true;

	material = RenderingSystem::get_singleton()->material_create();
	// The names match the shader that StandardMaterial3D builds.
	const struct {
		const char *name;
		Variant value;
	} defaults[] = {
		{ "albedo", Color(1, 1, 1, 1) },
		{ "specular", 0.5 },
		{ "metallic", 0.0 },
		{ "roughness", 1.0 },
		{ "uv1_offset", Vector3(0, 0, 0) },
		{ "uv1_scale", Vector3(1, 1, 1) },
		{ "uv2_offset", Vector3(0, 0, 0) },
		{ "uv2_scale", Vector3(1, 1, 1) },
	};
	for (const auto &param : defaults) {
		RS::get_singleton()->material_set_param(material, param.name, param.value);
	}

	mesh = RenderingSystem::get_singleton()->mesh_create();
	RenderingSystemTypes::SurfaceData surface;
	RS::get_singleton()->mesh_create_surface_data_from_arrays(&surface, RenderingSystemEnums::PRIMITIVE_TRIANGLES, _make_blank_quad_arrays());
	mesh_surface_format = surface.format;
	vertex_buffer = surface.vertex_data;
	attribute_buffer = surface.attribute_data;
	surface.material = material;

	RS::get_singleton()->mesh_surface_make_offsets_from_format(surface.format, surface.vertex_count, surface.index_count, mesh_surface_offsets, vertex_stride, normal_tangent_stride, attrib_stride, skin_stride);
	RS::get_singleton()->mesh_add_surface(mesh, surface);
	set_base(mesh);
}

SpriteBase3D::~SpriteBase3D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(mesh);
	RenderingSystem::get_singleton()->free_rid(material);
}

void Sprite3D::_draw() {
	if (get_base() != get_mesh()) {
		set_base(get_mesh());
	}
	if (texture.is_null()) {
		set_base(RID());
		return;
	}
	const Vector2 texture_size = texture->get_size();
	if (texture_size.x == 0 || texture_size.y == 0) {
		return;
	}

	const Rect2 sheet = region ? region_rect : Rect2(0, 0, texture->get_width(), texture->get_height());
	const Size2 frame_size = sheet.size / Size2(hframes, vframes);
	const Point2 frame_position = sheet.position + Point2(frame % hframes, frame / hframes) * frame_size;

	draw_texture_rect(texture, Rect2(_get_origin(frame_size), frame_size), Rect2(frame_position, frame_size));
}

void Sprite3D::set_texture(const Ref<Texture2D> &in_texture) {
	if (in_texture == texture) {
		return;
	}
	const Callable redraw = member_callable(static_cast<SpriteBase3D *>(this), &Sprite3D::_queue_redraw);
	if (texture.is_valid()) {
		texture->disconnect(CoreStringName(changed), redraw);
	}
	texture = in_texture;
	if (texture.is_valid()) {
		texture->connect(CoreStringName(changed), redraw);
	}
	_queue_redraw();
	emit_signal(SCENE_NAME(texture_changed));
}

Ref<Texture2D> Sprite3D::get_texture() const {
	return texture;
}

void Sprite3D::set_region_enabled(bool in_region_arg) {
	if (in_region_arg == region) {
		return;
	}
	region = in_region_arg;
	_queue_redraw();
	notify_property_list_changed();
}

bool Sprite3D::is_region_enabled() const {
	return region;
}

void Sprite3D::set_region_rect(const Rect2 &in_region_rect) {
	if (region_rect == in_region_rect) {
		return;
	}
	region_rect = in_region_rect;
	// The rect only shows while the region is in use.
	if (region) {
		_queue_redraw();
	}
}

Rect2 Sprite3D::get_region_rect() const {
	return region_rect;
}

void Sprite3D::set_frame(int in_frame_arg) {
	RETURN_IF_BAD_INDEX(in_frame_arg, int64_t(vframes) * hframes);
	if (frame == in_frame_arg) {
		return;
	}
	frame = in_frame_arg;
	_queue_redraw();
	emit_signal(SCENE_NAME(frame_changed));
}

int Sprite3D::get_frame() const {
	return frame;
}

void Sprite3D::set_frame_coords(const Vector2i &in_coord) {
	RETURN_IF_BAD_INDEX(in_coord.x, hframes);
	RETURN_IF_BAD_INDEX(in_coord.y, vframes);
	set_frame(in_coord.y * hframes + in_coord.x);
}

Vector2i Sprite3D::get_frame_coords() const {
	return Vector2i(frame % hframes, frame / hframes);
}

void Sprite3D::_reset_frame_outside_sheet() {
	if (frame >= vframes * hframes) {
		frame = 0;
	}
}

void Sprite3D::set_vframes(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of vframes cannot be smaller than 1.");
	if (vframes == in_amount) {
		return;
	}
	vframes = in_amount;
	_reset_frame_outside_sheet();
	_queue_redraw();
	notify_property_list_changed();
}

int Sprite3D::get_vframes() const {
	return vframes;
}

void Sprite3D::set_hframes(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of hframes cannot be smaller than 1.");
	if (hframes == in_amount) {
		return;
	}
	// With several rows, keep the frame at the same row and column. A dropped column resets it.
	if (vframes > 1) {
		const int column = frame % hframes;
		frame = column >= in_amount ? 0 : (frame / hframes) * in_amount + column;
	}
	hframes = in_amount;
	_reset_frame_outside_sheet();
	_queue_redraw();
	notify_property_list_changed();
}

int Sprite3D::get_hframes() const {
	return hframes;
}

Rect2 Sprite3D::get_item_rect() const {
	if (texture.is_null()) {
		return Rect2(0, 0, 1, 1);
	}
	Size2 size = region ? region_rect.size : texture->get_size() / Point2(hframes, vframes);
	const Point2 origin = _get_origin(size);
	if (size == Size2(0, 0)) {
		size = Size2(1, 1);
	}
	return Rect2(origin, size);
}

void Sprite3D::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "frame") {
		in_property.hint = PROPERTY_HINT_RANGE;
		in_property.hint_string = "0," + itos(vframes * hframes - 1) + ",1";
		in_property.usage |= PROPERTY_USAGE_KEYING_INCREMENTS;
	}
}

void Sprite3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &Sprite3D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &Sprite3D::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_region_enabled", "enabled"), &Sprite3D::set_region_enabled);
	ClassRegistry::bind_method(D_METHOD("is_region_enabled"), &Sprite3D::is_region_enabled);

	ClassRegistry::bind_method(D_METHOD("set_region_rect", "rect"), &Sprite3D::set_region_rect);
	ClassRegistry::bind_method(D_METHOD("get_region_rect"), &Sprite3D::get_region_rect);

	ClassRegistry::bind_method(D_METHOD("set_frame", "frame"), &Sprite3D::set_frame);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &Sprite3D::get_frame);

	ClassRegistry::bind_method(D_METHOD("set_frame_coords", "coords"), &Sprite3D::set_frame_coords);
	ClassRegistry::bind_method(D_METHOD("get_frame_coords"), &Sprite3D::get_frame_coords);

	ClassRegistry::bind_method(D_METHOD("set_vframes", "vframes"), &Sprite3D::set_vframes);
	ClassRegistry::bind_method(D_METHOD("get_vframes"), &Sprite3D::get_vframes);

	ClassRegistry::bind_method(D_METHOD("set_hframes", "hframes"), &Sprite3D::set_hframes);
	ClassRegistry::bind_method(D_METHOD("get_hframes"), &Sprite3D::get_hframes);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");
	ADD_GROUP("Animation", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hframes", PROPERTY_HINT_RANGE, "1,16384,1"), "set_hframes", "get_hframes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vframes", PROPERTY_HINT_RANGE, "1,16384,1"), "set_vframes", "get_vframes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame"), "set_frame", "get_frame");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "frame_coords", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_KEYING_INCREMENTS), "set_frame_coords", "get_frame_coords");
	ADD_GROUP("Region", "region_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "region_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_region_enabled", "is_region_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "region_rect", PROPERTY_HINT_NONE, "suffix:px"), "set_region_rect", "get_region_rect");

	ADD_SIGNAL(MethodInfo("frame_changed"));
	ADD_SIGNAL(MethodInfo("texture_changed"));
}

Sprite3D::Sprite3D() {
}

bool AnimatedSprite3D::_has_animation() const {
	return frames.is_valid() && frames->has_animation(animation);
}

void AnimatedSprite3D::_draw() {
	if (get_base() != get_mesh()) {
		set_base(get_mesh());
	}
	if (!_has_animation()) {
		return;
	}
	const Ref<Texture2D> texture = frames->get_frame_texture(animation, frame);
	if (texture.is_null()) {
		set_base(RID());
		return;
	}
	const Size2 size = texture->get_size();
	if (size.x == 0 || size.y == 0) {
		return;
	}
	draw_texture_rect(texture, Rect2(_get_origin(size), size), Rect2(Point2(), size));
}

// Lists the animations by name. The current one is offered even when the frames lack it.
void AnimatedSprite3D::_fill_animation_hint(PropertyInfo &r_property) const {
	List<StringName> names;
	frames->get_animation_list(&names);
	names.sort_custom<StringName::AlphCompare>();

	bool has_current = false;
	for (const List<StringName>::Element *E = names.front(); E; E = E->next()) {
		if (E != names.front()) {
			r_property.hint_string += ",";
		}
		r_property.hint_string += String(E->get());
		has_current = has_current || animation == E->get();
	}
	if (!has_current) {
		r_property.hint_string = r_property.hint_string.is_empty() ? String(animation) : String(animation) + "," + r_property.hint_string;
	}
}

void AnimatedSprite3D::_validate_property(PropertyInfo &in_property) const {
	if (frames.is_null()) {
		return;
	}
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	if (in_editor && in_property.name == "animation") {
		_fill_animation_hint(in_property);
		return;
	}
	if (in_property.name != "frame") {
		return;
	}
	// The playing animation owns the frame.
	if (playing) {
		in_property.usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;
		return;
	}
	if (!in_editor) {
		return;
	}
	// A range hint needs its string even with no frames to choose from.
	const int count = frames->has_animation(animation) ? frames->get_frame_count(animation) : 0;
	in_property.hint = PROPERTY_HINT_RANGE;
	in_property.hint_string = count > 0 ? "0," + itos(count - 1) + ",1" : String("0,0,1");
	in_property.usage |= PROPERTY_USAGE_KEYING_INCREMENTS;
}

void AnimatedSprite3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (!Engine::get_singleton()->is_editor_hint() && frames.is_valid() && frames->has_animation(autoplay)) {
				play(autoplay);
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_advance(get_frame_delta());
		} break;
	}
}

// Frames per second, after every scale and the length of the current frame.
double AnimatedSprite3D::_get_current_speed() const {
	return frames->get_animation_speed(animation) * speed_scale * custom_speed_scale * frame_speed_scale;
}

// Moves to the next frame in the direction of play. False when an animation that does not loop ends.
bool AnimatedSprite3D::_try_step_frame(bool in_forwards, int in_last_frame) {
	const bool at_end = in_forwards ? frame >= in_last_frame : frame <= 0;
	if (!at_end) {
		frame += in_forwards ? 1 : -1;
	} else {
		const SpriteFrames::LoopMode loop = frames->get_animation_loop_mode(animation);
		const int end_frame = in_forwards ? in_last_frame : 0;
		if (loop == SpriteFrames::LOOP_NONE) {
			frame = end_frame;
			pause();
			emit_signal(SCENE_NAME(animation_finished));
			return false;
		}
		if (loop == SpriteFrames::LOOP_PINGPONG) {
			frame = end_frame;
			custom_speed_scale *= -1;
		} else {
			frame = in_forwards ? 0 : in_last_frame;
		}
		emit_signal("animation_looped");
	}

	_calc_frame_speed_scale();
	frame_progress = in_forwards ? 0.0 : 1.0;
	_queue_redraw();
	emit_signal(SCENE_NAME(frame_changed));
	return true;
}

// Signal handlers can change the animation, its speed or its frames between two steps.
void AnimatedSprite3D::_advance(double in_delta) {
	if (!_has_animation()) {
		return;
	}
	double remaining = in_delta;
	int steps = 0;
	while (remaining) {
		const double speed = _get_current_speed();
		if (speed == 0) {
			return;
		}
		const int frame_count = frames->get_frame_count(animation);
		const bool forwards = !std::signbit(speed);
		const bool frame_done = forwards ? frame_progress >= 1.0 : frame_progress <= 0;
		if (frame_done && !_try_step_frame(forwards, frame_count - 1)) {
			return;
		}

		// A new frame has its own length, so the speed is read again.
		const double abs_speed = Math::abs(_get_current_speed());
		const double left_in_frame = forwards ? 1.0 - frame_progress : frame_progress;
		const double used = MIN(left_in_frame / abs_speed, remaining);
		frame_progress += forwards ? used * abs_speed : -(used * abs_speed);
		remaining -= used;

		// A tiny step against a large delta would stall the frame.
		if (++steps > frame_count) {
			return;
		}
	}
}

// Keeps the animation and autoplay names that the new frames still have.
void AnimatedSprite3D::_keep_known_names() {
	List<StringName> names;
	frames->get_animation_list(&names);
	if (names.is_empty()) {
		set_animation(StringName());
		autoplay = String();
		return;
	}
	if (!frames->has_animation(animation)) {
		set_animation(names.front()->get());
	}
	if (!frames->has_animation(autoplay)) {
		autoplay = String();
	}
}

void AnimatedSprite3D::set_sprite_frames(const Ref<SpriteFrames> &in_frames) {
	if (frames == in_frames) {
		return;
	}
	const Callable changed = member_callable(this, &AnimatedSprite3D::_res_changed);
	if (frames.is_valid()) {
		frames->disconnect(CoreStringName(changed), changed);
	}
	frames = in_frames;
	if (frames.is_valid()) {
		frames->connect(CoreStringName(changed), changed);
		_keep_known_names();
	}
	stop();

	notify_property_list_changed();
	_queue_redraw();
	update_configuration_warnings();
	emit_signal("sprite_frames_changed");
}

Ref<SpriteFrames> AnimatedSprite3D::get_sprite_frames() const {
	return frames;
}

// Playing backwards, a frame starts full and runs down.
void AnimatedSprite3D::set_frame(int in_frame_arg) {
	set_frame_and_progress(in_frame_arg, std::signbit(get_playing_speed()) ? 1.0 : 0.0);
}

int AnimatedSprite3D::get_frame() const {
	return frame;
}

void AnimatedSprite3D::set_frame_progress(real_t in_progress_arg) {
	frame_progress = in_progress_arg;
}

real_t AnimatedSprite3D::get_frame_progress() const {
	return frame_progress;
}

void AnimatedSprite3D::set_frame_and_progress(int in_frame_arg, real_t in_progress_arg) {
	if (frames.is_null()) {
		return;
	}
	const bool known = frames->has_animation(animation);
	const int end_frame = known ? MAX(0, frames->get_frame_count(animation) - 1) : 0;
	const bool is_changed = frame != in_frame_arg;

	frame = MAX(in_frame_arg, 0);
	if (known && frame > end_frame) {
		frame = end_frame;
	}
	_calc_frame_speed_scale();
	frame_progress = in_progress_arg;

	if (is_changed) {
		_queue_redraw();
		emit_signal(SCENE_NAME(frame_changed));
	}
}

void AnimatedSprite3D::set_speed_scale(float in_speed_scale) {
	speed_scale = in_speed_scale;
}

float AnimatedSprite3D::get_speed_scale() const {
	return speed_scale;
}

float AnimatedSprite3D::get_playing_speed() const {
	return playing ? speed_scale * custom_speed_scale : 0;
}

Rect2 AnimatedSprite3D::get_item_rect() const {
	const Rect2 unit(0, 0, 1, 1);
	if (!_has_animation() || !animation) {
		return unit;
	}
	if (frame < 0 || frame >= frames->get_frame_count(animation)) {
		return unit;
	}
	const Ref<Texture2D> texture = frames->get_frame_texture(animation, frame);
	if (texture.is_null()) {
		return unit;
	}
	Size2 size = texture->get_size();
	const Point2 origin = _get_origin(size);
	if (size == Size2(0, 0)) {
		size = Size2(1, 1);
	}
	return Rect2(origin, size);
}

void AnimatedSprite3D::_res_changed() {
	set_frame_and_progress(frame, frame_progress);
	_queue_redraw();
	notify_property_list_changed();
}

bool AnimatedSprite3D::is_playing() const {
	return playing;
}

void AnimatedSprite3D::set_autoplay(const String &in_name_arg) {
	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		PRINT_WARNING("Setting autoplay after the node has been added to the scene has no effect.");
	}
	autoplay = in_name_arg;
}

String AnimatedSprite3D::get_autoplay() const {
	return autoplay;
}

// Playing the current animation again starts over only when it had run to its end.
void AnimatedSprite3D::_rewind_if_finished(bool in_from_end, int in_end_frame) {
	const bool is_backward = std::signbit(speed_scale * custom_speed_scale);
	if (in_from_end && is_backward && frame == 0 && frame_progress <= 0.0) {
		set_frame_and_progress(in_end_frame, 1.0);
	} else if (!in_from_end && !is_backward && frame == in_end_frame && frame_progress >= 1.0) {
		set_frame_and_progress(0, 0.0);
	}
}

void AnimatedSprite3D::play(const StringName &in_name_arg, float in_custom_scale, bool in_from_end) {
	const StringName name = in_name_arg == StringName() ? animation : in_name_arg;
	RETURN_IF_MSG(frames.is_null() || !frames->get_animation_names().has(name), vformat("There is no animation with name '%s'.", name));
	if (frames->get_frame_count(name) == 0) {
		return;
	}

	playing = true;
	custom_speed_scale = in_custom_scale;

	const bool switched = name != animation;
	animation = name;
	const int end_frame = MAX(0, frames->get_frame_count(animation) - 1);
	if (switched) {
		set_frame_and_progress(in_from_end ? end_frame : 0, in_from_end ? 1.0 : 0.0);
		emit_signal(SCENE_NAME(animation_changed));
	} else {
		_rewind_if_finished(in_from_end, end_frame);
	}

	set_internal_frame_enabled(true);
	notify_property_list_changed();
	_queue_redraw();
}

void AnimatedSprite3D::play_backwards(const StringName &in_name_arg) {
	play(in_name_arg, -1, true);
}

void AnimatedSprite3D::_stop_internal(bool in_reset) {
	playing = false;
	if (in_reset) {
		custom_speed_scale = 1.0;
		set_frame_and_progress(0, 0.0);
	}
	notify_property_list_changed();
	set_internal_frame_enabled(false);
}

void AnimatedSprite3D::pause() {
	_stop_internal(false);
}

void AnimatedSprite3D::stop() {
	_stop_internal(true);
}

double AnimatedSprite3D::_get_frame_duration() const {
	return _has_animation() ? frames->get_frame_duration(animation, frame) : 1.0;
}

void AnimatedSprite3D::_calc_frame_speed_scale() {
	frame_speed_scale = 1.0 / _get_frame_duration();
}

void AnimatedSprite3D::set_animation(const StringName &in_name_arg) {
	if (animation == in_name_arg) {
		return;
	}
	animation = in_name_arg;
	emit_signal(SCENE_NAME(animation_changed));

	if (frames.is_null()) {
		animation = StringName();
		stop();
		RETURN_AFTER_ERROR_MSG(vformat("There is no animation with name '%s'.", in_name_arg));
	}
	if (animation == StringName() || frames->get_frame_count(animation) == 0) {
		stop();
		return;
	}
	if (!frames->get_animation_names().has(animation)) {
		animation = StringName();
		stop();
		RETURN_AFTER_ERROR_MSG(vformat("There is no animation with name '%s'.", in_name_arg));
	}

	const bool backwards = std::signbit(get_playing_speed());
	set_frame_and_progress(backwards ? frames->get_frame_count(animation) - 1 : 0, backwards ? 1.0 : 0.0);

	notify_property_list_changed();
	_queue_redraw();
}

StringName AnimatedSprite3D::get_animation() const {
	return animation;
}

PackedStringArray AnimatedSprite3D::get_configuration_warnings() const {
	PackedStringArray warnings = SpriteBase3D::get_configuration_warnings();
	if (frames.is_null()) {
		warnings.push_back(RTR("A SpriteFrames resource must be created or set in the \"Sprite Frames\" property in order for AnimatedSprite3D to display frames."));
	}
	return warnings;
}

#ifdef TOOLS_ENABLED
void AnimatedSprite3D::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String function = in_function;
	const bool takes_name = function == "play" || function == "play_backwards" || function == "set_animation" || function == "set_autoplay";
	if (in_idx_arg == 0 && takes_name && frames.is_valid()) {
		List<StringName> names;
		frames->get_animation_list(&names);
		for (const StringName &name : names) {
			out_options->push_back(String(name).quote());
		}
	}
	SpriteBase3D::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimatedSprite3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_sprite_frames", "sprite_frames"), &AnimatedSprite3D::set_sprite_frames);
	ClassRegistry::bind_method(D_METHOD("get_sprite_frames"), &AnimatedSprite3D::get_sprite_frames);

	ClassRegistry::bind_method(D_METHOD("set_animation", "name"), &AnimatedSprite3D::set_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation"), &AnimatedSprite3D::get_animation);

	ClassRegistry::bind_method(D_METHOD("set_autoplay", "name"), &AnimatedSprite3D::set_autoplay);
	ClassRegistry::bind_method(D_METHOD("get_autoplay"), &AnimatedSprite3D::get_autoplay);

	ClassRegistry::bind_method(D_METHOD("is_playing"), &AnimatedSprite3D::is_playing);

	ClassRegistry::bind_method(D_METHOD("play", "name", "custom_speed", "from_end"), &AnimatedSprite3D::play, DEFVAL(StringName()), DEFVAL(1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("play_backwards", "name"), &AnimatedSprite3D::play_backwards, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("pause"), &AnimatedSprite3D::pause);
	ClassRegistry::bind_method(D_METHOD("stop"), &AnimatedSprite3D::stop);

	ClassRegistry::bind_method(D_METHOD("set_frame", "frame"), &AnimatedSprite3D::set_frame);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &AnimatedSprite3D::get_frame);

	ClassRegistry::bind_method(D_METHOD("set_frame_progress", "progress"), &AnimatedSprite3D::set_frame_progress);
	ClassRegistry::bind_method(D_METHOD("get_frame_progress"), &AnimatedSprite3D::get_frame_progress);

	ClassRegistry::bind_method(D_METHOD("set_frame_and_progress", "frame", "progress"), &AnimatedSprite3D::set_frame_and_progress);

	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "speed_scale"), &AnimatedSprite3D::set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &AnimatedSprite3D::get_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_playing_speed"), &AnimatedSprite3D::get_playing_speed);

	ClassRegistry::bind_method(D_METHOD("_res_changed"), &AnimatedSprite3D::_res_changed);

	ADD_SIGNAL(MethodInfo("sprite_frames_changed"));
	ADD_SIGNAL(MethodInfo("animation_changed"));
	ADD_SIGNAL(MethodInfo("frame_changed"));
	ADD_SIGNAL(MethodInfo("animation_looped"));
	ADD_SIGNAL(MethodInfo("animation_finished"));

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sprite_frames", PROPERTY_HINT_RESOURCE_TYPE, SpriteFrames::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_sprite_frames", "get_sprite_frames");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "animation", PROPERTY_HINT_ENUM, ""), "set_animation", "get_animation");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "autoplay", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_autoplay", "get_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame"), "set_frame", "get_frame");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "frame_progress", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_frame_progress", "get_frame_progress");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale"), "set_speed_scale", "get_speed_scale");
}

AnimatedSprite3D::AnimatedSprite3D() {
}
