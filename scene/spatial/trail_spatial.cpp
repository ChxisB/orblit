/**************************************************************************/
/*  trail_spatial.cpp                                                          */

#include "trail_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/material.h"
#include "systems/rendering/rendering_system.h"

// Points calculation, line construction and shaders are taken
// and adapted from CozyCubeGames.

/**************************************************************************/
/* Copyright (c) 2024 CozyCubeGames                                       */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

static Ref<ShaderMaterial> make_trail_material(const char *in_blend, bool in_billboard) {
	String code = vformat("shader_type spatial;\nrender_mode %s, depth_draw_never, unshaded, cull_disabled;\n", in_blend);
	if (in_billboard) {
		code += R"(
void vertex() {
	// Turns the strip to face the camera.
	// CUSTOM0 holds the trail's tangent and the offset from its middle.
	if (dot(CUSTOM0.xyz, CUSTOM0.xyz) > 0.0) {
		vec3 p = (inverse(MODELVIEW_MATRIX) * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
		p = VERTEX - p;
		vec3 t = CUSTOM0.xyz;
		vec3 binormal = normalize(cross(p, t));
		vec3 normal = normalize(cross(t, binormal));
		vec3 tangent = normalize(cross(binormal, normal));
		VERTEX += CUSTOM0.w * binormal;
		NORMAL = normal;
		TANGENT = tangent;
		BINORMAL = binormal;
	}
}
)";
	}
	code += R"(
void fragment() {
	ALBEDO = COLOR.rgb;
	ALPHA = COLOR.a;
}
)";
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(code);
	Ref<ShaderMaterial> trail_material;
	trail_material.instantiate();
	trail_material->set_shader(shader);
	return trail_material;
}

// Packs a direction the way the mesh stores normals.
static uint32_t pack_trail_normal(const Vector3 &in_normal) {
	const Vector2 encoded = in_normal.octahedron_encode();
	const uint32_t x = uint16_t(CLAMP(encoded.x * 65535, 0, 65535));
	const uint32_t y = uint16_t(CLAMP(encoded.y * 65535, 0, 65535));
	return x | (y << 16);
}

static Array make_blank_trail_arrays(int in_vertex_count, bool in_billboard) {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedColorArray colors;
	PackedVector2Array uvs;
	PackedInt32Array indices;
	vertices.resize(in_vertex_count);
	normals.resize(in_vertex_count);
	uvs.resize(in_vertex_count);
	colors.resize(in_vertex_count);
	indices.resize(in_vertex_count * 4);
	vertices.fill(Vector3());
	normals.fill(Vector3());
	uvs.fill(Vector2());
	colors.fill(Color(1, 1, 1, 0));
	indices.fill(0);

	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = vertices;
	arrays[RenderingSystemEnums::ARRAY_NORMAL] = normals;
	arrays[RenderingSystemEnums::ARRAY_TEX_UV] = uvs;
	arrays[RenderingSystemEnums::ARRAY_COLOR] = colors;
	arrays[RenderingSystemEnums::ARRAY_INDEX] = indices;
	if (in_billboard) {
		PackedFloat32Array custom;
		custom.resize(in_vertex_count * 4);
		custom.fill(0.0);
		arrays[RenderingSystemEnums::ARRAY_CUSTOM0] = custom;
	}
	return arrays;
}

Vector<Ref<ShaderMaterial>> Trail3D::get_shared_materials() {
	return { billboard_additive_material, billboard_material, local_additive_material, local_material };
}

void Trail3D::init_shaders() {
	billboard_additive_material = make_trail_material("blend_add", true);
	billboard_material = make_trail_material("blend_mix", true);
	local_additive_material = make_trail_material("blend_add", false);
	local_material = make_trail_material("blend_mix", false);
}

void Trail3D::finish_shaders() {
	billboard_additive_material.unref();
	billboard_material.unref();
	local_additive_material.unref();
	local_material.unref();
}

void Trail3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			clear();
			_connect_frame_pre_draw(false);
			RS::get_singleton()->instance_geometry_set_flag(get_instance(), RenderingSystemEnums::INSTANCE_FLAG_DRAW_NEXT_FRAME_IF_VISIBLE, true);
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			_disconnect_frame_pre_draw();
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (limit_mode == LIMIT_MODE_MAX_LENGTH) {
				_process_trail();
			}
			_transform_changed = true;
		} break;
	}
}

void Trail3D::_connect_frame_pre_draw(bool in_one_shot) {
	const Callable process = member_callable(this, &Trail3D::_process_trail);
	RenderingSystem *rs = RS::get_singleton();
	if (rs->is_connected("frame_pre_draw", process)) {
		// A queued call already covers the next frame. A standing call replaces a queued one so it is not lost after that frame.
		if (in_one_shot) {
			return;
		}
		rs->disconnect("frame_pre_draw", process);
	}
	rs->connect("frame_pre_draw", process, in_one_shot ? CONNECT_ONE_SHOT : 0);
}

void Trail3D::_disconnect_frame_pre_draw() {
	const Callable process = member_callable(this, &Trail3D::_process_trail);
	if (RS::get_singleton()->is_connected("frame_pre_draw", process)) {
		RS::get_singleton()->disconnect("frame_pre_draw", process);
	}
}

// A length trail may only run when the node moves, so a new look has to ask for a frame.
void Trail3D::_request_redraw() {
	_needs_rebuilding = true;
	if (limit_mode == LIMIT_MODE_MAX_LENGTH) {
		_connect_frame_pre_draw(true);
	}
}

void Trail3D::set_width(float in_width_arg) {
	width = in_width_arg;
	_request_redraw();
}

float Trail3D::get_width() const {
	return width;
}

void Trail3D::set_emitting(bool in_emitting) {
	if (in_emitting && !emitting) {
		clear();
	}
	emitting = in_emitting;
}

bool Trail3D::is_emitting() const {
	return emitting;
}

void Trail3D::set_width_curve(Ref<Curve> in_width_curve) {
	if (in_width_curve == width_curve) {
		return;
	}
	const Callable changed = member_callable(this, &Trail3D::rebuild);
	if (width_curve.is_valid()) {
		width_curve->disconnect_changed(changed);
	}
	width_curve = in_width_curve;
	if (width_curve.is_valid()) {
		width_curve->connect_changed(changed);
	}
	_request_redraw();
}

Ref<Curve> Trail3D::get_width_curve() const {
	return width_curve;
}

void Trail3D::set_color(const Color &in_color) {
	if (in_color == color) {
		return;
	}
	color = in_color;
	_request_redraw();
}

Color Trail3D::get_color() const {
	return color;
}

void Trail3D::set_color_gradient(Ref<Gradient> in_color_gradient) {
	if (in_color_gradient == color_gradient) {
		return;
	}
	const Callable changed = member_callable(this, &Trail3D::rebuild);
	if (color_gradient.is_valid()) {
		color_gradient->disconnect_changed(changed);
	}
	color_gradient = in_color_gradient;
	if (color_gradient.is_valid()) {
		color_gradient->connect_changed(changed);
	}
	_request_redraw();
}

Ref<Gradient> Trail3D::get_color_gradient() const {
	return color_gradient;
}

Ref<ShaderMaterial> Trail3D::_get_mode_material(MaterialMode in_mode) const {
	const bool billboard = alignment == MESH_ALIGNMENT_BILLBOARD;
	switch (in_mode) {
		case MATERIAL_MODE_MIX:
			return billboard ? billboard_material : local_material;
		case MATERIAL_MODE_ADD:
			return billboard ? billboard_additive_material : local_additive_material;
		default:
			return material;
	}
}

void Trail3D::set_material_mode(MaterialMode in_material_mode) {
	if (material_mode == in_material_mode) {
		return;
	}
	// The copy exists so the editor can offer the default shader for editing. At runtime it only costs a deep copy per trail.
	if (material.is_null() && in_material_mode == MATERIAL_MODE_CUSTOM && Engine::get_singleton()->is_editor_hint()) {
		const Ref<ShaderMaterial> shown = _get_mode_material(material_mode);
		if (shown.is_valid()) {
			material = shown->duplicate_deep();
		}
	}
	material_mode = in_material_mode;
	notify_property_list_changed();
	_ensure_material();
}

Trail3D::MaterialMode Trail3D::get_material_mode() const {
	return material_mode;
}

void Trail3D::set_material(Ref<ShaderMaterial> in_material) {
	if (material_mode != MATERIAL_MODE_CUSTOM) {
		return;
	}
	material = in_material;
	_ensure_material();
}

Ref<ShaderMaterial> Trail3D::get_material() const {
	return material;
}

void Trail3D::_ensure_material() {
	if (_mesh.is_valid() && material_mode != MATERIAL_MODE_MAX) {
		_mesh->surface_set_material(0, _get_mode_material(material_mode));
	}
}

void Trail3D::set_mesh_alignment(MeshAlignment in_alignment) {
	if (in_alignment == alignment) {
		return;
	}
	alignment = in_alignment;
	// Only a billboard mesh carries the custom channel, so it is made again.
	clear();
}

Trail3D::MeshAlignment Trail3D::get_mesh_alignment() const {
	return alignment;
}

void Trail3D::set_tiling_mode(TilingMode in_tiling_mode) {
	if (in_tiling_mode != tiling_mode) {
		tiling_mode = in_tiling_mode;
		_request_redraw();
	}
	notify_property_list_changed();
}

Trail3D::TilingMode Trail3D::get_tiling_mode() const {
	return tiling_mode;
}

void Trail3D::set_tiling_multiplier(float in_tiling_multiplier) {
	if (in_tiling_multiplier != tiling_multiplier) {
		tiling_multiplier = in_tiling_multiplier;
		_request_redraw();
	}
}

float Trail3D::get_tiling_multiplier() const {
	return tiling_multiplier;
}

void Trail3D::rebuild() {
	_needs_rebuilding = true;
	_do_rebuild();
}

void Trail3D::clear() {
	sections.clear();
	tiling_offset = 0.0;
	_vertex_capacity = INITIAL_VERTEX_CAPACITY;
	_init_clear_mesh();
	rebuild();
}

void Trail3D::set_limit_mode(LimitMode in_limit_mode) {
	if (limit_mode == in_limit_mode) {
		return;
	}
	limit_mode = in_limit_mode;
	if (limit_mode == LIMIT_MODE_LIFETIME) {
		_connect_frame_pre_draw(false);
	} else {
		_disconnect_frame_pre_draw();
	}
	clear();
	notify_property_list_changed();
}

Trail3D::LimitMode Trail3D::get_limit_mode() const {
	return limit_mode;
}

void Trail3D::set_min_section_length(real_t in_min_section_length) {
	if (in_min_section_length != min_section_length) {
		min_section_length = in_min_section_length;
		_request_redraw();
	}
}

real_t Trail3D::get_min_section_length() const {
	return min_section_length;
}

void Trail3D::set_lifetime(real_t in_lifetime) {
	lifetime = in_lifetime;
}

real_t Trail3D::get_lifetime() const {
	return lifetime;
}

void Trail3D::set_max_length(real_t in_max_length) {
	if (in_max_length != max_length) {
		max_length = in_max_length;
		_request_redraw();
	}
}

real_t Trail3D::get_max_length() const {
	return max_length;
}

void Trail3D::set_pin_uv(bool in_pin_uv) {
	if (in_pin_uv != pin_uv) {
		pin_uv = in_pin_uv;
		_request_redraw();
	}
}

bool Trail3D::get_pin_uv() const {
	return pin_uv;
}

real_t Trail3D::get_current_length() const {
	real_t length = 0.0;
	for (uint32_t i = 1; i < sections.size(); i++) {
		length += sections[i - 1].position.distance_to(sections[i].position);
	}
	return length;
}

void Trail3D::_process_trail() {
	if (!is_inside_stage() || !is_ready()) {
		return;
	}
	const Transform3D transform = get_global_transform_interpolated();
	// A trail that has not left its start is two sections on one spot.
	if (!_transform_changed && sections.size() == 2 && transform.origin.distance_squared_to(sections[1].position) <= CMP_EPSILON2) {
		return;
	}

	const real_t delta = get_frame_delta();
	_time += delta;
	Head head;
	head.position = transform.origin;
	head.up = transform.basis.get_column(1);
	head.forward = transform.basis.get_column(2);
	head.speed = (get_global_position() - _previous_position).length() / MAX(delta, CMP_EPSILON);

	_update_head(head, delta);
	_extend(head);
	if (limit_mode == LIMIT_MODE_MAX_LENGTH) {
		_cut_to_max_length();
	} else if (limit_mode == LIMIT_MODE_LIFETIME) {
		_expire_sections(delta);
	}
	_previous_position = get_global_transform().get_origin();
	_transform_changed = false;
	rebuild();
}

// Keeps the first section on the node while the trail emits, and starts a trail that has none.
void Trail3D::_update_head(const Head &in_head, real_t in_delta) {
	if (sections.size() < 2) {
		const Section start = { in_head.position, in_head.up, Vector3(0, 0, 1), _time, in_head.speed };
		while (sections.size() < 2) {
			sections.insert(0, start);
		}
		return;
	}
	Section &first = sections[0];
	Section &second = sections[1];
	first.time = _time;
	if (!emitting) {
		return;
	}
	first.position = in_head.position;
	first.up = in_head.up;
	first.speed = in_head.speed;

	const Vector3 gap = in_head.position - second.position;
	if (gap == Vector3()) {
		const real_t speed = second.speed;
		second = first;
		second.speed = speed;
		return;
	}
	first.tangent = alignment == MESH_ALIGNMENT_BILLBOARD ? gap.normalized() : in_head.forward;
	if (sections.size() == 2) {
		second.tangent = first.tangent;
		// The node has only just left the start, so it set off in this frame.
		if (_previous_position.is_same(second.position)) {
			second.time = _time - in_delta;
			second.speed = in_head.speed;
		}
	}
}

// Fixes a new section behind the head once the node is far enough from the last one.
void Trail3D::_extend(const Head &in_head) {
	const Vector3 gap = in_head.position - sections[1].position;
	const real_t distance = gap.length();
	// Pinned coordinates count back from the newest fixed section, so they stay put as the trail moves.
	if (pin_uv) {
		tiling_offset = -_last_pinned_u - min_section_length;
	} else {
		_last_pinned_u = -tiling_offset - min_section_length;
	}

	if (emitting && distance > min_section_length && limit_mode != LIMIT_MODE_MAX) {
		const bool billboard = alignment == MESH_ALIGNMENT_BILLBOARD;
		Section added = { in_head.position, in_head.up, billboard ? gap.normalized() : in_head.forward, _time, 0.0 };
		// No time passes while the game is frozen, so there is no speed to measure.
		const real_t elapsed = _time - sections[1].time;
		added.speed = elapsed > 0 ? added.position.distance_to(sections[1].position) / elapsed : 0;
		sections.insert(1, added);
		_last_pinned_u += distance;
		if (billboard && sections.size() > 3) {
			sections[2].tangent = (sections[1].position - sections[3].position).normalized();
		}
	}

	if (pin_uv) {
		tiling_offset -= distance;
	}
}

// Moves a section towards a newer one, turning it in step with the ground covered.
void Trail3D::_move_towards(Section &r_section, const Section &in_target, real_t in_step) {
	const real_t distance = r_section.position.distance_to(in_target.position);
	if (distance <= CMP_EPSILON) {
		r_section.position = in_target.position;
		r_section.up = in_target.up;
		r_section.tangent = in_target.tangent;
		return;
	}
	const real_t weight = MIN(in_step / distance, real_t(1));
	r_section.position = r_section.position.lerp(in_target.position, weight);
	r_section.up = r_section.up.slerp(in_target.up, weight);
	r_section.tangent = r_section.tangent.slerp(in_target.tangent, weight);
}

void Trail3D::_cut_to_max_length() {
	real_t excess = get_current_length() - max_length;
	while (excess > 0 && sections.size() > 1) {
		const uint32_t last = sections.size() - 1;
		Section &tail = sections[last];
		const Section &next = sections[last - 1];
		const real_t length = tail.position.distance_to(next.position);
		if (length > excess) {
			const real_t kept = (length - excess) / length;
			tail.position = next.position.lerp(tail.position, kept);
			tail.up = next.up.slerp(tail.up, kept);
			tail.tangent = next.tangent.slerp(tail.tangent, kept);
		} else {
			sections.remove_at(last);
		}
		excess -= length;
	}
}

// Drops sections older than the lifetime, and draws the tail in rather than cutting it off.
void Trail3D::_expire_sections(real_t in_delta) {
	const real_t expiry = _time - lifetime;
	while (sections.size() > 2 && sections[sections.size() - 2].time < expiry) {
		sections.remove_at(sections.size() - 1);
	}
	const uint32_t last = sections.size() - 1;
	if (last >= 2 && sections[last].time <= expiry) {
		const real_t step = sections[last].speed * in_delta;
		const bool arrives = step > sections[last].position.distance_to(sections[last - 1].position);
		_move_towards(sections[last], sections[last - 1], step);
		if (arrives) {
			sections.remove_at(last);
		}
	}
	// The head always stays, so the second section follows it once that is too old.
	if (sections.size() == 2 && sections[0].time - sections[1].time > lifetime) {
		_move_towards(sections[1], sections[0], sections[1].speed * in_delta);
	}
}

void Trail3D::_init_clear_mesh() {
	if (_mesh.is_null()) {
		_mesh.instantiate();
		set_base(_mesh->get_rid());
	}
	const Array arrays = make_blank_trail_arrays(_vertex_capacity, alignment == MESH_ALIGNMENT_BILLBOARD);
	constexpr uint64_t FLAGS = uint64_t(RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT) << RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0_SHIFT;

	RenderingSystemTypes::SurfaceData surface;
	const Error err = RS::get_singleton()->mesh_create_surface_data_from_arrays(&surface, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), FLAGS);
	RETURN_IF_MSG(err != OK, "Trail3D failed mesh initialization. Please open a bug report");

	vertex_buffer = surface.vertex_data;
	attribute_buffer = surface.attribute_data;
	index_buffer = surface.index_data;
	_last_index_count = 0;
	uint32_t skin_stride = 0;
	RS::get_singleton()->mesh_surface_make_offsets_from_format(surface.format, surface.vertex_count, surface.index_count, mesh_surface_offsets, vertex_stride, normal_tangent_stride, attrib_stride, skin_stride);

	_mesh->clear_surfaces();
	_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), FLAGS);
	_ensure_material();
}

void Trail3D::_grow_mesh(int in_section_count) {
	// The indices are 16 bits wide.
	constexpr int MAX_VERTEX_COUNT = 65536;
	if (in_section_count * 3 > MAX_VERTEX_COUNT) {
		PRINT_WARNING_ONCE("Vertex count for trail tried to exceed max vertex size.");
	}
	const int needed = MIN(in_section_count * 3, MAX_VERTEX_COUNT);
	if (needed <= _vertex_capacity) {
		return;
	}
	while (_vertex_capacity < needed) {
		_vertex_capacity *= 2;
	}
	_vertex_capacity = MIN(_vertex_capacity, MAX_VERTEX_COUNT);
	_init_clear_mesh();
}

void Trail3D::_do_rebuild() {
	if (!_needs_rebuilding || !is_inside_stage() || !is_ready() || sections.size() < 2) {
		return;
	}
	const Transform3D to_global = get_global_transform_interpolated();
	// A flattened node shows nothing, and has no inverse to place the trail with.
	if (to_global.basis.determinant() == 0) {
		return;
	}
	_grow_mesh(int(sections.size()));
	_needs_rebuilding = false;

	const int count = MIN(int(sections.size()), _vertex_capacity / 3);
	_write_indices(count);
	// The sections are in world space, so a scaled node needs the full inverse.
	const AABB bounds = _write_vertices(count, to_global.affine_inverse());

	const RID rid = _mesh->get_rid();
	RS::get_singleton()->mesh_surface_update_vertex_region(rid, 0, 0, vertex_buffer);
	RS::get_singleton()->mesh_surface_update_attribute_region(rid, 0, 0, attribute_buffer);
	RS::get_singleton()->mesh_surface_update_index_region(rid, 0, 0, index_buffer);
	set_custom_aabb(bounds);
}

void Trail3D::_write_indices(int in_section_count) {
	// Two triangles each side of the middle join a section to the next.
	static constexpr int JOIN[12] = { 0, 3, 1, 1, 3, 4, 1, 4, 2, 2, 4, 5 };
	uint16_t *indices = reinterpret_cast<uint16_t *>(index_buffer.ptrw());
	const int used = (in_section_count - 1) * 12;
	for (int i = 0; i < used; i++) {
		indices[i] = uint16_t(i / 12 * 3 + JOIN[i % 12]);
	}
	// The triangles of a longer trail would still draw.
	for (int i = used; i < _last_index_count; i++) {
		indices[i] = 0;
	}
	_last_index_count = used;
}

real_t Trail3D::_get_texture_u(real_t in_distance, real_t in_ratio) const {
	switch (tiling_mode) {
		case TILING_MODE_TILE:
			return (pin_uv ? in_distance + tiling_offset : in_distance) * tiling_multiplier;
		case TILING_MODE_STRETCH:
			return in_ratio * tiling_multiplier;
		default:
			return 0;
	}
}

AABB Trail3D::_write_vertices(int in_section_count, const Transform3D &in_to_local) {
	const real_t length = get_current_length();
	const Color base_color = color.srgb_to_linear();
	const Vector3 margin(width, width, width);
	AABB bounds;
	real_t distance = 0.0;
	for (int i = 0; i < in_section_count; i++) {
		const Section &section = sections[i];
		if (i > 0) {
			distance += sections[i - 1].position.distance_to(section.position);
		}
		const real_t ratio = length > 0.0 ? distance / length : 0.0;

		CrossSection cross;
		cross.middle = in_to_local.xform(section.position);
		cross.up = in_to_local.basis.xform(section.up);
		cross.tangent = in_to_local.basis.xform(section.tangent);
		cross.half_width = width * 0.5 * (width_curve.is_valid() ? width_curve->sample(ratio) : 1.0);
		cross.uv = _get_texture_u(distance, ratio);
		cross.color = base_color;
		if (color_gradient.is_valid()) {
			cross.color *= color_gradient->get_color_at_offset(ratio).srgb_to_linear();
		}
		_write_cross_section(i, cross);
		bounds.expand_to(cross.middle - margin);
		bounds.expand_to(cross.middle + margin);
	}
	return bounds;
}

// Writes the three vertices across one section: an edge, the middle and the other edge.
void Trail3D::_write_cross_section(int in_section, const CrossSection &in_cross) {
	const bool billboard = alignment == MESH_ALIGNMENT_BILLBOARD;
	// The billboard shader widens the strip itself, from the custom channel.
	const Vector3 side = billboard ? Vector3() : in_cross.up.cross(in_cross.tangent) * in_cross.half_width;
	const uint32_t normal = pack_trail_normal(in_cross.up);
	const Color &shade = in_cross.color;
	const uint8_t rgba[4] = {
		uint8_t(CLAMP(shade.r * 255.0f, 0.0f, 255.0f)),
		uint8_t(CLAMP(shade.g * 255.0f, 0.0f, 255.0f)),
		uint8_t(CLAMP(shade.b * 255.0f, 0.0f, 255.0f)),
		uint8_t(CLAMP(shade.a * 255.0f, 0.0f, 255.0f)),
	};
	uint8_t *vertices = vertex_buffer.ptrw();
	uint8_t *attributes = attribute_buffer.ptrw();

	for (int i = 0; i < 3; i++) {
		const int across = i - 1;
		const int index = in_section * 3 + i;
		const Vector3 position = in_cross.middle + side * across;
		const float xyz[3] = { float(position.x), float(position.y), float(position.z) };
		memcpy(vertices + mesh_surface_offsets[RenderingSystemEnums::ARRAY_VERTEX] + index * vertex_stride, xyz, sizeof(xyz));
		memcpy(vertices + mesh_surface_offsets[RenderingSystemEnums::ARRAY_NORMAL] + index * normal_tangent_stride, &normal, sizeof(normal));

		uint8_t *attribute = attributes + index * attrib_stride;
		const float uv[2] = { float(in_cross.uv), 0.5f - 0.5f * float(across) };
		memcpy(attribute + mesh_surface_offsets[RenderingSystemEnums::ARRAY_TEX_UV], uv, sizeof(uv));
		memcpy(attribute + mesh_surface_offsets[RenderingSystemEnums::ARRAY_COLOR], rgba, sizeof(rgba));
		if (billboard) {
			const float custom[4] = { float(in_cross.tangent.x), float(in_cross.tangent.y), float(in_cross.tangent.z), float(-across * in_cross.half_width) };
			memcpy(attribute + mesh_surface_offsets[RenderingSystemEnums::ARRAY_CUSTOM0], custom, sizeof(custom));
		}
	}
}

void Trail3D::_validate_property(PropertyInfo &in_property) const {
	const StringName &name = in_property.name;
	const bool hidden = (name == "material" && material_mode != MATERIAL_MODE_CUSTOM) ||
			(name == "lifetime" && limit_mode == LIMIT_MODE_MAX_LENGTH) ||
			(name == "max_length" && limit_mode == LIMIT_MODE_LIFETIME) ||
			(name == "pin_uv" && tiling_mode == TILING_MODE_STRETCH);
	if (hidden) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void Trail3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &Trail3D::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &Trail3D::get_width);
	ClassRegistry::bind_method(D_METHOD("set_width_curve", "curve"), &Trail3D::set_width_curve);
	ClassRegistry::bind_method(D_METHOD("get_width_curve"), &Trail3D::get_width_curve);
	ClassRegistry::bind_method(D_METHOD("set_emitting", "emitting"), &Trail3D::set_emitting);
	ClassRegistry::bind_method(D_METHOD("is_emitting"), &Trail3D::is_emitting);

	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &Trail3D::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &Trail3D::get_color);
	ClassRegistry::bind_method(D_METHOD("set_color_gradient", "gradient"), &Trail3D::set_color_gradient);
	ClassRegistry::bind_method(D_METHOD("get_color_gradient"), &Trail3D::get_color_gradient);

	ClassRegistry::bind_method(D_METHOD("set_material_mode", "material_mode"), &Trail3D::set_material_mode);
	ClassRegistry::bind_method(D_METHOD("get_material_mode"), &Trail3D::get_material_mode);
	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &Trail3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &Trail3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_mesh_alignment", "alignment"), &Trail3D::set_mesh_alignment);
	ClassRegistry::bind_method(D_METHOD("get_mesh_alignment"), &Trail3D::get_mesh_alignment);

	ClassRegistry::bind_method(D_METHOD("set_tiling_multiplier", "tiling_multiplier"), &Trail3D::set_tiling_multiplier);
	ClassRegistry::bind_method(D_METHOD("get_tiling_multiplier"), &Trail3D::get_tiling_multiplier);
	ClassRegistry::bind_method(D_METHOD("set_tiling_mode", "tiling_mode"), &Trail3D::set_tiling_mode);
	ClassRegistry::bind_method(D_METHOD("get_tiling_mode"), &Trail3D::get_tiling_mode);

	ClassRegistry::bind_method(D_METHOD("clear"), &Trail3D::clear);

	ClassRegistry::bind_method(D_METHOD("set_min_section_length", "min_section_length"), &Trail3D::set_min_section_length);
	ClassRegistry::bind_method(D_METHOD("get_min_section_length"), &Trail3D::get_min_section_length);

	ClassRegistry::bind_method(D_METHOD("set_limit_mode", "limit_mode"), &Trail3D::set_limit_mode);
	ClassRegistry::bind_method(D_METHOD("get_limit_mode"), &Trail3D::get_limit_mode);

	ClassRegistry::bind_method(D_METHOD("set_lifetime", "lifetime"), &Trail3D::set_lifetime);
	ClassRegistry::bind_method(D_METHOD("get_lifetime"), &Trail3D::get_lifetime);

	ClassRegistry::bind_method(D_METHOD("set_max_length", "max_length"), &Trail3D::set_max_length);
	ClassRegistry::bind_method(D_METHOD("get_max_length"), &Trail3D::get_max_length);

	ClassRegistry::bind_method(D_METHOD("set_pin_uv", "pin_uv"), &Trail3D::set_pin_uv);
	ClassRegistry::bind_method(D_METHOD("get_pin_uv"), &Trail3D::get_pin_uv);

	ClassRegistry::bind_method(D_METHOD("get_current_length"), &Trail3D::get_current_length);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emitting"), "set_emitting", "is_emitting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "limit_mode", PROPERTY_HINT_ENUM, "Time,Length"), "set_limit_mode", "get_limit_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime", PROPERTY_HINT_RANGE, "0.0,10.0,0.001,or_greater"), "set_lifetime", "get_lifetime");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_length", PROPERTY_HINT_RANGE, "0.0,10.0,0.01,or_greater"), "set_max_length", "get_max_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_RANGE, "0.0,10,0.001,or_greater"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "width_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_width_curve", "get_width_curve");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color", PROPERTY_HINT_NONE), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_gradient", PROPERTY_HINT_RESOURCE_TYPE, Gradient::get_static_class_name()), "set_color_gradient", "get_color_gradient");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mesh_alignment", PROPERTY_HINT_ENUM, "Local,Billboard"), "set_mesh_alignment", "get_mesh_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "material_mode", PROPERTY_HINT_ENUM, "Default,Default Additive,Custom"), "set_material_mode", "get_material_mode");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, ShaderMaterial::get_static_class_name()), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tiling_mode", PROPERTY_HINT_ENUM, "Stretch,Tile"), "set_tiling_mode", "get_tiling_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tiling_multiplier"), "set_tiling_multiplier", "get_tiling_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pin_uv"), "set_pin_uv", "get_pin_uv");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_section_length", PROPERTY_HINT_RANGE, "0.05,1.0,0.01"), "set_min_section_length", "get_min_section_length");

	BIND_ENUM_VALUE(LIMIT_MODE_LIFETIME);
	BIND_ENUM_VALUE(LIMIT_MODE_MAX_LENGTH);
	BIND_ENUM_VALUE(LIMIT_MODE_MAX);
}

Trail3D::Trail3D() {
	_init_clear_mesh();
}
