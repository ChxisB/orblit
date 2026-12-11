/**************************************************************************/
/*  collada_parse_scene.cpp                                               */

#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

// The node tree of each visual scene.
namespace ColladaParse {
namespace {

Collada::Node *read_node(XMLParser &in_parser, Collada &in_collada);

// Files that leave <skeleton> out name the joints through the skin instead.
Collada::NodeGeometry *take_skin_skeletons(Collada::State &state, Collada::NodeGeometry *geom) {
	Collada::SkinControllerData *skin = &state.skin_controller_data_map[geom->source];
	RETURN_VALUE_IF(!skin->joints.sources.has("JOINT"), geom);
	const String joint_arr = skin->joints.sources["JOINT"];
	RETURN_VALUE_IF(!skin->sources.has(joint_arr), geom);
	geom->skeletons = skin->sources[joint_arr].sarray;
	return geom;
}

void read_instance_child(XMLParser &in_parser, Collada::NodeGeometry &r_geom) {
	const String name = in_parser.get_node_name();
	if (name == "instance_material") {
		const String symbol = in_parser.get_named_attribute_value("symbol");
		r_geom.material_map[symbol].target = ColladaXml::uri_to_id(in_parser.get_named_attribute_value("target"));
	} else if (name == "skeleton") {
		in_parser.read();
		const String uri = ColladaXml::uri_to_id(in_parser.get_node_data());
		if (!uri.is_empty()) {
			r_geom.skeletons.push_back(uri);
		}
	}
}

Collada::Node *read_instance_geometry(XMLParser &in_parser, Collada::State &state) {
	const String type = in_parser.get_node_name();
	Collada::NodeGeometry *geom = heap_new(Collada::NodeGeometry);
	geom->controller = type == "instance_controller";
	geom->source = ColladaXml::uri_to_id(in_parser.get_named_attribute_value_safe("url"));
	if (in_parser.is_empty()) {
		return geom;
	}
	while (ColladaXml::next_element(in_parser, type)) {
		read_instance_child(in_parser, *geom);
	}
	if (geom->controller && geom->skeletons.is_empty() && state.skin_controller_data_map.has(geom->source)) {
		return take_skin_skeletons(state, geom);
	}
	return geom;
}

// What camera and light instances share after their url is read.
void finish_instance(XMLParser &in_parser, const Collada::State &state, const char *in_tag, Collada::Node &r_node) {
	// Both look along another axis when the file is Z up.
	if (state.up_axis == Vector3::AXIS_Z) {
		r_node.post_transform.basis.rotate(Vector3(1, 0, 0), -Math::PI * 0.5);
	}
	if (!in_parser.is_empty()) {
		ColladaXml::skip_to_close(in_parser, in_tag);
	}
}

Collada::Node *read_instance(XMLParser &in_parser, Collada::State &state) {
	const String type = in_parser.get_node_name();
	if (type == "instance_geometry" || type == "instance_controller") {
		return read_instance_geometry(in_parser, state);
	}
	if (type == "instance_camera") {
		Collada::NodeCamera *camera = heap_new(Collada::NodeCamera);
		camera->camera = ColladaXml::uri_to_id(in_parser.get_named_attribute_value_safe("url"));
		finish_instance(in_parser, state, "instance_camera", *camera);
		return camera;
	}
	if (type == "instance_light") {
		Collada::NodeLight *light = heap_new(Collada::NodeLight);
		light->light = ColladaXml::uri_to_id(in_parser.get_named_attribute_value_safe("url"));
		finish_instance(in_parser, state, "instance_light", *light);
		return light;
	}
	if (!in_parser.is_empty()) {
		ColladaXml::skip_to_close(in_parser, type);
	}
	return nullptr;
}

struct ColladaNodeIdentity {
	String id;
	String name;
	// False when both had to be made up.
	bool named = false;
};

ColladaNodeIdentity read_node_identity(XMLParser &in_parser) {
	ColladaNodeIdentity identity;
	identity.id = in_parser.get_named_attribute_value_safe("id");
	identity.named = !identity.id.is_empty();
	if (!identity.named) {
		identity.id = "%NODEID%" + itos(Math::rand());
	}
	identity.name = in_parser.has_attribute("name") ? in_parser.get_named_attribute_value_safe("name") : in_parser.get_named_attribute_value_safe("id");
	if (identity.name.is_empty()) {
		identity.name = identity.id;
	} else {
		identity.named = true;
	}
	return identity;
}

// The name tracks and skins use for a bone, when the node is one.
Collada::NodeJoint *read_joint(XMLParser &in_parser, Collada::State &state, const ColladaNodeIdentity &in_identity) {
	const bool marked = in_parser.has_attribute("type") && in_parser.get_named_attribute_value("type") == "JOINT";
	if (!marked && !state.idref_joints.has(in_identity.name)) {
		return nullptr;
	}
	Collada::NodeJoint *joint = heap_new(Collada::NodeJoint);
	if (in_parser.has_attribute("sid")) {
		joint->sid = in_parser.get_named_attribute_value("sid");
	} else if (state.idref_joints.has(in_identity.name)) {
		joint->sid = in_identity.name;
	} else if (in_parser.has_attribute("name")) {
		joint->sid = in_parser.get_named_attribute_value_safe("name");
	}
	if (!joint->sid.is_empty()) {
		state.sid_to_node_map[joint->sid] = in_identity.id;
	}
	return joint;
}

// The element's place in XForm::Op, or -1 when it is not a transform.
int find_transform_op(const String &in_name) {
	static const char *const TAGS[] = { "rotate", "scale", "translate", "matrix", "visibility" };
	for (int i = 0; i < 5; i++) {
		if (in_name == TAGS[i]) {
			return i;
		}
	}
	return -1;
}

Collada::Node::XForm read_xform(XMLParser &in_parser, int in_op) {
	Collada::Node::XForm xform;
	if (in_parser.has_attribute("sid")) {
		xform.id = in_parser.get_named_attribute_value("sid");
	}
	xform.op = static_cast<Collada::Node::XForm::Op>(in_op);
	xform.data = ColladaXml::read_float_array(in_parser);
	return xform;
}

// What one <node> gathers before its type is known.
struct ColladaNodeBody {
	Collada::Node *node = nullptr;
	Vector<Collada::Node::XForm> xform_list;
	Vector<Collada::Node *> children;
	String empty_draw_type;
};

void read_node_element(XMLParser &in_parser, Collada &in_collada, ColladaNodeBody &r_body) {
	const String section = in_parser.get_node_name();
	const int op = find_transform_op(section);
	if (op >= 0) {
		r_body.xform_list.push_back(read_xform(in_parser, op));
	} else if (section == "empty_draw_type") {
		r_body.empty_draw_type = ColladaXml::read_element_text(in_parser);
	} else if (section == "node") {
		r_body.children.push_back(read_node(in_parser, in_collada));
	} else if (section.begins_with("instance_")) {
		if (r_body.node) {
			PRINT_ERROR("Multiple instance_* not supported.");
		} else {
			r_body.node = read_instance(in_parser, in_collada.state);
		}
	}
}

// A lone unnamed child takes its parent's name, so the name stays with it.
void hand_down_name(Collada::Node &r_node) {
	if (r_node.children.size() != 1) {
		return;
	}
	Collada::Node *child = r_node.children[0];
	if (!child->noname || r_node.noname) {
		return;
	}
	child->name = r_node.name;
	r_node.name = r_node.name + "-base";
}

Collada::Node *finish_node(Collada &in_collada, const ColladaNodeIdentity &in_identity, const ColladaNodeBody &in_body) {
	Collada::Node *node = in_body.node ? in_body.node : heap_new(Collada::Node);
	node->noname = !in_identity.named;
	node->xform_list = in_body.xform_list;
	node->children = in_body.children;
	for (Collada::Node *child : in_body.children) {
		child->parent = node;
	}
	node->name = in_identity.name;
	node->id = in_identity.id;
	node->empty_draw_type = in_body.empty_draw_type;
	hand_down_name(*node);
	node->default_transform = node->compute_transform(in_collada);
	in_collada.state.scene_map[node->id] = node;
	return node;
}

Collada::Node *read_node(XMLParser &in_parser, Collada &in_collada) {
	const ColladaNodeIdentity identity = read_node_identity(in_parser);
	ColladaNodeBody body;
	body.node = read_joint(in_parser, in_collada.state, identity);
	while (ColladaXml::next_element(in_parser, "node")) {
		read_node_element(in_parser, in_collada, body);
	}
	return finish_node(in_collada, identity, body);
}

} // namespace

void read_visual_scene(XMLParser &in_parser, Collada &in_collada) {
	const String id = in_parser.get_named_attribute_value("id");
	if (in_parser.is_empty()) {
		return;
	}
	Collada::VisualScene &vscene = in_collada.state.visual_scene_map[id];
	vscene = Collada::VisualScene();
	if (in_parser.has_attribute("name")) {
		vscene.name = in_parser.get_named_attribute_value("name");
	}
	while (ColladaXml::next_element(in_parser, "visual_scene")) {
		if (in_parser.get_node_name() == "node") {
			vscene.root_nodes.push_back(read_node(in_parser, in_collada));
		}
	}
}

void read_scene(XMLParser &in_parser, Collada &in_collada) {
	Collada::State &state = in_collada.state;
	if (in_parser.is_empty()) {
		return;
	}
	while (ColladaXml::next_element(in_parser, "scene")) {
		const String name = in_parser.get_node_name();
		if (name == "instance_visual_scene") {
			state.root_visual_scene = ColladaXml::uri_to_id(in_parser.get_named_attribute_value("url"));
		} else if (name == "instance_physics_scene") {
			state.root_physics_scene = ColladaXml::uri_to_id(in_parser.get_named_attribute_value("url"));
		}
	}
}

} // namespace ColladaParse
