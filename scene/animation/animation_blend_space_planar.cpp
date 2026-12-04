/**************************************************************************/
/*  animation_blend_space_planar.cpp                                          */

#include "animation_blend_space_planar.h"

#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"

void AnimationNodeBlendSpace2D::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::VECTOR2, blend_position));
	out_list->push_back(PropertyInfo(Variant::OBJECT, observer, PROPERTY_HINT_RESOURCE_TYPE, AnimationNodeObserverBlendSpace::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ALWAYS_DUPLICATE));
	out_list->push_back(PropertyInfo(Variant::INT, closest, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE));
}

Variant AnimationNodeBlendSpace2D::get_parameter_default_value(const StringName &in_parameter) const {
	Variant ret = AnimationNode::get_parameter_default_value(in_parameter);
	if (ret != Variant()) {
		return ret;
	}

	if (in_parameter == closest) {
		return (int)-1;
	} else {
		return Vector2();
	}
}

void AnimationNodeBlendSpace2D::get_child_nodes(LocalVector<ChildNode> *out_child_nodes) {
	for (int i = 0; i < blend_points_used; i++) {
		ChildNode cn;
		cn.name = blend_points[i].name;
		cn.node = blend_points[i].node;
		out_child_nodes->push_back(cn);
	}
}

void AnimationNodeBlendSpace2D::add_blend_point(const Ref<AnimationRootNode> &in_node_arg, const Vector2 &in_position, int in_at_index, const StringName &in_name_arg) {
	RETURN_IF(blend_points_used >= MAX_BLEND_POINTS);
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(in_at_index < -1 || in_at_index > blend_points_used);
	RETURN_IF(in_name_arg == StringName());

	if (in_at_index == -1 || in_at_index == blend_points_used) {
		in_at_index = blend_points_used;
	} else {
		for (int i = blend_points_used; i > in_at_index; i--) {
			blend_points[i] = blend_points[i - 1];
		}
		for (int i = 0; i < triangles.size(); i++) {
			for (int j = 0; j < 3; j++) {
				if (triangles[i].points[j] >= in_at_index) {
					triangles.write[i].points[j]++;
				}
			}
		}
	}
	blend_points[in_at_index].node = in_node_arg;
	blend_points[in_at_index].position = in_position;
	blend_points[in_at_index].name = in_name_arg;

	_add_node(blend_points[in_at_index].node);
	blend_points_used++;

	lengths_dirty = true;
	_queue_auto_triangles();

	_tree_changed();
}

void AnimationNodeBlendSpace2D::set_blend_point_position(int in_point, const Vector2 &in_position) {
	RETURN_IF_BAD_INDEX(in_point, blend_points_used);
	blend_points[in_point].position = in_position;
	_queue_auto_triangles();
}

void AnimationNodeBlendSpace2D::set_blend_point_node(int in_point, const Ref<AnimationRootNode> &in_node_arg) {
	RETURN_IF_BAD_INDEX(in_point, blend_points_used);
	RETURN_IF(in_node_arg.is_null());

	if (blend_points[in_point].node.is_valid()) {
		_remove_node(blend_points[in_point].node);
	}
	blend_points[in_point].node = in_node_arg;
	_add_node(blend_points[in_point].node);

	lengths_dirty = true;
	_tree_changed();
}

Vector2 AnimationNodeBlendSpace2D::get_blend_point_position(int in_point) const {
	RETURN_VALUE_IF_BAD_INDEX(in_point, MAX_BLEND_POINTS, Vector2());
	return blend_points[in_point].position;
}

Ref<AnimationRootNode> AnimationNodeBlendSpace2D::get_blend_point_node(int in_point) const {
	RETURN_VALUE_IF_BAD_INDEX(in_point, MAX_BLEND_POINTS, Ref<AnimationRootNode>());
	return blend_points[in_point].node;
}

void AnimationNodeBlendSpace2D::set_blend_point_name(int in_point, const StringName &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_point, blend_points_used);
	String new_name = in_name_arg;
	RETURN_IF(new_name.is_empty() || new_name.contains_char('.') || new_name.contains_char('/'));

	String old_name = blend_points[in_point].name;
	if (new_name != old_name) {
		blend_points[in_point].name = in_name_arg;
		emit_signal(CACHED_NAME("animation_node_renamed"), get_instance_id(), old_name, in_name_arg);
	}
}

const StringName &AnimationNodeBlendSpace2D::get_blend_point_name(int in_point) const {
	const static StringName empty = StringName();
	RETURN_VALUE_IF_BAD_INDEX(in_point, blend_points_used, empty);
	return blend_points[in_point].name;
}

int AnimationNodeBlendSpace2D::find_blend_point_by_name(const StringName &in_name_arg) const {
	for (int i = 0; i < blend_points_used; i++) {
		if (blend_points[i].name == in_name_arg) {
			return i;
		}
	}
	return -1;
}

void AnimationNodeBlendSpace2D::remove_blend_point(int in_point) {
	RETURN_IF_BAD_INDEX(in_point, blend_points_used);

	RETURN_IF(blend_points[in_point].node.is_null());
	String removed_name = blend_points[in_point].name;
	_remove_node(blend_points[in_point].node);

	for (int i = 0; i < triangles.size(); i++) {
		bool erase = false;
		for (int j = 0; j < 3; j++) {
			if (triangles[i].points[j] == in_point) {
				erase = true;
				break;
			} else if (triangles[i].points[j] > in_point) {
				triangles.write[i].points[j]--;
			}
		}
		if (erase) {
			triangles.remove_at(i);

			i--;
		}
	}

	for (int i = in_point; i < blend_points_used - 1; i++) {
		blend_points[i] = blend_points[i + 1];
	}
	blend_points_used--;

	blend_points[blend_points_used].reset();
	lengths_dirty = true;

	emit_signal(CACHED_NAME("animation_node_removed"), get_instance_id(), removed_name);
	_tree_changed();
}

int AnimationNodeBlendSpace2D::get_blend_point_count() const {
	return blend_points_used;
}

void AnimationNodeBlendSpace2D::reorder_blend_point(int in_from_index, int in_to_index) {
	RETURN_IF_BAD_INDEX(in_from_index, blend_points_used);
	RETURN_IF_BAD_INDEX(in_to_index, blend_points_used);

	if (in_from_index == in_to_index) {
		return;
	}

	// Update triangle indices for swap operation
	for (int i = 0; i < triangles.size(); i++) {
		for (int j = 0; j < 3; j++) {
			int point_ref = triangles[i].points[j];

			if (point_ref == in_from_index) {
				triangles.write[i].points[j] = in_to_index;
			} else if (point_ref == in_to_index) {
				triangles.write[i].points[j] = in_from_index;
			}
		}
	}

	BlendPoint temp = blend_points[in_from_index];

	blend_points[in_from_index] = blend_points[in_to_index];
	blend_points[in_to_index] = temp;

	_queue_auto_triangles();

	emit_signal(CACHED_NAME("tree_changed"));
	emit_signal(CACHED_NAME("triangles_updated"));
}

bool AnimationNodeBlendSpace2D::has_triangle(int in_x_arg, int in_y_arg, int in_z) const {
	RETURN_VALUE_IF_BAD_INDEX(in_x_arg, blend_points_used, false);
	RETURN_VALUE_IF_BAD_INDEX(in_y_arg, blend_points_used, false);
	RETURN_VALUE_IF_BAD_INDEX(in_z, blend_points_used, false);

	BlendTriangle t;
	t.points[0] = in_x_arg;
	t.points[1] = in_y_arg;
	t.points[2] = in_z;

	SortArray<int> sort;
	sort.sort(t.points, 3);

	for (int i = 0; i < triangles.size(); i++) {
		bool all_equal = true;
		for (int j = 0; j < 3; j++) {
			if (triangles[i].points[j] != t.points[j]) {
				all_equal = false;
				break;
			}
		}
		if (all_equal) {
			return true;
		}
	}

	return false;
}

void AnimationNodeBlendSpace2D::add_triangle(int in_x_arg, int in_y_arg, int in_z, int in_at_index) {
	RETURN_IF_BAD_INDEX(in_x_arg, blend_points_used);
	RETURN_IF_BAD_INDEX(in_y_arg, blend_points_used);
	RETURN_IF_BAD_INDEX(in_z, blend_points_used);

	_update_triangles();

	BlendTriangle t;
	t.points[0] = in_x_arg;
	t.points[1] = in_y_arg;
	t.points[2] = in_z;

	SortArray<int> sort;
	sort.sort(t.points, 3);

	for (int i = 0; i < triangles.size(); i++) {
		bool all_equal = true;
		for (int j = 0; j < 3; j++) {
			if (triangles[i].points[j] != t.points[j]) {
				all_equal = false;
				break;
			}
		}
		RETURN_IF(all_equal);
	}

	if (in_at_index == -1 || in_at_index == triangles.size()) {
		triangles.push_back(t);
	} else {
		triangles.insert(in_at_index, t);
	}
}

int AnimationNodeBlendSpace2D::get_triangle_point(int in_triangle, int in_point) {
	_update_triangles();

	RETURN_VALUE_IF_BAD_INDEX(in_point, 3, -1);
	RETURN_VALUE_IF_BAD_INDEX(in_triangle, triangles.size(), -1);
	return triangles[in_triangle].points[in_point];
}

void AnimationNodeBlendSpace2D::remove_triangle(int in_triangle) {
	RETURN_IF_BAD_INDEX(in_triangle, triangles.size());

	triangles.remove_at(in_triangle);
}

int AnimationNodeBlendSpace2D::get_triangle_count() const {
	return triangles.size();
}

void AnimationNodeBlendSpace2D::set_min_space(const Vector2 &in_min) {
	min_space = in_min;
	if (min_space.x >= max_space.x) {
		min_space.x = max_space.x - 1;
	}
	if (min_space.y >= max_space.y) {
		min_space.y = max_space.y - 1;
	}
}

Vector2 AnimationNodeBlendSpace2D::get_min_space() const {
	return min_space;
}

void AnimationNodeBlendSpace2D::set_max_space(const Vector2 &in_max) {
	max_space = in_max;
	if (max_space.x <= min_space.x) {
		max_space.x = min_space.x + 1;
	}
	if (max_space.y <= min_space.y) {
		max_space.y = min_space.y + 1;
	}
}

Vector2 AnimationNodeBlendSpace2D::get_max_space() const {
	return max_space;
}

void AnimationNodeBlendSpace2D::set_snap(const Vector2 &in_snap) {
	snap = in_snap;
}

Vector2 AnimationNodeBlendSpace2D::get_snap() const {
	return snap;
}

void AnimationNodeBlendSpace2D::set_x_label(const String &in_label) {
	x_label = in_label;
}

String AnimationNodeBlendSpace2D::get_x_label() const {
	return x_label;
}

void AnimationNodeBlendSpace2D::set_y_label(const String &in_label) {
	y_label = in_label;
}

String AnimationNodeBlendSpace2D::get_y_label() const {
	return y_label;
}

void AnimationNodeBlendSpace2D::_set_triangles(const Vector<int> &in_triangles) {
	if (auto_triangles) {
		return;
	}
	RETURN_IF(in_triangles.size() % 3 != 0);

	for (int i = 0; i < in_triangles.size(); i += 3) {
		add_triangle(in_triangles[i + 0], in_triangles[i + 1], in_triangles[i + 2]);
	}
}

Vector<int> AnimationNodeBlendSpace2D::_get_triangles() const {
	Vector<int> t;
	if (auto_triangles && triangles_dirty) {
		return t;
	}

	t.resize(triangles.size() * 3);
	for (int i = 0; i < triangles.size(); i++) {
		t.write[i * 3 + 0] = triangles[i].points[0];
		t.write[i * 3 + 1] = triangles[i].points[1];
		t.write[i * 3 + 2] = triangles[i].points[2];
	}
	return t;
}

bool AnimationNodeBlendSpace2D::_set(const StringName &in_name_arg, const Variant &in_value) {
	String prop = in_name_arg;
	if (prop.begins_with("blend_point_")) {
		int idx = prop.get_slicec('_', 2).to_int();
		String what = prop.get_slicec('/', 1);
		if (idx == blend_points_used && what == "node") {
			add_blend_point(in_value, Vector2(), -1, StringName(itos(idx)));
			return true;
		}
		if (what == "node") {
			set_blend_point_node(idx, in_value);
		} else if (what == "pos") {
			set_blend_point_position(idx, in_value);
		} else if (what == "name") {
			set_blend_point_name(idx, in_value);
		} else {
			return false;
		}
		return true;
	}
	if (prop == "triangles") {
		_set_triangles(in_value);
		return true;
	}
	return false;
}

bool AnimationNodeBlendSpace2D::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String prop = in_name_arg;
	if (prop.begins_with("blend_point_")) {
		int idx = prop.get_slicec('_', 2).to_int();
		String what = prop.get_slicec('/', 1);
		if (what == "node") {
			out_ret = get_blend_point_node(idx);
		} else if (what == "pos") {
			out_ret = get_blend_point_position(idx);
		} else if (what == "name") {
			out_ret = get_blend_point_name(idx);
		} else {
			return false;
		}
		return true;
	}
	if (prop == "triangles") {
		out_ret = _get_triangles();
		return true;
	}
	return false;
}

void AnimationNodeBlendSpace2D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (int i = 0; i < blend_points_used; i++) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "blend_point_" + itos(i) + "/node", PROPERTY_HINT_RESOURCE_TYPE, AnimationRootNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, "blend_point_" + itos(i) + "/pos", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
		in_list_arg->push_back(PropertyInfo(Variant::STRING, "blend_point_" + itos(i) + "/name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
	}

	// This is here and not an ADD_PROPERTY in register_members() because static properties apply before this list, so triangles would serialize before blend points and fail to resolve on deserialization.
	in_list_arg->push_back(PropertyInfo(Variant::PACKED_INT32_ARRAY, "triangles", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
}

void AnimationNodeBlendSpace2D::_queue_auto_triangles() {
	if (!auto_triangles || triangles_dirty) {
		return;
	}

	triangles_dirty = true;
	member_callable(this, &AnimationNodeBlendSpace2D::_update_triangles).call_deferred();
}

void AnimationNodeBlendSpace2D::_update_triangles() {
	if (!auto_triangles || !triangles_dirty) {
		return;
	}

	triangles_dirty = false;
	triangles.clear();
	if (blend_points_used < 3) {
		emit_signal(CACHED_NAME("triangles_updated"));
		return;
	}

	Vector<Vector2> points;
	points.resize(blend_points_used);
	for (int i = 0; i < blend_points_used; i++) {
		points.write[i] = blend_points[i].position;
	}

	Vector<Delaunay2D::Triangle> tr = Delaunay2D::triangulate(points);

	for (int i = 0; i < tr.size(); i++) {
		add_triangle(tr[i].points[0], tr[i].points[1], tr[i].points[2]);
	}
	emit_signal(CACHED_NAME("triangles_updated"));
}

Vector2 AnimationNodeBlendSpace2D::get_closest_point(const Vector2 &in_point) {
	_update_triangles();

	if (triangles.is_empty()) {
		return Vector2();
	}

	Vector2 best_point;
	bool first = true;

	for (int i = 0; i < triangles.size(); i++) {
		Vector2 points[3];
		for (int j = 0; j < 3; j++) {
			points[j] = get_blend_point_position(get_triangle_point(i, j));
		}

		if (Geometry2D::is_point_in_triangle(in_point, points[0], points[1], points[2])) {
			return in_point;
		}

		for (int j = 0; j < 3; j++) {
			const Vector2 segment_a = points[j];
			const Vector2 segment_b = points[(j + 1) % 3];
			Vector2 closest_point = Geometry2D::get_closest_point_to_segment(in_point, segment_a, segment_b);
			if (first || closest_point.distance_to(in_point) < best_point.distance_to(in_point)) {
				best_point = closest_point;
				first = false;
			}
		}
	}

	return best_point;
}

void AnimationNodeBlendSpace2D::_blend_triangle(const Vector2 &in_pos_arg, const LocalVector<Vector2> &in_points_arg, LocalVector<float> &out_weights) {
	if (in_pos_arg.is_equal_approx(in_points_arg[0])) {
		out_weights[0] = 1;
		out_weights[1] = 0;
		out_weights[2] = 0;
		return;
	}
	if (in_pos_arg.is_equal_approx(in_points_arg[1])) {
		out_weights[0] = 0;
		out_weights[1] = 1;
		out_weights[2] = 0;
		return;
	}
	if (in_pos_arg.is_equal_approx(in_points_arg[2])) {
		out_weights[0] = 0;
		out_weights[1] = 0;
		out_weights[2] = 1;
		return;
	}

	Vector2 v0 = in_points_arg[1] - in_points_arg[0];
	Vector2 v1 = in_points_arg[2] - in_points_arg[0];
	Vector2 v2 = in_pos_arg - in_points_arg[0];

	float d00 = v0.dot(v0);
	float d01 = v0.dot(v1);
	float d11 = v1.dot(v1);
	float d20 = v2.dot(v0);
	float d21 = v2.dot(v1);
	float denom = (d00 * d11 - d01 * d01);
	if (denom == 0) {
		out_weights[0] = 1;
		out_weights[1] = 0;
		out_weights[2] = 0;
		return;
	}
	float v = (d11 * d20 - d01 * d21) / denom;
	float w = (d00 * d21 - d01 * d20) / denom;
	float u = 1.0f - v - w;

	out_weights[0] = u;
	out_weights[1] = v;
	out_weights[2] = w;
}

void AnimationNodeBlendSpace2D::_check_can_sync() {
	is_contain_invalid_point = false;
	if (sync_mode < SYNC_MODE_CYCLIC_MUTABLE) {
		return;
	}
	for (int i = 0; i < blend_points_used; i++) {
		Ref<AnimationNodeAnimation> na = static_cast<Ref<AnimationNodeAnimation>>(blend_points[i].node);
		if (na.is_null()) {
			is_contain_invalid_point = true;
			break;
		}
	}
}

AnimationNode::NodeTimeInfo AnimationNodeBlendSpace2D::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	_update_triangles();

	if (!blend_points_used) {
		if (!in_test_only && in_instance.is_blended()) {
			make_invalid(in_process_state, in_instance, RTR(ERR_NO_TRIANGLE));
		}
		return NodeTimeInfo();
	}
	if (is_contain_invalid_point) {
		if (!in_test_only && in_instance.is_blended()) {
			make_invalid(in_process_state, in_instance, RTR(ERR_INVALID_POINT));
		}
		return NodeTimeInfo();
	}

	constexpr int TRIANGLE_VERTS = 3;

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	Vector2 blend_pos = in_instance.get_parameter(blend_position);
	int cur_closest = in_instance.get_parameter_closest();
	NodeTimeInfo mind; // Time of closest point.

	// Build weights array for all blend points.
	LocalVector<float> weights;
	LocalVector<double> deltas;
	weights.resize_initialized(blend_points_used);
	deltas.resize_initialized(blend_points_used);
	if (sync_mode == SYNC_MODE_NONE) {
		for (int i = 0; i < blend_points_used; i++) {
			deltas[i] = NAN; // Not process.
		}
	}

	int new_closest = -1;
	LocalVector<int> triangle_points;
	LocalVector<float> blend_weights;
	triangle_points.resize_initialized(TRIANGLE_VERTS);
	blend_weights.resize_initialized(TRIANGLE_VERTS);
	if (blend_mode == BLEND_MODE_INTERPOLATED) {
		if (triangles.is_empty()) {
			return NodeTimeInfo();
		}
		Vector2 best_point;
		int blend_triangle = -1;
		bool first = true;
		LocalVector<Vector2> points;
		for (int i = 0; i < triangles.size(); i++) {
			points.resize_initialized(TRIANGLE_VERTS);
			for (int j = 0; j < TRIANGLE_VERTS; j++) {
				points[j] = get_blend_point_position(get_triangle_point(i, j));
			}

			if (Geometry2D::is_point_in_triangle(blend_pos, points[0], points[1], points[2])) {
				blend_triangle = i;
				_blend_triangle(blend_pos, points, blend_weights);
				break;
			}

			for (int j = 0; j < TRIANGLE_VERTS; j++) {
				const Vector2 segment_a = points[j];
				const Vector2 segment_b = points[(j + 1) % TRIANGLE_VERTS];
				Vector2 closest2 = Geometry2D::get_closest_point_to_segment(blend_pos, segment_a, segment_b);
				if (first || closest2.distance_to(blend_pos) < best_point.distance_to(blend_pos)) {
					best_point = closest2;
					blend_triangle = i;
					first = false;
					const real_t d = segment_a.distance_to(segment_b);
					if (d == 0.0) {
						blend_weights[j] = 1.0;
						blend_weights[(j + 1) % TRIANGLE_VERTS] = 0.0;
						blend_weights[(j + 2) % TRIANGLE_VERTS] = 0.0;
					} else {
						const real_t c = segment_a.distance_to(closest2) / d;
						blend_weights[j] = 1.0 - c;
						blend_weights[(j + 1) % TRIANGLE_VERTS] = c;
						blend_weights[(j + 2) % TRIANGLE_VERTS] = 0.0;
					}
				}
			}
		}
		RETURN_VALUE_IF(blend_triangle == -1, NodeTimeInfo()); // Should never reach here.

		for (int i = 0; i < TRIANGLE_VERTS; i++) {
			triangle_points[i] = get_triangle_point(blend_triangle, i);
		}

		float max_weight = 0.0;
		for (int i = 0; i < TRIANGLE_VERTS; i++) {
			weights[triangle_points[i]] = blend_weights[i];
			if (blend_weights[i] >= max_weight) {
				max_weight = blend_weights[i];
				new_closest = triangle_points[i];
			}
		}
	} else {
		float new_closest_dist = 1e20;
		for (int i = 0; i < blend_points_used; i++) {
			float d = blend_points[i].position.distance_squared_to(blend_pos);
			if (d < new_closest_dist) {
				new_closest = i;
				new_closest_dist = d;
			}
		}
		weights[new_closest] = 1.0;
	}

	// Compute all deltas.
	if (sync_mode >= SYNC_MODE_CYCLIC_MUTABLE) {
		// Refresh cached lengths when blend points have changed.
		if (lengths_dirty) {
			cached_lengths.resize(blend_points_used);
			for (int i = 0; i < blend_points_used; i++) {
				AnimationMixer::PlaybackInfo test_pi = in_playback_info;
				test_pi.weight = 0;
				AnimationNodeInstance &other_instance = in_instance.get_child_instance_by_path(get_blend_point_name(i));
				NodeTimeInfo info = blend_node(in_process_state, in_instance, &other_instance, test_pi, FILTER_IGNORE, true, true);
				cached_lengths[i] = (info.length > CMP_EPSILON) ? info.length : 0.0;
			}
			lengths_dirty = false;
		}
		double inv_target_length = 0.0;
		if (sync_mode == SYNC_MODE_CYCLIC_MUTABLE) {
			// Compute blended_len from active weights.
			double target_length = 0.0;
			double total_weight = 0.0;
			for (int i = 0; i < blend_points_used; i++) {
				if (weights[i] > 0.0f && cached_lengths[i] > CMP_EPSILON) {
					target_length += weights[i] * cached_lengths[i];
					total_weight += weights[i];
				}
			}
			if (total_weight > CMP_EPSILON) {
				target_length /= total_weight;
			}
			inv_target_length = (target_length > CMP_EPSILON) ? (1.0 / target_length) : 0.0;
		} else {
			// Use cached inverse of user-specified cyclic_length.
			inv_target_length = inverted_cycle_length;
		}
		for (int i = 0; i < blend_points_used; i++) {
			deltas[i] = pi.delta * cached_lengths[i] * inv_target_length;
		}
	} else if (sync_mode == SYNC_MODE_INDEPENDENT) {
		for (int i = 0; i < blend_points_used; i++) {
			deltas[i] = pi.delta;
		}
	} else {
		// SYNC_MODE_NONE: only active points get delta.
		for (int i = 0; i < blend_points_used; i++) {
			if (weights[i] >= CMP_EPSILON) {
				deltas[i] = pi.delta;
			}
		}
	}

	// Special case for discrete carry.
	if (new_closest != cur_closest && new_closest != -1 && cur_closest != -1 && blend_mode == BLEND_MODE_DISCRETE_CARRY && sync_mode < SYNC_MODE_CYCLIC_MUTABLE) {
		AnimationNodeInstance *instance_current_closest = in_instance.get_child_instance_by_path_or_null(get_blend_point_name(cur_closest));
		AnimationNodeInstance *instance_new_closest = in_instance.get_child_instance_by_path_or_null(get_blend_point_name(new_closest));
		NodeTimeInfo from;
		// For ping-pong loop.
		Ref<AnimationNodeAnimation> na_c = static_cast<Ref<AnimationNodeAnimation>>(blend_points[cur_closest].node);
		Ref<AnimationNodeAnimation> na_n = static_cast<Ref<AnimationNodeAnimation>>(blend_points[new_closest].node);
		if (na_c.is_valid() && na_n.is_valid() && instance_current_closest && instance_new_closest) {
			na_n->set_backward(*instance_new_closest, in_process_state, na_c->is_backward(*instance_current_closest, in_process_state));
			na_n = nullptr;
			na_c = nullptr;
		}
		// See how much animation remains.
		pi.seeked = false;
		pi.weight = 0;
		from = blend_node(in_process_state, in_instance, instance_current_closest, pi, FILTER_IGNORE, true, true);
		pi.time = from.position;
		pi.seeked = true;
		pi.weight = 1.0;
		mind = blend_node(in_process_state, in_instance, instance_new_closest, pi, FILTER_IGNORE, true, in_test_only);
		deltas[new_closest] = NAN; // No more blend new_closest point.
	}

	// Normal case, blend all points.
	for (int i = 0; i < blend_points_used; i++) {
		if (Math::is_nan(deltas[i])) {
			continue;
		}
		pi = in_playback_info;
		pi.weight = weights[i];
		pi.delta = deltas[i];
		AnimationNodeInstance *other_instance = in_instance.get_child_instance_by_path_or_null(get_blend_point_name(i));
		NodeTimeInfo t = blend_node(in_process_state, in_instance, other_instance, pi, FILTER_IGNORE, true, in_test_only);
		if (i == new_closest) {
			mind = t;
		}
	}

	if (!in_test_only && new_closest != cur_closest && new_closest != -1) {
		Ref<AnimationNodeObserverBlendSpace> observer_ref = in_instance.get_parameter_observer();
		if (observer_ref.is_valid()) {
			observer_ref->emit_signal("closest_point_changed", get_blend_point_name(new_closest));
		}
	}

	in_instance.set_parameter_closest(new_closest, in_process_state.is_testing);
	return mind;
}

String AnimationNodeBlendSpace2D::get_caption() const {
	return "BlendSpace2D";
}

void AnimationNodeBlendSpace2D::_validate_property(PropertyInfo &in_property) const {
	if (auto_triangles && in_property.name == "triangles") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AnimationNodeBlendSpace2D::set_auto_triangles(bool in_enable) {
	if (auto_triangles == in_enable) {
		return;
	}

	auto_triangles = in_enable;
	_queue_auto_triangles();
}

bool AnimationNodeBlendSpace2D::get_auto_triangles() const {
	return auto_triangles;
}

Ref<AnimationNode> AnimationNodeBlendSpace2D::get_child_by_name(const StringName &in_name_arg) const {
	int point_index = find_blend_point_by_name(in_name_arg);
	if (point_index != -1) {
		return get_blend_point_node(point_index);
	}
	return Ref<AnimationRootNode>();
}

void AnimationNodeBlendSpace2D::set_blend_mode(BlendMode in_blend_mode) {
	blend_mode = in_blend_mode;
}

AnimationNodeBlendSpace2D::BlendMode AnimationNodeBlendSpace2D::get_blend_mode() const {
	return blend_mode;
}

void AnimationNodeBlendSpace2D::set_sync_mode(SyncMode in_sync_mode) {
	sync_mode = in_sync_mode;
	_check_can_sync();
}

AnimationNodeBlendSpace2D::SyncMode AnimationNodeBlendSpace2D::get_sync_mode() const {
	return sync_mode;
}

void AnimationNodeBlendSpace2D::set_cyclic_length(double in_length_arg) {
	cyclic_length = in_length_arg;
	inverted_cycle_length = (in_length_arg > CMP_EPSILON) ? (1.0 / in_length_arg) : 0.0;
}

double AnimationNodeBlendSpace2D::get_cyclic_length() const {
	return cyclic_length;
}

void AnimationNodeBlendSpace2D::_tree_changed() {
	AnimationRootNode::_tree_changed();
	_check_can_sync();
}

void AnimationNodeBlendSpace2D::_animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) {
	AnimationRootNode::_animation_node_renamed(in_oid_arg, in_old_name, in_new_name);
}

void AnimationNodeBlendSpace2D::_animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) {
	AnimationRootNode::_animation_node_removed(in_oid_arg, in_node_arg);
}

void AnimationNodeBlendSpace2D::validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const {
	AnimationRootNode::validate_node(in_tree_arg, in_path);

	const_cast<AnimationNodeBlendSpace2D *>(this)->_update_triangles();
	if (get_triangle_count() == 0) {
		add_validation_error(in_tree_arg, in_path, RTR(ERR_NO_TRIANGLE));
	}

	const_cast<AnimationNodeBlendSpace2D *>(this)->_check_can_sync();
	if (is_contain_invalid_point) {
		add_validation_error(in_tree_arg, in_path, RTR(ERR_INVALID_POINT));
	}
}

void AnimationNodeBlendSpace2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_blend_point", "node", "pos", "at_index", "name"), &AnimationNodeBlendSpace2D::add_blend_point, DEFVAL(-1), DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("set_blend_point_position", "point", "pos"), &AnimationNodeBlendSpace2D::set_blend_point_position);
	ClassRegistry::bind_method(D_METHOD("get_blend_point_position", "point"), &AnimationNodeBlendSpace2D::get_blend_point_position);
	ClassRegistry::bind_method(D_METHOD("set_blend_point_node", "point", "node"), &AnimationNodeBlendSpace2D::set_blend_point_node);
	ClassRegistry::bind_method(D_METHOD("get_blend_point_node", "point"), &AnimationNodeBlendSpace2D::get_blend_point_node);
	ClassRegistry::bind_method(D_METHOD("set_blend_point_name", "point", "name"), &AnimationNodeBlendSpace2D::set_blend_point_name);
	ClassRegistry::bind_method(D_METHOD("get_blend_point_name", "point"), &AnimationNodeBlendSpace2D::get_blend_point_name);
	ClassRegistry::bind_method(D_METHOD("find_blend_point_by_name", "name"), &AnimationNodeBlendSpace2D::find_blend_point_by_name);
	ClassRegistry::bind_method(D_METHOD("remove_blend_point", "point"), &AnimationNodeBlendSpace2D::remove_blend_point);
	ClassRegistry::bind_method(D_METHOD("get_blend_point_count"), &AnimationNodeBlendSpace2D::get_blend_point_count);
	ClassRegistry::bind_method(D_METHOD("reorder_blend_point", "from_index", "to_index"), &AnimationNodeBlendSpace2D::reorder_blend_point);

	ClassRegistry::bind_method(D_METHOD("add_triangle", "x", "y", "z", "at_index"), &AnimationNodeBlendSpace2D::add_triangle, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_triangle_point", "triangle", "point"), &AnimationNodeBlendSpace2D::get_triangle_point);
	ClassRegistry::bind_method(D_METHOD("remove_triangle", "triangle"), &AnimationNodeBlendSpace2D::remove_triangle);
	ClassRegistry::bind_method(D_METHOD("get_triangle_count"), &AnimationNodeBlendSpace2D::get_triangle_count);

	ClassRegistry::bind_method(D_METHOD("set_min_space", "min_space"), &AnimationNodeBlendSpace2D::set_min_space);
	ClassRegistry::bind_method(D_METHOD("get_min_space"), &AnimationNodeBlendSpace2D::get_min_space);

	ClassRegistry::bind_method(D_METHOD("set_max_space", "max_space"), &AnimationNodeBlendSpace2D::set_max_space);
	ClassRegistry::bind_method(D_METHOD("get_max_space"), &AnimationNodeBlendSpace2D::get_max_space);

	ClassRegistry::bind_method(D_METHOD("set_snap", "snap"), &AnimationNodeBlendSpace2D::set_snap);
	ClassRegistry::bind_method(D_METHOD("get_snap"), &AnimationNodeBlendSpace2D::get_snap);

	ClassRegistry::bind_method(D_METHOD("set_x_label", "text"), &AnimationNodeBlendSpace2D::set_x_label);
	ClassRegistry::bind_method(D_METHOD("get_x_label"), &AnimationNodeBlendSpace2D::get_x_label);

	ClassRegistry::bind_method(D_METHOD("set_y_label", "text"), &AnimationNodeBlendSpace2D::set_y_label);
	ClassRegistry::bind_method(D_METHOD("get_y_label"), &AnimationNodeBlendSpace2D::get_y_label);

	ClassRegistry::bind_method(D_METHOD("_set_triangles", "triangles"), &AnimationNodeBlendSpace2D::_set_triangles);
	ClassRegistry::bind_method(D_METHOD("_get_triangles"), &AnimationNodeBlendSpace2D::_get_triangles);

	ClassRegistry::bind_method(D_METHOD("set_auto_triangles", "enable"), &AnimationNodeBlendSpace2D::set_auto_triangles);
	ClassRegistry::bind_method(D_METHOD("get_auto_triangles"), &AnimationNodeBlendSpace2D::get_auto_triangles);

	ClassRegistry::bind_method(D_METHOD("set_blend_mode", "mode"), &AnimationNodeBlendSpace2D::set_blend_mode);
	ClassRegistry::bind_method(D_METHOD("get_blend_mode"), &AnimationNodeBlendSpace2D::get_blend_mode);

	ClassRegistry::bind_method(D_METHOD("set_sync_mode", "sync_mode"), &AnimationNodeBlendSpace2D::set_sync_mode);
	ClassRegistry::bind_method(D_METHOD("get_sync_mode"), &AnimationNodeBlendSpace2D::get_sync_mode);

	ClassRegistry::bind_method(D_METHOD("set_cyclic_length", "length"), &AnimationNodeBlendSpace2D::set_cyclic_length);
	ClassRegistry::bind_method(D_METHOD("get_cyclic_length"), &AnimationNodeBlendSpace2D::get_cyclic_length);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_triangles", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_auto_triangles", "get_auto_triangles");

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "min_space", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_min_space", "get_min_space");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "max_space", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_max_space", "get_max_space");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "snap", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_snap", "get_snap");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "x_label", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_x_label", "get_x_label");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "y_label", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_y_label", "get_y_label");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_mode", PROPERTY_HINT_ENUM, "Interpolated,Discrete,Carry", PROPERTY_USAGE_NO_EDITOR), "set_blend_mode", "get_blend_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sync_mode", PROPERTY_HINT_ENUM, "None,Independent,Cyclic Mutable,Cyclic Constant", PROPERTY_USAGE_NO_EDITOR), "set_sync_mode", "get_sync_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cyclic_length", PROPERTY_HINT_RANGE, "0.0,99.0,0.001,or_greater", PROPERTY_USAGE_NO_EDITOR), "set_cyclic_length", "get_cyclic_length");

	ADD_SIGNAL(MethodInfo("triangles_updated"));
	BIND_ENUM_VALUE(BLEND_MODE_INTERPOLATED);
	BIND_ENUM_VALUE(BLEND_MODE_DISCRETE);
	BIND_ENUM_VALUE(BLEND_MODE_DISCRETE_CARRY);

	BIND_ENUM_VALUE(SYNC_MODE_NONE);
	BIND_ENUM_VALUE(SYNC_MODE_INDEPENDENT);
	BIND_ENUM_VALUE(SYNC_MODE_CYCLIC_MUTABLE);
	BIND_ENUM_VALUE(SYNC_MODE_CYCLIC_CONSTANT);
}
