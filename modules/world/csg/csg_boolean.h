#pragma once

#include "csg_shape.h"

#include "core/containers/hash_map.h"

#include <manifold/manifold.h>

// A boolean over brushes, applied left to right. Materials survive it.
class CSGBooleanChain final {
	// Keyed by the ID manifold reserves for each run of one material.
	HashMap<int32_t, Ref<Material>> materials;
	std::vector<manifold::Manifold> batch;
	manifold::OpType operation;

	manifold::Manifold _to_manifold(const CSGBrush &in_brush);

public:
	CSGBooleanChain(const CSGBrush &in_first, CSGShape3D::Operation in_operation);

	void add(const CSGBrush &in_brush, CSGShape3D::Operation in_operation);
	// The result belongs to the caller.
	[[nodiscard]] CSGBrush *build() const;
};
