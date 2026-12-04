/**************************************************************************/
/*  mesh_uv_rules.h                                                       */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/math/vector2.h"
#include "scene/resources/mesh.h"

// The wireframe of a mesh's triangles in UV space, as point pairs for draw_multiline().
class MeshUVOutline final {
	// Directed, so an edge shared by two triangles is drawn once from each side.
	struct Edge {
		Vector2 from;
		Vector2 to;

		[[nodiscard]] uint32_t hash() const;
		bool operator==(const Edge &in_other) const { return from == in_other.from && to == in_other.to; }
	};

	HashSet<Edge> seen;

	void _add_edge(const Vector<Vector2> &in_uv, int in_from, int in_to, Vector<Vector2> &out_lines);

public:
	// Appends the edges of one triangle surface that are new. Empty indices mean unindexed.
	void add_surface(const Vector<Vector2> &in_uv, const Vector<int> &in_indices, Vector<Vector2> &out_lines);
};

namespace MeshUVRules {

// Why the lightmap unwrapper would reject the mesh. Empty when it can try.
[[nodiscard]] String get_unwrap_refusal(const Ref<ArrayMesh> &in_mesh);

} // namespace MeshUVRules
