/**************************************************************************/
/*  rts_resource_node_3d.cpp                                              */

#include "rts_resource_node_3d.h"

#include "rts_steering.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

RtsResourceNode3D::RtsResourceNode3D() {
	add_to_group(RtsGroups::nodes());
}

RtsResourceNode3D *RtsResourceNode3D::find_near(const Entity *in_from, const Vector3 &in_point, float in_slack) {
	if (!in_from->is_inside_stage()) {
		return nullptr;
	}
	RtsResourceNode3D *nearest = nullptr;
	float best = MAX(in_slack, 0.0f);
	for (Entity *member : in_from->get_stage()->get_entities_in_group(RtsGroups::nodes())) {
		RtsResourceNode3D *node = Object::cast_to<RtsResourceNode3D>(member);
		if (node == nullptr || node->is_depleted()) {
			continue;
		}
		const float gap = RtsSteering::get_flat_distance(in_point, node->get_global_position()) - node->get_radius();
		if (gap <= best) {
			best = gap;
			nearest = node;
		}
	}
	return nearest;
}

void RtsResourceNode3D::set_amount(float in_amount) {
	amount = Math::is_finite(in_amount) ? MAX(in_amount, 0.0f) : 0.0f;
}

void RtsResourceNode3D::remove(float in_amount) {
	if (is_depleted() || !Math::is_finite(in_amount) || in_amount <= 0.0f) {
		return;
	}
	amount = MAX(amount - in_amount, 0.0f);
	if (is_depleted()) {
		emit_signal(CACHED_NAME("depleted"));
		if (is_inside_stage()) {
			get_stage()->queue_delete(this);
		}
	}
}

void RtsResourceNode3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("remove", "amount"), &RtsResourceNode3D::remove);
	ClassRegistry::bind_method(D_METHOD("is_depleted"), &RtsResourceNode3D::is_depleted);

	ClassRegistry::bind_method(D_METHOD("set_resource", "resource"), &RtsResourceNode3D::set_resource);
	ClassRegistry::bind_method(D_METHOD("get_resource"), &RtsResourceNode3D::get_resource);
	ClassRegistry::bind_method(D_METHOD("set_amount", "amount"), &RtsResourceNode3D::set_amount);
	ClassRegistry::bind_method(D_METHOD("get_amount"), &RtsResourceNode3D::get_amount);
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &RtsResourceNode3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &RtsResourceNode3D::get_radius);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "resource"), "set_resource", "get_resource");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "amount", PROPERTY_HINT_RANGE, "0,100000,1,or_greater"), "set_amount", "get_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.05,10,0.05,or_greater,suffix:m"), "set_radius", "get_radius");

	ADD_SIGNAL(MethodInfo("depleted"));
}
