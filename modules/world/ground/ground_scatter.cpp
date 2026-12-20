/**************************************************************************/
/*  ground_scatter.cpp                                                    */

#include "ground_scatter.h"

#include "ground_atlas.h"
#include "ground_spatial.h"

#include "scene/resources/multimesh.h"
#include "scene/spatial/multimesh_instance_spatial.h"

namespace {

// Twelve floats an instance: each row of the basis, then the origin.
void push_transform(const Transform3D &in_transform, Vector<float> &out_buffer_arg) {
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			out_buffer_arg.push_back(in_transform.basis.rows[row][column]);
		}
		out_buffer_arg.push_back(in_transform.origin[row]);
	}
}

} // namespace

bool GroundScatter::_is_valid_circle(int in_prop, const Vector2 &in_center, float in_radius) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_prop, (int)props.size(), false, "Prop index is out of range.");
	RETURN_VALUE_IF_MSG(!in_center.is_finite() || !Math::is_finite(in_radius) || in_radius <= 0.0f, false, "The center and the radius must be finite, and the radius above zero.");
	return true;
}

Vector2 GroundScatter::_to_local(const Vector2i &in_coord, float in_texel_x, float in_texel_z) const {
	return (Vector2(in_coord * owner.get_tile_size()) + Vector2(in_texel_x, in_texel_z)) * owner.get_vertex_spacing();
}

// Tiles that exist inside the box around the circle, within the atlas window.
Vector<Vector2i> GroundScatter::_tiles_in(const Vector2 &in_center, float in_radius) const {
	const float span = owner.get_tile_size() * owner.get_vertex_spacing();
	const float half = GroundAtlas::REGION_HALF;
	const Vector2 reach(in_radius, in_radius);
	const Vector2 lowest(-half, -half);
	const Vector2 highest(half - 1, half - 1);
	const Vector2 first = ((in_center - reach) / span).floor().clamp(lowest, highest);
	const Vector2 last = ((in_center + reach) / span).floor().clamp(lowest, highest);

	Vector<Vector2i> found;
	for (int z = (int)first.y; z <= (int)last.y; z++) {
		for (int x = (int)first.x; x <= (int)last.x; x++) {
			if (owner.has_tile(Vector2i(x, z))) {
				found.push_back(Vector2i(x, z));
			}
		}
	}
	return found;
}

// shortcut: every instance of the prop in a tile is tested, so a count costs the size of the tile. Upgrade to a grid of cells when a dense tile shows in a profile.
int GroundScatter::_count_inside(int in_prop, const Vector2 &in_center, float in_radius) const {
	int count = 0;
	for (const Vector2i &coord : _tiles_in(in_center, in_radius)) {
		const Vector<float> data = owner.get_tile(coord)->get_instances(in_prop);
		for (int i = 0; i < data.size(); i += 4) {
			if (_to_local(coord, data[i], data[i + 1]).distance_to(in_center) <= in_radius) {
				count++;
			}
		}
	}
	return count;
}

Vector<float> GroundScatter::_keep_outside(const Vector2i &in_coord, const Vector<float> &in_data_arg, const Vector2 &in_center, float in_radius) const {
	Vector<float> kept;
	for (int i = 0; i < in_data_arg.size(); i += 4) {
		if (_to_local(in_coord, in_data_arg[i], in_data_arg[i + 1]).distance_to(in_center) > in_radius) {
			kept.push_back(in_data_arg[i]);
			kept.push_back(in_data_arg[i + 1]);
			kept.push_back(in_data_arg[i + 2]);
			kept.push_back(in_data_arg[i + 3]);
		}
	}
	return kept;
}

GroundScatter::Candidate GroundScatter::_roll(const GroundProp &in_prop, const Vector2 &in_center, float in_radius, RandomPCG &in_random) const {
	// The square root keeps the spread even over the area of the circle.
	const float reach = in_radius * Math::sqrt(in_random.randf());
	const float angle = in_random.randf() * Math::TAU;
	Candidate candidate;
	candidate.position = in_center + Vector2(Math::cos(angle), Math::sin(angle)) * reach;
	candidate.yaw = in_prop.is_random_yaw() ? in_random.randf() * Math::TAU : 0.0f;
	candidate.scale = Math::lerp(in_prop.get_scale_min(), in_prop.get_scale_max(), in_random.randf());
	return candidate;
}

// The slope of the surface across two texels. NaN when a point on the way is not a surface.
Vector3 GroundScatter::_normal_at(const Vector2 &in_position) const {
	const float step = owner.get_vertex_spacing();
	const float along_x = owner.get_height_at(in_position + Vector2(step, 0.0f)) - owner.get_height_at(in_position - Vector2(step, 0.0f));
	const float along_z = owner.get_height_at(in_position + Vector2(0.0f, step)) - owner.get_height_at(in_position - Vector2(0.0f, step));
	const Vector3 gradient(-along_x, 2.0f * step, -along_z);
	// A normal would zero a NaN vector, and zero reads as a flat surface.
	return gradient.is_finite() ? gradient.normalized() : gradient;
}

bool GroundScatter::_is_placeable(const GroundProp &in_prop, const Vector2 &in_position) const {
	const Vector3 normal = _normal_at(in_position);
	return !Math::is_nan(owner.get_height_at(in_position)) && normal.is_finite() && normal.y >= Math::cos(Math::deg_to_rad(in_prop.get_slope_max()));
}

void GroundScatter::_store(const Candidate &in_candidate, HashMap<Vector2i, Vector<float>> &out_placed) const {
	const int size = owner.get_tile_size();
	const Vector2 texel = in_candidate.position / owner.get_vertex_spacing();
	const Vector2i coord(Math::floor(texel.x / size), Math::floor(texel.y / size));
	const Vector2 local = texel - Vector2(coord * size);
	// A position a hair off a tile edge can round to the edge itself, which the tile refuses.
	// The last cell of a missing tile reads its height from the tiles around it, so the tile is checked too.
	if (!Rect2(Vector2(), Vector2(size, size)).has_point(local) || !owner.has_tile(coord)) {
		return;
	}
	Vector<float> &list = out_placed[coord];
	list.push_back(local.x);
	list.push_back(local.y);
	list.push_back(in_candidate.yaw);
	list.push_back(in_candidate.scale);
}

// The origin is NaN when the surface under the instance is a hole, and it is not drawn.
Transform3D GroundScatter::_instance_transform(const GroundProp &in_prop, const Vector2i &in_coord, const float *in_instance) const {
	const Vector2 position = _to_local(in_coord, in_instance[0], in_instance[1]);
	const float height = owner.get_height_at(position);
	const Vector3 up(0.0f, 1.0f, 0.0f);
	const Vector3 normal = in_prop.is_aligned_to_normal() ? _normal_at(position) : up;
	if (Math::is_nan(height) || !normal.is_finite()) {
		return Transform3D(Basis(), Vector3(Math::NaN, Math::NaN, Math::NaN));
	}
	const Basis turned(up, in_instance[2], Vector3(in_instance[3], in_instance[3], in_instance[3]));
	return Transform3D(Basis(Quaternion(up, normal)) * turned, Vector3(position.x, height + in_prop.get_height_offset(), position.y));
}

// The key is the prop and the block of texels that holds the instance.
HashMap<Vector2i, Vector<float>> GroundScatter::_block_buffers(const Vector2i &in_coord, const GroundTile &in_tile) const {
	const int blocks_per_side = in_tile.get_size() / GroundTile::BLOCK_SIZE;
	HashMap<Vector2i, Vector<float>> buffers;
	for (int prop = 0; prop < (int)props.size(); prop++) {
		const Vector<float> data = in_tile.get_instances(prop);
		for (int i = 0; i < data.size(); i += 4) {
			const Transform3D transform = _instance_transform(*props[prop].ptr(), in_coord, data.ptr() + i);
			if (transform.origin.is_finite()) {
				const int block = (int(data[i + 1]) / GroundTile::BLOCK_SIZE) * blocks_per_side + int(data[i]) / GroundTile::BLOCK_SIZE;
				push_transform(transform, buffers[Vector2i(prop, block)]);
			}
		}
	}
	return buffers;
}

MultiMeshInstance3D *GroundScatter::_make_node() {
	Ref<MultiMesh> multimesh;
	multimesh.instantiate();
	multimesh->set_transform_format(MultiMesh::TRANSFORM_3D);
	MultiMeshInstance3D *node = heap_new(MultiMeshInstance3D);
	node->set_multimesh(multimesh);
	// Internal, so the nodes stay out of the scene tree dock and out of the saved scene.
	owner.add_child(node, false, Entity::INTERNAL_MODE_BACK);
	return node;
}

void GroundScatter::_free_unused(HashMap<Vector2i, MultiMeshInstance3D *> &out_live, const HashMap<Vector2i, Vector<float>> &in_buffers) {
	Vector<Vector2i> unused;
	for (const KeyValue<Vector2i, MultiMeshInstance3D *> &entry : out_live) {
		if (!in_buffers.has(entry.key)) {
			unused.push_back(entry.key);
		}
	}
	for (const Vector2i &key : unused) {
		MultiMeshInstance3D *node = out_live[key];
		owner.remove_child(node);
		heap_delete(node);
		out_live.erase(key);
	}
}

void GroundScatter::_fill(MultiMeshInstance3D &out_node, const GroundProp &in_prop, const Vector<float> &in_buffer_arg) const {
	const Ref<MultiMesh> multimesh = out_node.get_multimesh();
	const int count = in_buffer_arg.size() / 12;
	multimesh->set_mesh(in_prop.get_mesh());
	if (multimesh->get_instance_count() != count) {
		multimesh->set_instance_count(count);
	}
	multimesh->set_buffer(in_buffer_arg);
	out_node.set_visibility_range_end(in_prop.get_visibility_range());
	out_node.set_cast_shadows_setting(in_prop.is_casting_shadows() ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
}

// shortcut: an edit draws every block of the tile again, though a dab touches a few. Upgrade to the blocks of the stroke area when a profile shows the cost.
void GroundScatter::_draw_tile(const Vector2i &in_coord) {
	const Ref<GroundTile> tile = owner.get_tile(in_coord);
	const HashMap<Vector2i, Vector<float>> buffers = tile.is_valid() ? _block_buffers(in_coord, *tile.ptr()) : HashMap<Vector2i, Vector<float>>();
	HashMap<Vector2i, MultiMeshInstance3D *> &live = nodes[in_coord];
	_free_unused(live, buffers);
	for (const KeyValue<Vector2i, Vector<float>> &entry : buffers) {
		MultiMeshInstance3D *&node = live[entry.key];
		if (node == nullptr) {
			node = _make_node();
		}
		_fill(*node, *props[entry.key.x].ptr(), entry.value);
	}
	if (live.is_empty()) {
		nodes.erase(in_coord);
	}
}

void GroundScatter::scatter(int in_prop, const Vector2 &in_center, float in_radius, int64_t in_seed) {
	if (!_is_valid_circle(in_prop, in_center, in_radius)) {
		return;
	}
	const Ref<GroundProp> &prop = props[in_prop];
	const double wanted = Math::round(double(prop->get_density()) * Math::PI * in_radius * in_radius);
	RETURN_IF_MSG(wanted > MAX_PER_CALL, vformat("A scatter places at most %d props.", MAX_PER_CALL));

	RandomPCG random((uint64_t)in_seed);
	HashMap<Vector2i, Vector<float>> placed;
	const int missing = int(wanted) - _count_inside(in_prop, in_center, in_radius);
	for (int i = 0; i < missing; i++) {
		const Candidate candidate = _roll(*prop.ptr(), in_center, in_radius, random);
		if (_is_placeable(*prop.ptr(), candidate.position)) {
			_store(candidate, placed);
		}
	}
	for (const KeyValue<Vector2i, Vector<float>> &entry : placed) {
		Vector<float> all = owner.get_tile(entry.key)->get_instances(in_prop);
		all.append_array(entry.value);
		set_instances(entry.key, in_prop, all);
	}
}

void GroundScatter::erase(int in_prop, const Vector2 &in_center, float in_radius) {
	if (!_is_valid_circle(in_prop, in_center, in_radius)) {
		return;
	}
	for (const Vector2i &coord : _tiles_in(in_center, in_radius)) {
		const Vector<float> data = owner.get_tile(coord)->get_instances(in_prop);
		const Vector<float> kept = _keep_outside(coord, data, in_center, in_radius);
		if (kept.size() != data.size()) {
			set_instances(coord, in_prop, kept);
		}
	}
}

void GroundScatter::set_instances(const Vector2i &in_coord, int in_prop, const Vector<float> &in_data_arg) {
	const Ref<GroundTile> tile = owner.get_tile(in_coord);
	RETURN_IF_MSG(tile.is_null(), vformat("Tile %s does not exist.", in_coord));
	RETURN_IF_BAD_INDEX_MSG(in_prop, (int)props.size(), "Prop index is out of range.");
	tile->set_instances(in_prop, in_data_arg);
	_draw_tile(in_coord);
}

void GroundScatter::draw_around(const Vector2i &in_coord) {
	for (int i = 0; i < 4; i++) {
		_draw_tile(in_coord - Vector2i(i & 1, i >> 1));
	}
}

void GroundScatter::draw_all() {
	Vector<Vector2i> stale;
	for (const KeyValue<Vector2i, HashMap<Vector2i, MultiMeshInstance3D *>> &entry : nodes) {
		if (!owner.has_tile(entry.key)) {
			stale.push_back(entry.key);
		}
	}
	for (const Vector2i &coord : stale) {
		_draw_tile(coord);
	}
	for (const KeyValue<Variant, Variant> &entry : owner.get_tiles()) {
		_draw_tile(entry.key);
	}
}

GroundScatter::GroundScatter(Ground3D &in_owner, const LocalVector<Ref<GroundProp>> &in_props) :
		owner(in_owner), props(in_props) {
}
