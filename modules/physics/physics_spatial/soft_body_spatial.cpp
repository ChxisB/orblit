/**************************************************************************/
/*  soft_body_spatial.cpp                                                      */

#include "soft_body_spatial.h"

#include "space_spatial.h"

#include "core/config/project_settings.h"
#include "core/math/geometry_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_rendering_system_handler.h"
#include "systems/rendering/rendering_system.h"

// Based on Bullet soft body.

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2006 Erwin Coumans  http://continuousphysics.com/Bullet/

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/
///btSoftBody implementation by Nathanael Presson

OrblitSoftBody3D::OrblitSoftBody3D() :
		OrblitCollisionObject3D(TYPE_SOFT_BODY),
		point_radius(MAX(real_t(GET_PROJECT_SETTING("physics/spatial/soft_body/point_radius")), 0.0)),
		active_list(this) {
	_set_static(false);
}

void OrblitSoftBody3D::_shapes_changed() {
}

void OrblitSoftBody3D::set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant) {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			// The nodes live in world space. The object keeps an identity transform, so its broadphase box is the node
			// bounds as they are and not the bounds moved a second time.
			apply_nodes_transform(in_variant);
		} break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			// Not supported.
			RETURN_AFTER_ERROR_MSG("Linear velocity is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			RETURN_AFTER_ERROR_MSG("Angular velocity is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_SLEEPING: {
			RETURN_AFTER_ERROR_MSG("Sleeping state is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			RETURN_AFTER_ERROR_MSG("Sleeping state is not supported for Soft bodies.");
		} break;
	}
}

Variant OrblitSoftBody3D::get_state(PS3DE::BodyState in_state_arg) const {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			return get_transform();
		} break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			RETURN_VALUE_AFTER_ERROR_MSG(Vector3(), "Linear velocity is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			RETURN_VALUE_AFTER_ERROR_MSG(Vector3(), "Angular velocity is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_SLEEPING: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Sleeping state is not supported for Soft bodies.");
		} break;
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Sleeping state is not supported for Soft bodies.");
		} break;
	}

	return Variant();
}

void OrblitSoftBody3D::set_space(OrblitSpace3D *in_space) {
	if (get_space()) {
		get_space()->soft_body_remove_from_active_list(&active_list);

		deinitialize_shape();
	}

	_set_space(in_space);

	if (get_space()) {
		get_space()->soft_body_add_to_active_list(&active_list);

		if (bounds != AABB()) {
			initialize_shape(true);
		}
	}
}

void OrblitSoftBody3D::set_mesh(RID in_mesh) {
	destroy();

	soft_mesh = in_mesh;

	if (soft_mesh.is_null()) {
		return;
	}

	// TODO: calling RenderingSystem::mesh_surface_get_arrays() from the physics thread
	// is not safe and can deadlock when physics/spatial/run_on_separate_thread is enabled.
	// This method blocks on the main thread to return data, but the main thread may be
	// blocked waiting on us in PhysicsSystem3D::sync().
	Array arrays = RenderingSystem::get_singleton()->mesh_surface_get_arrays(soft_mesh, 0);
	RETURN_IF(arrays.is_empty());

	const Vector<int> &indices = arrays[RenderingSystemEnums::ARRAY_INDEX];
	const Vector<Vector3> &vertices = arrays[RenderingSystemEnums::ARRAY_VERTEX];
	RETURN_IF_MSG(indices.is_empty(), "Soft body's mesh needs to have indices");
	RETURN_IF_MSG(vertices.is_empty(), "Soft body's mesh needs to have vertices");

	bool success = create_from_trimesh(indices, vertices);
	if (!success) {
		destroy();
	}
}

void OrblitSoftBody3D::set_trimesh(const Vector<int> &in_indices_arg, const Vector<Vector3> &in_vertices) {
	destroy();

	if (!create_from_trimesh(in_indices_arg, in_vertices)) {
		destroy();
	}
}

void OrblitSoftBody3D::update_rendering_system(PhysicsSystem3DRenderingSystemHandler *in_rendering_system_handler) {
	if (soft_mesh.is_null()) {
		return;
	}

	const uint32_t vertex_count = map_visual_to_physics.size();
	for (uint32_t i = 0; i < vertex_count; ++i) {
		const uint32_t node_index = map_visual_to_physics[i];
		const Node &node = nodes[node_index];

		in_rendering_system_handler->set_vertex(i, node.x);
		in_rendering_system_handler->set_normal(i, node.n);
	}

	in_rendering_system_handler->set_aabb(bounds);
}

void OrblitSoftBody3D::update_normals_and_centroids() {
	for (Node &node : nodes) {
		node.n = Vector3();
	}

	for (Face &face : faces) {
		const Vector3 n = vec3_cross(face.n[0]->x - face.n[2]->x, face.n[0]->x - face.n[1]->x);
		face.n[0]->n += n;
		face.n[1]->n += n;
		face.n[2]->n += n;
		face.normal = n;
		face.normal.normalize();
		face.centroid = 0.33333333333 * (face.n[0]->x + face.n[1]->x + face.n[2]->x);
	}

	for (Node &node : nodes) {
		real_t len = node.n.length();
		if (len > CMP_EPSILON) {
			node.n /= len;
		}
	}
}

void OrblitSoftBody3D::update_bounds() {
	bounds = AABB();

	const uint32_t nodes_count = nodes.size();
	if (nodes_count == 0) {
		deinitialize_shape();
		return;
	}

	bool first = true;
	bool moved = false;
	for (uint32_t node_index = 0; node_index < nodes_count; ++node_index) {
		const Node &node = nodes[node_index];
		if (!shape_bounds.has_point(node.x)) {
			moved = true;
		}
		if (first) {
			bounds.position = node.x;
			first = false;
		} else {
			bounds.expand_to(node.x);
		}
	}

	if (get_space()) {
		initialize_shape(moved);
	}
}

void OrblitSoftBody3D::update_constants() {
	reset_link_rest_lengths();
	update_link_constants();
	update_area();
}

void OrblitSoftBody3D::update_area() {
	int i, ni;

	// Face area.
	for (Face &face : faces) {
		const Vector3 &x0 = face.n[0]->x;
		const Vector3 &x1 = face.n[1]->x;
		const Vector3 &x2 = face.n[2]->x;

		const Vector3 a = x1 - x0;
		const Vector3 b = x2 - x0;
		const Vector3 cr = vec3_cross(a, b);
		face.ra = cr.length() * 0.5;
	}

	// Node area.
	LocalVector<int> counts;
	if (nodes.size() > 0) {
		counts.resize(nodes.size());
		memset(counts.ptr(), 0, counts.size() * sizeof(int));
	}

	for (Node &node : nodes) {
		node.area = 0.0;
	}

	for (const Face &face : faces) {
		for (int j = 0; j < 3; ++j) {
			const int index = (int)(face.n[j] - &nodes[0]);
			counts[index]++;
			face.n[j]->area += Math::abs(face.ra);
		}
	}

	for (i = 0, ni = nodes.size(); i < ni; ++i) {
		if (counts[i] > 0) {
			nodes[i].area /= (real_t)counts[i];
		} else {
			nodes[i].area = 0.0;
		}
	}
}

void OrblitSoftBody3D::reset_link_rest_lengths() {
	float multiplier = 1.0 - shrinking_factor;
	for (Link &link : links) {
		link.rl = (link.n[0]->x - link.n[1]->x).length();
		link.rl *= multiplier;
		link.c1 = link.rl * link.rl;
	}
}

void OrblitSoftBody3D::update_link_constants() {
	real_t inv_linear_stiffness = 1.0 / linear_stiffness;
	for (Link &link : links) {
		link.c0 = (link.n[0]->im + link.n[1]->im) * inv_linear_stiffness;
	}
}

void OrblitSoftBody3D::apply_nodes_transform(const Transform3D &in_transform) {
	if (nodes.is_empty()) {
		return;
	}

	for (Node &node : nodes) {
		node.x = in_transform.xform(node.x);
		node.q = node.x;
		node.v = Vector3();
		node.bv = Vector3();
	}

	face_tree.clear();

	update_normals_and_centroids();
	update_bounds();
	update_constants();
}

Vector3 OrblitSoftBody3D::get_vertex_position(int in_index) const {
	RETURN_VALUE_IF(in_index < 0, Vector3());

	if (nodes.is_empty()) {
		return Vector3();
	}

	RETURN_VALUE_IF(in_index >= (int)map_visual_to_physics.size(), Vector3());
	uint32_t node_index = map_visual_to_physics[in_index];

	RETURN_VALUE_IF(node_index >= nodes.size(), Vector3());
	return nodes[node_index].x;
}

void OrblitSoftBody3D::set_vertex_position(int in_index, const Vector3 &in_position) {
	RETURN_IF(in_index < 0);

	if (nodes.is_empty()) {
		return;
	}

	RETURN_IF(in_index >= (int)map_visual_to_physics.size());
	uint32_t node_index = map_visual_to_physics[in_index];

	RETURN_IF(node_index >= nodes.size());
	Node &node = nodes[node_index];
	node.q = node.x;
	node.x = in_position;
	face_tree.clear();
}

void OrblitSoftBody3D::pin_vertex(int in_index) {
	RETURN_IF(in_index < 0);

	if (is_vertex_pinned(in_index)) {
		return;
	}

	pinned_vertices.push_back(in_index);

	if (!nodes.is_empty()) {
		RETURN_IF(in_index >= (int)map_visual_to_physics.size());
		uint32_t node_index = map_visual_to_physics[in_index];

		RETURN_IF(node_index >= nodes.size());
		Node &node = nodes[node_index];
		node.im = 0.0;
	}
}

void OrblitSoftBody3D::unpin_vertex(int in_index) {
	RETURN_IF(in_index < 0);

	uint32_t pinned_count = pinned_vertices.size();
	for (uint32_t i = 0; i < pinned_count; ++i) {
		if (in_index == pinned_vertices[i]) {
			pinned_vertices.remove_at(i);

			if (!nodes.is_empty()) {
				RETURN_IF(in_index >= (int)map_visual_to_physics.size());
				uint32_t node_index = map_visual_to_physics[in_index];

				RETURN_IF(node_index >= nodes.size());
				real_t inv_node_mass = nodes.size() * inv_total_mass;

				Node &node = nodes[node_index];
				node.im = inv_node_mass;
			}

			return;
		}
	}
}

void OrblitSoftBody3D::unpin_all_vertices() {
	if (!nodes.is_empty()) {
		real_t inv_node_mass = nodes.size() * inv_total_mass;
		uint32_t pinned_count = pinned_vertices.size();
		for (uint32_t i = 0; i < pinned_count; ++i) {
			int pinned_vertex = pinned_vertices[i];

			CONTINUE_IF(pinned_vertex >= (int)map_visual_to_physics.size());
			uint32_t node_index = map_visual_to_physics[pinned_vertex];

			CONTINUE_IF(node_index >= nodes.size());
			Node &node = nodes[node_index];
			node.im = inv_node_mass;
		}
	}

	pinned_vertices.clear();
}

bool OrblitSoftBody3D::is_vertex_pinned(int in_index) const {
	RETURN_VALUE_IF(in_index < 0, false);

	uint32_t pinned_count = pinned_vertices.size();
	for (uint32_t i = 0; i < pinned_count; ++i) {
		if (in_index == pinned_vertices[i]) {
			return true;
		}
	}

	return false;
}

uint32_t OrblitSoftBody3D::get_node_count() const {
	return nodes.size();
}

real_t OrblitSoftBody3D::get_node_inv_mass(uint32_t in_node_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size(), 0.0);
	return nodes[in_node_index].im;
}

Vector3 OrblitSoftBody3D::get_node_position(uint32_t in_node_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size(), Vector3());
	return nodes[in_node_index].x;
}

Vector3 OrblitSoftBody3D::get_node_velocity(uint32_t in_node_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size(), Vector3());
	return nodes[in_node_index].v;
}

Vector3 OrblitSoftBody3D::get_node_biased_velocity(uint32_t in_node_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size(), Vector3());
	return nodes[in_node_index].bv;
}

void OrblitSoftBody3D::apply_node_impulse(uint32_t in_node_index, const Vector3 &in_impulse) {
	RETURN_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size());
	Node &node = nodes[in_node_index];
	node.v += in_impulse * node.im;
}

void OrblitSoftBody3D::apply_node_force(uint32_t in_node_index, const Vector3 &in_force) {
	RETURN_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size());
	Node &node = nodes[in_node_index];
	node.f += in_force;
}

void OrblitSoftBody3D::apply_central_impulse(const Vector3 &in_impulse) {
	const Vector3 impulse = in_impulse / nodes.size();
	for (Node &node : nodes) {
		if (node.im > 0) {
			node.v += impulse * node.im;
		}
	}
}

void OrblitSoftBody3D::apply_central_force(const Vector3 &in_force) {
	const Vector3 force = in_force / nodes.size();
	for (Node &node : nodes) {
		if (node.im > 0) {
			node.f += force;
		}
	}
}

void OrblitSoftBody3D::apply_node_bias_impulse(uint32_t in_node_index, const Vector3 &in_impulse) {
	RETURN_IF_BAD_UNSIGNED_INDEX(in_node_index, nodes.size());
	Node &node = nodes[in_node_index];
	node.bv += in_impulse * node.im;
}

uint32_t OrblitSoftBody3D::get_face_count() const {
	return faces.size();
}

void OrblitSoftBody3D::get_face_points(uint32_t in_face_index, Vector3 &out_point_1, Vector3 &out_point_2, Vector3 &out_point_3) const {
	RETURN_IF_BAD_UNSIGNED_INDEX(in_face_index, faces.size());
	const Face &face = faces[in_face_index];
	out_point_1 = face.n[0]->x;
	out_point_2 = face.n[1]->x;
	out_point_3 = face.n[2]->x;
}

Vector3 OrblitSoftBody3D::get_face_normal(uint32_t in_face_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_face_index, faces.size(), Vector3());
	return faces[in_face_index].normal;
}

bool OrblitSoftBody3D::create_from_trimesh(const Vector<int> &in_indices_arg, const Vector<Vector3> &in_vertices) {
	RETURN_VALUE_IF(in_indices_arg.is_empty(), false);
	RETURN_VALUE_IF(in_vertices.is_empty(), false);

	uint32_t node_count = 0;
	LocalVector<Vector3> vertices;
	const int visual_vertex_count(in_vertices.size());

	LocalVector<int> triangles;
	const uint32_t triangle_count(in_indices_arg.size() / 3);
	triangles.resize(triangle_count * 3);

	// Merge all overlapping vertices and create a map of physical vertices to visual vertices.
	{
		// Process vertices.
		{
			uint32_t vertex_count = 0;
			HashMap<Vector3, uint32_t> unique_vertices;

			vertices.resize(visual_vertex_count);
			map_visual_to_physics.resize(visual_vertex_count);

			for (int visual_vertex_index = 0; visual_vertex_index < visual_vertex_count; ++visual_vertex_index) {
				const Vector3 &vertex = in_vertices[visual_vertex_index];

				HashMap<Vector3, uint32_t>::Iterator e = unique_vertices.find(vertex);
				uint32_t vertex_id;
				if (e) {
					// Already existing.
					vertex_id = e->value;
				} else {
					// Create new one.
					vertex_id = vertex_count++;
					unique_vertices[vertex] = vertex_id;
					vertices[vertex_id] = vertex;
				}

				map_visual_to_physics[visual_vertex_index] = vertex_id;
			}

			vertices.resize(vertex_count);
		}

		// Process triangles.
		{
			for (uint32_t triangle_index = 0; triangle_index < triangle_count; ++triangle_index) {
				for (int i = 0; i < 3; ++i) {
					int visual_index = 3 * triangle_index + i;
					int physics_index = map_visual_to_physics[in_indices_arg[visual_index]];
					triangles[visual_index] = physics_index;
					node_count = MAX((int)node_count, physics_index);
				}
			}
		}
	}

	++node_count;

	// Create nodes from vertices.
	nodes.resize(node_count);
	real_t inv_node_mass = node_count * inv_total_mass;
	for (uint32_t i = 0; i < node_count; ++i) {
		Node &node = nodes[i];
		node.s = vertices[i];
		node.x = node.s;
		node.q = node.s;
		node.im = inv_node_mass;
		node.index = i;
	}

	// Create links and faces from triangles. A link is made once for each pair of nodes.
	HashSet<uint64_t> linked;
	for (uint32_t i = 0; i < triangle_count * 3; i += 3) {
		const uint32_t idx[] = { (uint32_t)triangles[i], (uint32_t)triangles[i + 1], (uint32_t)triangles[i + 2] };

		for (int j = 2, k = 0; k < 3; j = k++) {
			const uint64_t pair = ((uint64_t)MIN(idx[j], idx[k]) << 32) | MAX(idx[j], idx[k]);
			if (!linked.has(pair)) {
				linked.insert(pair);
				append_link(idx[j], idx[k]);
			}
		}

		append_face(idx[0], idx[1], idx[2]);
	}

	// Set pinned nodes.
	uint32_t pinned_count = pinned_vertices.size();
	for (uint32_t i = 0; i < pinned_count; ++i) {
		int pinned_vertex = pinned_vertices[i];

		CONTINUE_IF(pinned_vertex >= visual_vertex_count);
		uint32_t node_index = map_visual_to_physics[pinned_vertex];

		CONTINUE_IF(node_index >= node_count);
		Node &node = nodes[node_index];
		node.im = 0.0;
	}

	generate_bending_constraints();
	reoptimize_link_order();

	update_constants();
	update_normals_and_centroids();
	update_bounds();

	return true;
}

void OrblitSoftBody3D::generate_bending_constraints() {
	const uint32_t node_count = nodes.size();
	LocalVector<LocalVector<uint32_t>> neighbors;
	neighbors.resize(node_count);
	for (const Link &link : links) {
		neighbors[link.n[0]->index].push_back(link.n[1]->index);
		neighbors[link.n[1]->index].push_back(link.n[0]->index);
	}

	// Each node is linked to the nodes two links away that come after it. A node is seen
	// from many routes, so a stamp keeps the first and skips the rest.
	LocalVector<uint32_t> stamp;
	stamp.resize_initialized(node_count);
	LocalVector<uint32_t> ahead;
	for (uint32_t j = 0; j < node_count; ++j) {
		const uint32_t mark = j + 1;
		stamp[j] = mark;
		for (const uint32_t next_door : neighbors[j]) {
			stamp[next_door] = mark;
		}

		ahead.clear();
		for (const uint32_t next_door : neighbors[j]) {
			for (const uint32_t two_away : neighbors[next_door]) {
				if (two_away > j && stamp[two_away] != mark) {
					stamp[two_away] = mark;
					ahead.push_back(two_away);
				}
			}
		}

		ahead.sort();
		for (const uint32_t two_away : ahead) {
			append_link(two_away, j);
		}
	}
}

//===================================================================
//
//
// This function takes in a list of interdependent Links and tries
// to maximize the distance between calculation
// of dependent links. This increases the amount of parallelism that can
// be exploited by out-of-order instruction processors with large but
// (inevitably) finite instruction windows.
//
//===================================================================

// A small structure to track lists of dependent link calculations.
class LinkDeps {
public:
	// A link calculation that is dependent on this one.
	// Positive values = "input A" while negative values = "input B".
	int value;
	// Next dependence in the list.
	LinkDeps *next;
};
typedef LinkDeps *LinkDepsPtr;

void OrblitSoftBody3D::reoptimize_link_order() {
	const int reop_not_dependent = -1;
	const int reop_node_complete = -2;

	uint32_t link_count = links.size();
	uint32_t node_count = nodes.size();

	if (link_count < 1 || node_count < 2) {
		return;
	}

	uint32_t i;
	Link *lr;
	int ar, br;
	LinkDepsPtr link_dep;
	int ready_list_head, ready_list_tail, link_num, link_dep_frees, dep_link;

	// Allocate temporary buffers.
	int *node_written_at = heap_new_array(int, node_count + 1); // What link calculation produced this node's current values?
	int *link_dep_A = heap_new_array(int, link_count); // Link calculation input is dependent upon prior calculation #N
	int *link_dep_B = heap_new_array(int, link_count);
	int *ready_list = heap_new_array(int, link_count); // List of ready-to-process link calculations (# of links, maximum)
	LinkDeps *link_dep_free_list = heap_new_array(LinkDeps, 2 * link_count); // Dependent-on-me list elements (2x# of links, maximum)
	LinkDepsPtr *link_dep_list_starts = heap_new_array(LinkDepsPtr, link_count); // Start nodes of dependent-on-me lists, one for each link

	// Copy the original, unsorted links to a side buffer.
	Link *link_buffer = heap_new_array(Link, link_count);
	memcpy(link_buffer, &(links[0]), sizeof(Link) * link_count);

	// Clear out the node setup and ready list.
	for (i = 0; i < node_count + 1; i++) {
		node_written_at[i] = reop_not_dependent;
	}
	for (i = 0; i < link_count; i++) {
		link_dep_list_starts[i] = nullptr;
	}
	ready_list_head = ready_list_tail = link_dep_frees = 0;

	// Initial link analysis to set up data structures.
	for (i = 0; i < link_count; i++) {
		// Note which prior link calculations we are dependent upon & build up dependence lists.
		lr = &(links[i]);
		ar = lr->n[0]->index;
		br = lr->n[1]->index;
		if (node_written_at[ar] > reop_not_dependent) {
			link_dep_A[i] = node_written_at[ar];
			link_dep = &link_dep_free_list[link_dep_frees++];
			link_dep->value = i;
			link_dep->next = link_dep_list_starts[node_written_at[ar]];
			link_dep_list_starts[node_written_at[ar]] = link_dep;
		} else {
			link_dep_A[i] = reop_not_dependent;
		}
		if (node_written_at[br] > reop_not_dependent) {
			link_dep_B[i] = node_written_at[br];
			link_dep = &link_dep_free_list[link_dep_frees++];
			link_dep->value = -(int)(i + 1);
			link_dep->next = link_dep_list_starts[node_written_at[br]];
			link_dep_list_starts[node_written_at[br]] = link_dep;
		} else {
			link_dep_B[i] = reop_not_dependent;
		}

		// Add this link to the initial ready list, if it is not dependent on any other links.
		if ((link_dep_A[i] == reop_not_dependent) && (link_dep_B[i] == reop_not_dependent)) {
			ready_list[ready_list_tail++] = i;
			link_dep_A[i] = link_dep_B[i] = reop_node_complete; // Probably not needed now.
		}

		// Update the nodes to mark which ones are calculated by this link.
		node_written_at[ar] = node_written_at[br] = i;
	}

	// Process the ready list and create the sorted list of links:
	// -- By treating the ready list as a queue, we maximize the distance between any
	//    inter-dependent node calculations.
	// -- All other (non-related) nodes in the ready list will automatically be inserted
	//    in between each set of inter-dependent link calculations by this loop.
	i = 0;
	while (ready_list_head != ready_list_tail) {
		// Use ready list to select the next link to process.
		link_num = ready_list[ready_list_head++];
		// Copy the next-to-calculate link back into the original link array.
		links[i++] = link_buffer[link_num];

		// Free up any link inputs that are dependent on this one.
		link_dep = link_dep_list_starts[link_num];
		while (link_dep) {
			dep_link = link_dep->value;
			if (dep_link >= 0) {
				link_dep_A[dep_link] = reop_not_dependent;
			} else {
				dep_link = -dep_link - 1;
				link_dep_B[dep_link] = reop_not_dependent;
			}
			// Add this dependent link calculation to the ready list if *both* inputs are clear.
			if ((link_dep_A[dep_link] == reop_not_dependent) && (link_dep_B[dep_link] == reop_not_dependent)) {
				ready_list[ready_list_tail++] = dep_link;
				link_dep_A[dep_link] = link_dep_B[dep_link] = reop_node_complete; // Probably not needed now.
			}
			link_dep = link_dep->next;
		}
	}

	// Delete the temporary buffers.
	heap_delete_array(node_written_at);
	heap_delete_array(link_dep_A);
	heap_delete_array(link_dep_B);
	heap_delete_array(ready_list);
	heap_delete_array(link_dep_free_list);
	heap_delete_array(link_dep_list_starts);
	heap_delete_array(link_buffer);
}

void OrblitSoftBody3D::append_link(uint32_t in_node1, uint32_t in_node2) {
	if (in_node1 == in_node2) {
		return;
	}

	Node *node1 = &nodes[in_node1];
	Node *node2 = &nodes[in_node2];

	Link link;
	link.n[0] = node1;
	link.n[1] = node2;
	link.rl = (node1->x - node2->x).length();
	link.rl *= 1.0 - shrinking_factor;

	links.push_back(link);
}

void OrblitSoftBody3D::append_face(uint32_t in_node1, uint32_t in_node2, uint32_t in_node3) {
	if (in_node1 == in_node2) {
		return;
	}
	if (in_node1 == in_node3) {
		return;
	}
	if (in_node2 == in_node3) {
		return;
	}

	Node *node1 = &nodes[in_node1];
	Node *node2 = &nodes[in_node2];
	Node *node3 = &nodes[in_node3];

	Face face;
	face.n[0] = node1;
	face.n[1] = node2;
	face.n[2] = node3;

	face.index = faces.size();

	faces.push_back(face);
}

void OrblitSoftBody3D::set_iteration_count(int in_val) {
	iteration_count = in_val;
}

void OrblitSoftBody3D::set_total_mass(real_t in_val) {
	RETURN_IF(in_val < 0.0);

	inv_total_mass = 1.0 / in_val;
	real_t mass_factor = total_mass * inv_total_mass;
	total_mass = in_val;

	uint32_t node_count = nodes.size();
	for (uint32_t node_index = 0; node_index < node_count; ++node_index) {
		Node &node = nodes[node_index];
		node.im *= mass_factor;
	}

	update_constants();
}

void OrblitSoftBody3D::set_linear_stiffness(real_t in_val) {
	linear_stiffness = in_val;
}

void OrblitSoftBody3D::set_shrinking_factor(real_t in_val) {
	shrinking_factor = in_val;
}

void OrblitSoftBody3D::set_pressure_coefficient(real_t in_val) {
	pressure_coefficient = in_val;
}

void OrblitSoftBody3D::set_damping_coefficient(real_t in_val) {
	damping_coefficient = in_val;
}

void OrblitSoftBody3D::set_drag_coefficient(real_t in_val) {
	drag_coefficient = in_val;
}

void OrblitSoftBody3D::add_velocity(const Vector3 &in_velocity) {
	for (Node &node : nodes) {
		if (node.im > 0) {
			node.v += in_velocity;
		}
	}
}

void OrblitSoftBody3D::apply_forces(const LocalVector<OrblitArea3D *> &in_wind_areas) {
	if (nodes.is_empty()) {
		return;
	}

	int32_t j;

	real_t volume = 0.0;
	const Vector3 &org = nodes[0].x;

	// Iterate over faces (try not to iterate elsewhere if possible).
	for (const Face &face : faces) {
		Vector3 wind_force(0, 0, 0);

		// Compute volume.
		volume += vec3_dot(face.n[0]->x - org, vec3_cross(face.n[1]->x - org, face.n[2]->x - org));

		// Compute nodal forces from area winds.
		if (!in_wind_areas.is_empty()) {
			for (const OrblitArea3D *area : in_wind_areas) {
				wind_force += _compute_area_windforce(area, &face);
			}

			for (j = 0; j < 3; j++) {
				Node *current_node = face.n[j];
				current_node->f += wind_force;
			}
		}
	}
	volume /= 6.0;

	// Apply nodal pressure forces.
	if (pressure_coefficient > CMP_EPSILON) {
		real_t ivolumetp = 1.0 / Math::abs(volume) * pressure_coefficient;
		for (Node &node : nodes) {
			if (node.im > 0) {
				node.f += node.n * (node.area * ivolumetp);
			}
		}
	}
}

Vector3 OrblitSoftBody3D::_compute_area_windforce(const OrblitArea3D *in_area, const Face *in_face) {
	real_t wfm = in_area->get_wind_force_magnitude();
	real_t waf = in_area->get_wind_attenuation_factor();
	const Vector3 &wd = in_area->get_wind_direction();
	const Vector3 &ws = in_area->get_wind_source();
	real_t projection_on_tri_normal = vec3_dot(in_face->normal, wd);
	real_t projection_toward_centroid = vec3_dot(in_face->centroid - ws, wd);
	real_t attenuation_over_distance = std::pow(projection_toward_centroid, -waf);
	real_t nodal_force_magnitude = wfm * 0.33333333333 * in_face->ra * projection_on_tri_normal * attenuation_over_distance;
	return nodal_force_magnitude * in_face->normal;
}

void OrblitSoftBody3D::predict_motion(real_t in_delta_arg) {
	const real_t inv_delta = 1.0 / in_delta_arg;

	RETURN_IF_NULL(get_space());

	bool gravity_done = false;
	Vector3 gravity;

	LocalVector<OrblitArea3D *> wind_areas;

	int ac = areas.size();
	if (ac) {
		areas.sort();
		const AreaCMP *aa = &areas[0];
		for (int i = ac - 1; i >= 0; i--) {
			if (!gravity_done) {
				PS3DE::AreaSpaceOverrideMode area_gravity_mode = (PS3DE::AreaSpaceOverrideMode)(int)aa[i].area->get_param(PS3DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE);
				if (area_gravity_mode != PS3DE::AREA_SPACE_OVERRIDE_DISABLED) {
					Vector3 area_gravity;
					aa[i].area->compute_gravity(bounds.get_center(), area_gravity);
					switch (area_gravity_mode) {
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE:
						case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
							gravity += area_gravity;
							gravity_done = area_gravity_mode == PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE;
						} break;
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE:
						case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
							gravity = area_gravity;
							gravity_done = area_gravity_mode == PS3DE::AREA_SPACE_OVERRIDE_REPLACE;
						} break;
						default: {
						}
					}
				}
			}

			if (aa[i].area->get_wind_force_magnitude() > CMP_EPSILON) {
				wind_areas.push_back(aa[i].area);
			}
		}
	}

	// Add default gravity and damping from space area.
	if (!gravity_done) {
		OrblitArea3D *default_area = get_space()->get_default_area();
		RETURN_IF_NULL(default_area);

		Vector3 default_gravity;
		default_area->compute_gravity(bounds.get_center(), default_gravity);
		gravity += default_gravity;
	}

	// Apply forces.
	add_velocity(gravity * in_delta_arg);
	if (pressure_coefficient > CMP_EPSILON || !wind_areas.is_empty()) {
		apply_forces(wind_areas);
	}

	// Avoid soft body from 'exploding' so use some upper threshold of maximum motion
	// that a node can travel per frame.
	const real_t max_displacement = 1000.0;
	real_t clamp_delta_v = max_displacement * inv_delta;

	// Integrate.
	for (Node &node : nodes) {
		node.q = node.x;
		Vector3 delta_v = node.f * node.im * in_delta_arg;
		for (int c = 0; c < 3; c++) {
			delta_v[c] = CLAMP(delta_v[c], -clamp_delta_v, clamp_delta_v);
		}
		node.v += delta_v;
		node.x += node.v * in_delta_arg;
		node.f = Vector3();
	}

	step_delta = in_delta_arg;
	planes.clear();
	update_bounds();
}

void OrblitSoftBody3D::solve_constraints(real_t in_delta_arg) {
	// Short substeps with one pass over the links each. The passes are the same count as before,
	// but each one sees a small error, so the body stays stiff under its own weight.
	const int substeps = MAX(iteration_count, 1);
	const real_t substep_delta = in_delta_arg / substeps;
	const real_t keep = Math::pow(real_t(1.0) - damping_coefficient, real_t(1.0) / substeps) / substep_delta;

	for (int substep = 0; substep < substeps; ++substep) {
		for (Node &node : nodes) {
			node.x = node.q + node.v * substep_delta;
		}
		solve_links();
		project_planes();
		for (Node &node : nodes) {
			node.v = (node.x - node.q) * keep;
			node.q = node.x;
		}
	}

	// The bias moves the nodes and is not kept as speed, so a node pushed out of a surface does not hop.
	for (Node &node : nodes) {
		node.x += node.bv * in_delta_arg;
		node.q = node.x;
		node.bv = Vector3();
	}

	// The ray tree holds the old positions. query_ray builds it again when it is asked.
	face_tree.clear();
	update_normals_and_centroids();
}

void OrblitSoftBody3D::project_planes() {
	for (const NodePlane &plane : planes) {
		Node &node = nodes[plane.node];
		const real_t depth = plane.offset - plane.normal.dot(node.x);
		if (depth <= 0.0) {
			continue;
		}

		node.x += plane.normal * depth;

		// Coulomb friction. The slide in this substep shrinks by what the push can hold.
		const Vector3 move = node.x - node.q;
		const Vector3 slide = move - plane.normal * plane.normal.dot(move);
		const real_t slide_length = slide.length();
		if (slide_length > CMP_EPSILON) {
			node.x -= slide * MIN(real_t(1.0), plane.friction * depth / slide_length);
		}
	}
}

void OrblitSoftBody3D::add_node_plane(uint32_t in_node_arg, const Vector3 &in_normal, real_t in_offset_arg, real_t in_friction) {
	RETURN_IF_BAD_UNSIGNED_INDEX(in_node_arg, nodes.size());
	planes.push_back({ in_node_arg, in_normal, in_offset_arg, in_friction });
}

void OrblitSoftBody3D::solve_links() {
	for (Link &link : links) {
		if (link.c0 > 0) {
			Node &node_a = *link.n[0];
			Node &node_b = *link.n[1];
			const Vector3 del = node_b.x - node_a.x;
			const real_t len = del.length_squared();
			if (link.c1 + len > CMP_EPSILON) {
				const real_t k = (link.c1 - len) / (link.c0 * (link.c1 + len));
				node_a.x -= del * (k * node_a.im);
				node_b.x += del * (k * node_b.im);
			}
		}
	}
}

void OrblitSoftBody3D::query_aabb(const AABB &in_aabb_arg, OrblitSoftBody3D::QueryResultCallback in_result_callback, void *in_userdata) {
	// shortcut: scans every node. A rigid body asks once a step, so this costs far less than a
	// tree kept fresh for nodes that all move every step. Bin the nodes into a grid when
	// many bodies lie on one soft body.
	for (const Node &node : nodes) {
		AABB node_aabb(node.x, Vector3());
		node_aabb.expand_to(node.x + node.v * step_delta);
		node_aabb.grow_by(point_radius);
		if (node_aabb.intersects(in_aabb_arg) && in_result_callback(node.index, in_userdata)) {
			return;
		}
	}
}

struct RayQueryResult {
	const OrblitSoftBody3D *soft_body = nullptr;
	void *userdata = nullptr;
	OrblitSoftBody3D::QueryResultCallback result_callback = nullptr;

	_FORCE_INLINE_ bool operator()(void *in_data_arg) {
		return result_callback(soft_body->get_face_index(in_data_arg), userdata);
	}
};

void OrblitSoftBody3D::query_ray(const Vector3 &in_from, const Vector3 &in_to, OrblitSoftBody3D::QueryResultCallback in_result_callback, void *in_userdata) {
	if (face_tree.is_empty()) {
		initialize_face_tree();
	}

	RayQueryResult query_result;
	query_result.soft_body = this;
	query_result.result_callback = in_result_callback;
	query_result.userdata = in_userdata;

	face_tree.ray_query(in_from, in_to, query_result);
}

void OrblitSoftBody3D::initialize_face_tree() {
	face_tree.clear();
	for (Face &face : faces) {
		AABB face_aabb;

		face_aabb.position = face.n[0]->x;
		face_aabb.expand_to(face.n[1]->x);
		face_aabb.expand_to(face.n[2]->x);

		face_aabb.grow_by(point_radius);

		face.leaf = face_tree.insert(face_aabb, &face);
	}
}

void OrblitSoftBody3D::initialize_shape(bool in_force_move) {
	if (get_shape_count() == 0) {
		OrblitSoftBodyShape3D *soft_body_shape = heap_new(OrblitSoftBodyShape3D(this));
		add_shape(soft_body_shape);
	} else if (in_force_move) {
		OrblitSoftBodyShape3D *soft_body_shape = static_cast<OrblitSoftBodyShape3D *>(get_shape(0));
		soft_body_shape->update_bounds();
	} else {
		return;
	}
	shape_bounds = bounds;
}

void OrblitSoftBody3D::deinitialize_shape() {
	if (get_shape_count() > 0) {
		OrblitShape3D *shape = get_shape(0);
		remove_shape(shape);
		heap_delete(shape);
	}
}

void OrblitSoftBody3D::destroy() {
	soft_mesh = RID();

	map_visual_to_physics.clear();

	face_tree.clear();

	nodes.clear();
	links.clear();
	faces.clear();

	bounds = AABB();
	deinitialize_shape();
}

void OrblitSoftBodyShape3D::update_bounds() {
	RETURN_IF_NULL(soft_body);

	AABB collision_aabb = soft_body->get_bounds();
	collision_aabb.grow_by(soft_body->get_point_radius());
	configure(collision_aabb);
}

OrblitSoftBodyShape3D::OrblitSoftBodyShape3D(OrblitSoftBody3D *in_soft_body) {
	soft_body = in_soft_body;
	update_bounds();
}

struct _SoftBodyIntersectSegmentInfo {
	const OrblitSoftBody3D *soft_body = nullptr;
	Vector3 from;
	Vector3 dir;
	Vector3 hit_position;
	uint32_t hit_face_index = -1;
	real_t hit_dist_sq = Math::INF;

	static bool process_hit(uint32_t in_face_index, void *in_userdata) {
		_SoftBodyIntersectSegmentInfo &query_info = *(static_cast<_SoftBodyIntersectSegmentInfo *>(in_userdata));

		Vector3 points[3];
		query_info.soft_body->get_face_points(in_face_index, points[0], points[1], points[2]);

		Vector3 result;
		if (Geometry3D::ray_intersects_triangle(query_info.from, query_info.dir, points[0], points[1], points[2], &result)) {
			real_t dist_sq = query_info.from.distance_squared_to(result);
			if (dist_sq < query_info.hit_dist_sq) {
				query_info.hit_dist_sq = dist_sq;
				query_info.hit_position = result;
				query_info.hit_face_index = in_face_index;
			}
		}

		// Continue with the query.
		return false;
	}
};

bool OrblitSoftBodyShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	_SoftBodyIntersectSegmentInfo query_info;
	query_info.soft_body = soft_body;
	query_info.from = in_begin;
	query_info.dir = (in_end_arg - in_begin).normalized();

	soft_body->query_ray(in_begin, in_end_arg, _SoftBodyIntersectSegmentInfo::process_hit, &query_info);

	if (query_info.hit_dist_sq != Math::INF) {
		out_result = query_info.hit_position;
		out_normal = soft_body->get_face_normal(query_info.hit_face_index);
		return true;
	}

	return false;
}

bool OrblitSoftBodyShape3D::intersect_point(const Vector3 &in_point) const {
	return false;
}

Vector3 OrblitSoftBodyShape3D::get_closest_point_to(const Vector3 &in_point) const {
	RETURN_VALUE_AFTER_ERROR_MSG(Vector3(), "Get closest point is not supported for soft bodies.");
}
