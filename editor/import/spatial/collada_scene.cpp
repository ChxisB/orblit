/**************************************************************************/
/*  collada_scene.cpp                                                     */

#include "editor/import/spatial/collada.h"
#include "editor/import/spatial/collada_reader.h"

namespace {

// The matrix one transform element stands for. A short list moves nothing.
Transform3D transform_of(const ColladaNode::XForm &in_xform) {
	const Vector<float> &data = in_xform.data;
	Transform3D step;
	switch (in_xform.op) {
		case ColladaNode::XForm::OP_ROTATE:
			if (data.size() >= 4) {
				step.rotate(Vector3(data[0], data[1], data[2]), Math::deg_to_rad(data[3]));
			}
			break;
		case ColladaNode::XForm::OP_SCALE:
			if (data.size() >= 3) {
				step.scale(Vector3(data[0], data[1], data[2]));
			}
			break;
		case ColladaNode::XForm::OP_TRANSLATE:
			if (data.size() >= 3) {
				step.origin = Vector3(data[0], data[1], data[2]);
			}
			break;
		case ColladaNode::XForm::OP_MATRIX:
			if (data.size() >= 16) {
				step = ColladaXml::transform_from_array(data);
			}
			break;
		case ColladaNode::XForm::OP_VISIBILITY:
			break;
	}
	return step;
}

} // namespace

bool ColladaVertex::operator<(const ColladaVertex &in_other) const {
	if (uid != in_other.uid) {
		return uid < in_other.uid;
	}
	if (vertex != in_other.vertex) {
		return vertex < in_other.vertex;
	}
	if (normal != in_other.normal) {
		return normal < in_other.normal;
	}
	if (uv != in_other.uv) {
		return uv < in_other.uv;
	}
	if (uv2 != in_other.uv2) {
		return uv2 < in_other.uv2;
	}
	if (weights.size() != in_other.weights.size()) {
		return weights.size() < in_other.weights.size();
	}
	for (int i = 0; i < weights.size(); i++) {
		if (weights[i].bone_idx != in_other.weights[i].bone_idx) {
			return weights[i].bone_idx < in_other.weights[i].bone_idx;
		}
		if (weights[i].weight != in_other.weights[i].weight) {
			return weights[i].weight < in_other.weights[i].weight;
		}
	}
	return color < in_other.color;
}

void ColladaVertex::fix_unit_scale(const Collada &in_state_arg) {
	vertex *= in_state_arg.state.unit_scale;
}

Transform3D ColladaNode::compute_transform(const Collada &in_state_arg) const {
	Transform3D total;
	for (const XForm &xform : xform_list) {
		total = total * transform_of(xform);
	}
	total.origin *= in_state_arg.state.unit_scale;
	return total;
}

Transform3D ColladaNode::get_global_transform() const {
	if (!parent) {
		return default_transform;
	}
	return parent->get_global_transform() * default_transform;
}

ColladaNode::~ColladaNode() {
	for (ColladaNode *child : children) {
		heap_delete(child);
	}
}

Vector<float> ColladaAnimationTrack::get_value_at_time(float in_time) const {
	RETURN_VALUE_IF(keys.is_empty(), Vector<float>());
	int i = 0;
	while (i < keys.size() && !(keys[i].time > in_time)) {
		i++;
	}
	if (i == 0 || i == keys.size()) {
		return keys[MAX(i - 1, 0)].data;
	}

	const Key &from = keys[i - 1];
	const Key &to = keys[i];
	const float c = (in_time - from.time) / (to.time - from.time);
	// Sixteen numbers are a matrix, which must not be blended number by number.
	if (to.data.size() == 16) {
		const Transform3D start = ColladaXml::transform_from_array(from.data);
		const Transform3D end = ColladaXml::transform_from_array(to.data);
		return ColladaXml::transform_to_array(c < 0.001 ? start : start.interpolate_with(end, c));
	}

	Vector<float> blend;
	blend.resize(to.data.size());
	for (int j = 0; j < blend.size(); j++) {
		blend.write[j] = static_cast<float>(to.data[j] * c + from.data[j] * (1.0 - c));
	}
	return blend;
}
