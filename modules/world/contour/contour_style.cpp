/**************************************************************************/
/*  contour_style.cpp                                                     */

#include "contour_style.h"

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void ContourStyle::_connect_edges() {
	for (const Ref<ContourEdgeStyle> &edge : get_active_edges()) {
		edge->connect_changed(member_callable((Resource *)this, &ContourStyle::emit_changed), CONNECT_REFERENCE_COUNTED);
	}
}

void ContourStyle::_disconnect_edges() {
	for (const Ref<ContourEdgeStyle> &edge : get_active_edges()) {
		edge->disconnect_changed(member_callable((Resource *)this, &ContourStyle::emit_changed));
	}
}

void ContourStyle::set_edges(const TypedArray<ContourEdgeStyle> &in_edges) {
	_disconnect_edges();
	edges = in_edges;
	_connect_edges();
	emit_changed();
}

TypedArray<ContourEdgeStyle> ContourStyle::get_edges() const {
	return edges;
}

void ContourStyle::set_corner_degrees(float in_degrees) {
	RETURN_IF_MSG(!Math::is_finite(in_degrees), "The corner angle must be a finite number.");
	corner_degrees = CLAMP(in_degrees, 1.0f, 180.0f);
	emit_changed();
}

float ContourStyle::get_corner_degrees() const {
	return corner_degrees;
}

void ContourStyle::set_fill_texture(const Ref<Texture2D> &in_texture) {
	fill_texture = in_texture;
	emit_changed();
}

Ref<Texture2D> ContourStyle::get_fill_texture() const {
	return fill_texture;
}

Vector<Ref<ContourEdgeStyle>> ContourStyle::get_active_edges() const {
	Vector<Ref<ContourEdgeStyle>> active;
	for (int i = 0; i < edges.size(); i++) {
		const Ref<ContourEdgeStyle> edge = edges[i];
		if (edge.is_valid()) {
			active.push_back(edge);
		}
	}
	return active;
}

void ContourStyle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_edges", "edges"), &ContourStyle::set_edges);
	ClassRegistry::bind_method(D_METHOD("get_edges"), &ContourStyle::get_edges);
	ClassRegistry::bind_method(D_METHOD("set_corner_degrees", "degrees"), &ContourStyle::set_corner_degrees);
	ClassRegistry::bind_method(D_METHOD("get_corner_degrees"), &ContourStyle::get_corner_degrees);
	ClassRegistry::bind_method(D_METHOD("set_fill_texture", "texture"), &ContourStyle::set_fill_texture);
	ClassRegistry::bind_method(D_METHOD("get_fill_texture"), &ContourStyle::get_fill_texture);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "edges", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("ContourEdgeStyle")), "set_edges", "get_edges");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "corner_degrees", PROPERTY_HINT_RANGE, "1,180,0.1,suffix:°"), "set_corner_degrees", "get_corner_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fill_texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_fill_texture", "get_fill_texture");
}
