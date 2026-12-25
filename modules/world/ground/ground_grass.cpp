/**************************************************************************/
/*  ground_grass.cpp                                                      */

#include "ground_grass.h"

#include "core/object/class_registry.h"

void GroundGrass::set_density(float in_density) {
	RETURN_IF_MSG(!(in_density >= 0.5f && in_density <= 64.0f), "Grass density must be from 0.5 to 64.");
	density = in_density;
	emit_changed();
}

void GroundGrass::set_range(float in_range) {
	RETURN_IF_MSG(!(in_range >= NEAR_RANGE && in_range <= 200.0f), "Grass range must be from 10 to 200.");
	range = in_range;
	emit_changed();
}

void GroundGrass::set_blade_height(float in_height) {
	RETURN_IF_MSG(!(in_height > 0.0f && in_height <= 4.0f), "Blade height must be above 0 and at most 4.");
	blade_height = in_height;
	emit_changed();
}

void GroundGrass::set_blade_width(float in_width) {
	RETURN_IF_MSG(!(in_width > 0.0f && in_width <= 1.0f), "Blade width must be above 0 and at most 1.");
	blade_width = in_width;
	emit_changed();
}

void GroundGrass::set_base_color(const Color &in_color) {
	base_color = in_color;
	emit_changed();
}

void GroundGrass::set_tip_color(const Color &in_color) {
	tip_color = in_color;
	emit_changed();
}

void GroundGrass::set_slots(const Vector<int> &in_slots) {
	slots = in_slots;
	emit_changed();
}

void GroundGrass::set_max_slope(float in_degrees) {
	RETURN_IF_MSG(!(in_degrees >= 0.0f && in_degrees <= 90.0f), "Grass slope must be from 0 to 90 degrees.");
	max_slope = in_degrees;
	emit_changed();
}

void GroundGrass::set_wind(const Vector2 &in_wind) {
	RETURN_IF_MSG(!in_wind.is_finite(), "Grass wind must be finite.");
	wind = in_wind;
	emit_changed();
}

void GroundGrass::set_push_radius(float in_radius) {
	RETURN_IF_MSG(!(in_radius >= 0.0f && in_radius <= 16.0f), "Grass push radius must be from 0 to 16.");
	push_radius = in_radius;
	emit_changed();
}

uint32_t GroundGrass::get_slot_mask() const {
	if (slots.is_empty()) {
		return 0xffffffff;
	}
	uint32_t mask = 0;
	for (const int slot : slots) {
		if (slot >= 0 && slot < 32) {
			mask |= 1u << slot;
		}
	}
	return mask;
}

float GroundGrass::get_spacing() const {
	return 1.0f / Math::sqrt(density);
}

int GroundGrass::get_ring_count() const {
	int count = 1;
	while (NEAR_RANGE * float(1 << (count - 1)) < range) {
		count++;
	}
	return count;
}

float GroundGrass::get_ring_radius(int in_ring) const {
	return MIN(NEAR_RANGE * float(1 << in_ring), range);
}

void GroundGrass::_append_ring(int in_ring, LocalVector<Vector3i> &out_cells) const {
	const float side = get_spacing() * float(1 << in_ring);
	// A tuft and the camera are each off their counted cell, so both edges take
	// a margin.
	const float margin = 1.5f * side;
	const float outer = get_ring_radius(in_ring) + margin;
	const float inner = in_ring == 0 ? 0.0f : get_ring_radius(in_ring - 1) * (1.0f - RING_FADE) - margin;
	const int reach = Math::ceil(outer / side);
	for (int z = -reach; z <= reach; z++) {
		for (int x = -reach; x <= reach; x++) {
			const float distance = Vector2(x + 0.5f, z + 0.5f).length() * side;
			if (distance >= inner && distance <= outer) {
				out_cells.push_back(Vector3i(x, z, in_ring));
			}
		}
	}
}

LocalVector<Vector3i> GroundGrass::make_cells() const {
	LocalVector<Vector3i> cells;
	for (int ring = 0; ring < get_ring_count(); ring++) {
		_append_ring(ring, cells);
	}
	return cells;
}

void GroundGrass::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_density", "density"), &GroundGrass::set_density);
	ClassRegistry::bind_method(D_METHOD("get_density"), &GroundGrass::get_density);
	ClassRegistry::bind_method(D_METHOD("set_range", "range"), &GroundGrass::set_range);
	ClassRegistry::bind_method(D_METHOD("get_range"), &GroundGrass::get_range);
	ClassRegistry::bind_method(D_METHOD("set_blade_height", "height"), &GroundGrass::set_blade_height);
	ClassRegistry::bind_method(D_METHOD("get_blade_height"), &GroundGrass::get_blade_height);
	ClassRegistry::bind_method(D_METHOD("set_blade_width", "width"), &GroundGrass::set_blade_width);
	ClassRegistry::bind_method(D_METHOD("get_blade_width"), &GroundGrass::get_blade_width);
	ClassRegistry::bind_method(D_METHOD("set_base_color", "color"), &GroundGrass::set_base_color);
	ClassRegistry::bind_method(D_METHOD("get_base_color"), &GroundGrass::get_base_color);
	ClassRegistry::bind_method(D_METHOD("set_tip_color", "color"), &GroundGrass::set_tip_color);
	ClassRegistry::bind_method(D_METHOD("get_tip_color"), &GroundGrass::get_tip_color);
	ClassRegistry::bind_method(D_METHOD("set_slots", "slots"), &GroundGrass::set_slots);
	ClassRegistry::bind_method(D_METHOD("get_slots"), &GroundGrass::get_slots);
	ClassRegistry::bind_method(D_METHOD("set_max_slope", "degrees"), &GroundGrass::set_max_slope);
	ClassRegistry::bind_method(D_METHOD("get_max_slope"), &GroundGrass::get_max_slope);
	ClassRegistry::bind_method(D_METHOD("set_wind", "wind"), &GroundGrass::set_wind);
	ClassRegistry::bind_method(D_METHOD("get_wind"), &GroundGrass::get_wind);
	ClassRegistry::bind_method(D_METHOD("set_push_radius", "radius"), &GroundGrass::set_push_radius);
	ClassRegistry::bind_method(D_METHOD("get_push_radius"), &GroundGrass::get_push_radius);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0.5,64,0.5,suffix:/m²"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "range", PROPERTY_HINT_RANGE, "10,200,1,suffix:m"), "set_range", "get_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blade_height", PROPERTY_HINT_RANGE, "0.02,4,0.01,suffix:m"), "set_blade_height", "get_blade_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blade_width", PROPERTY_HINT_RANGE, "0.002,1,0.001,suffix:m"), "set_blade_width", "get_blade_width");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "base_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_base_color", "get_base_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "tip_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_tip_color", "get_tip_color");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "slots"), "set_slots", "get_slots");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_slope", PROPERTY_HINT_RANGE, "0,90,0.1,suffix:deg"), "set_max_slope", "get_max_slope");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "wind"), "set_wind", "get_wind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "push_radius", PROPERTY_HINT_RANGE, "0,16,0.05,suffix:m"), "set_push_radius", "get_push_radius");
}
