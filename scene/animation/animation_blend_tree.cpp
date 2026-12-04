/**************************************************************************/
/*  animation_blend_tree.cpp                                              */

#include "scene/animation/animation_blend_tree.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
// Whether the method's argument at this position names a node in the tree.
static bool animation_blend_tree_takes_node_name(const String &in_method, int in_idx) {
	const bool wires = in_method == "connect_node" || in_method == "disconnect_node";
	if (in_idx == 2) {
		return wires;
	}
	if (in_idx != 0) {
		return false;
	}
	return wires || in_method == "get_node" || in_method == "has_node" || in_method == "rename_node" || in_method == "remove_node" || in_method == "set_node_position" || in_method == "get_node_position";
}
#endif

AnimationNode::NodeTimeInfo AnimationNodeOutput::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.weight = 1.0;
	return blend_input(in_process_state, in_instance, 0, pi, FILTER_IGNORE, true, in_test_only);
}

AnimationNodeOutput::AnimationNodeOutput() {
	add_input("output");
}

// The name is bound in, so a child that changes can be found again.
void AnimationNodeBlendTree::_watch_child(const Ref<AnimationNode> &in_child, const StringName &in_name_arg) {
	in_child->connect_changed(member_callable(this, &AnimationNodeBlendTree::_child_node_changed).bind(in_name_arg), CONNECT_REFERENCE_COUNTED);
}

void AnimationNodeBlendTree::add_node(const StringName &in_name_arg, const Ref<AnimationNode> &in_node_arg, const Vector2 &in_position) {
	RETURN_IF(nodes.has(in_name_arg));
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(in_name_arg == SCENE_NAME(output));
	RETURN_IF(String(in_name_arg).contains_char('/'));

	Node added{ in_node_arg, in_position, {} };
	added.connections.resize(in_node_arg->get_input_count());
	nodes[in_name_arg] = added;

	emit_changed();
	emit_signal(CACHED_NAME("tree_changed"));

	_add_node(in_node_arg);
	_watch_child(in_node_arg, in_name_arg);
}

Ref<AnimationNode> AnimationNodeBlendTree::get_node(const StringName &in_name_arg) const {
	const Node *node = nodes.getptr(in_name_arg);
	RETURN_VALUE_IF_NULL(node, Ref<AnimationNode>());
	return node->node;
}

void AnimationNodeBlendTree::set_node_position(const StringName &in_node_arg, const Vector2 &in_position) {
	RETURN_IF(!nodes.has(in_node_arg));
	nodes[in_node_arg].position = in_position;
}

Vector2 AnimationNodeBlendTree::get_node_position(const StringName &in_node_arg) const {
	RETURN_VALUE_IF(!nodes.has(in_node_arg), Vector2());
	return nodes[in_node_arg].position;
}

void AnimationNodeBlendTree::get_child_nodes(LocalVector<ChildNode> *out_child_nodes) {
	for (const KeyValue<StringName, Node> &E : nodes) {
		ChildNode child;
		child.name = E.key;
		child.node = E.value.node;
		out_child_nodes->push_back(child);
	}
}

const LocalVector<StringName> *AnimationNodeBlendTree::get_node_connection_array(const StringName &in_name_arg) const {
	const Node *node = nodes.getptr(in_name_arg);
	RETURN_VALUE_IF_NULL(node, nullptr);
	return &node->connections;
}

// An empty target disconnects.
void AnimationNodeBlendTree::_retarget_connections(const StringName &in_from, const StringName &in_to) {
	for (KeyValue<StringName, Node> &E : nodes) {
		for (StringName &source : E.value.connections) {
			if (source == in_from) {
				source = in_to;
			}
		}
	}
}

bool AnimationNodeBlendTree::_is_output_taken(const StringName &in_output_node) const {
	for (const KeyValue<StringName, Node> &E : nodes) {
		if (E.value.connections.has(in_output_node)) {
			return true;
		}
	}
	return false;
}

void AnimationNodeBlendTree::remove_node(const StringName &in_name_arg) {
	RETURN_IF(!nodes.has(in_name_arg));
	RETURN_IF(in_name_arg == SCENE_NAME(output)); // The output node stays.

	{
		// Scoped, so the tree's own reference is the last one when it is erased.
		const Ref<AnimationNode> child = nodes[in_name_arg].node;
		_remove_node(child);
		child->disconnect_changed(member_callable(this, &AnimationNodeBlendTree::_child_node_changed));
	}
	nodes.erase(in_name_arg);
	_retarget_connections(in_name_arg, StringName());

	emit_signal(CACHED_NAME("animation_node_removed"), get_instance_id(), in_name_arg);
	emit_changed();
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationNodeBlendTree::rename_node(const StringName &in_name_arg, const StringName &in_new_name) {
	RETURN_IF(!nodes.has(in_name_arg));
	RETURN_IF(nodes.has(in_new_name));
	RETURN_IF(in_name_arg == SCENE_NAME(output));
	RETURN_IF(in_new_name == SCENE_NAME(output));

	nodes[in_name_arg].node->disconnect_changed(member_callable(this, &AnimationNodeBlendTree::_child_node_changed));

	const Node moved = nodes[in_name_arg]; // A copy, because inserting may move the map's storage.
	nodes[in_new_name] = moved;
	nodes.erase(in_name_arg);
	_retarget_connections(in_name_arg, in_new_name);
	_watch_child(nodes[in_new_name].node, in_new_name);

	emit_signal(CACHED_NAME("animation_node_renamed"), get_instance_id(), in_name_arg, in_new_name);
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationNodeBlendTree::connect_node(const StringName &in_input_node, int in_input_index, const StringName &in_output_node) {
	RETURN_IF(!nodes.has(in_output_node));
	RETURN_IF(!nodes.has(in_input_node));
	RETURN_IF(in_output_node == SCENE_NAME(output));
	RETURN_IF(in_input_node == in_output_node);

	const Ref<AnimationNode> input = nodes[in_input_node].node;
	RETURN_IF_BAD_INDEX(in_input_index, (int)nodes[in_input_node].connections.size());

	// A node feeds one input only.
	for (const KeyValue<StringName, Node> &E : nodes) {
		for (const StringName &output : E.value.connections) {
			RETURN_IF(output == in_output_node);
		}
	}
	nodes[in_input_node].connections[in_input_index] = in_output_node;

	emit_changed();
	_node_updated(input->get_instance_id());
}

void AnimationNodeBlendTree::disconnect_node(const StringName &in_node_arg, int in_input_index) {
	RETURN_IF(!nodes.has(in_node_arg));

	const Ref<AnimationNode> input = nodes[in_node_arg].node;
	RETURN_IF_BAD_INDEX(in_input_index, (int)nodes[in_node_arg].connections.size());

	nodes[in_node_arg].connections[in_input_index] = StringName();
	_node_updated(input->get_instance_id());
}

AnimationNodeBlendTree::ConnectionError AnimationNodeBlendTree::can_connect_node(const StringName &in_input_node, int in_input_index, const StringName &in_output_node) const {
	if (!nodes.has(in_output_node) || in_output_node == SCENE_NAME(output)) {
		return CONNECTION_ERROR_NO_OUTPUT;
	}
	if (!nodes.has(in_input_node)) {
		return CONNECTION_ERROR_NO_INPUT;
	}
	if (in_input_node == in_output_node) {
		return CONNECTION_ERROR_SAME_NODE;
	}

	const LocalVector<StringName> &slots = nodes[in_input_node].connections;
	if (in_input_index < 0 || in_input_index >= (int)slots.size()) {
		return CONNECTION_ERROR_NO_INPUT_INDEX;
	}
	if (slots[in_input_index] != StringName() || _is_output_taken(in_output_node)) {
		return CONNECTION_ERROR_CONNECTION_EXISTS;
	}
	return CONNECTION_OK;
}

void AnimationNodeBlendTree::get_node_connections(LocalVector<NodeConnection> *out_connections) const {
	for (const KeyValue<StringName, Node> &E : nodes) {
		for (uint32_t i = 0; i < E.value.connections.size(); i++) {
			const StringName &source = E.value.connections[i];
			if (source != StringName()) {
				out_connections->push_back(NodeConnection{ E.key, static_cast<int>(i), source });
			}
		}
	}
}

AnimationNode::NodeTimeInfo AnimationNodeBlendTree::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const Ref<AnimationNodeOutput> output = nodes[SCENE_NAME(output)].node;
	RETURN_VALUE_IF(output.is_null(), NodeTimeInfo());

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.weight = 1.0;
	AnimationNodeInstance &output_instance = in_instance.get_child_instance_by_path(SCENE_NAME(output));
	return _blend_node(in_process_state, in_instance, output_instance, pi, FILTER_IGNORE, true, in_test_only, nullptr);
}

LocalVector<StringName> AnimationNodeBlendTree::get_node_list() const {
	LocalVector<StringName> names;
	names.reserve(nodes.size());
	for (const KeyValue<StringName, Node> &E : nodes) {
		names.push_back(E.key);
	}
	names.sort_custom<StringName::AlphCompare>();
	return names;
}

TypedArray<StringName> AnimationNodeBlendTree::get_node_list_as_typed_array() const {
	const LocalVector<StringName> names = get_node_list();
	TypedArray<StringName> list;
	list.resize(names.size());
	for (uint32_t i = 0; i < names.size(); i++) {
		list[i] = names[i];
	}
	return list;
}

// Saved properties are "nodes/<name>/<field>" and one flat "node_connections" list.
bool AnimationNodeBlendTree::_set_node_field(const String &in_name_arg, const String &in_field, const Variant &in_value) {
	if (in_field == "node") {
		const Ref<AnimationNode> child = in_value;
		if (child.is_valid()) {
			add_node(in_name_arg, child);
		}
		return true;
	}
	if (in_field == "position") {
		if (nodes.has(in_name_arg)) {
			nodes[in_name_arg].position = in_value;
		}
		return true;
	}
	return false;
}

// Each link is three entries: input node, input slot, output node.
void AnimationNodeBlendTree::_connect_triples(const Array &in_triples) {
	for (int i = 0; i < in_triples.size(); i += 3) {
		connect_node(in_triples[i], in_triples[i + 1], in_triples[i + 2]);
	}
}

bool AnimationNodeBlendTree::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String path = in_name_arg;
	if (path.begins_with("nodes/")) {
		return _set_node_field(path.get_slicec('/', 1), path.get_slicec('/', 2), in_value);
	}
	if (path != "node_connections") {
		return false;
	}
	const Array conns = in_value;
	RETURN_VALUE_IF(conns.size() % 3 != 0, false);
	_connect_triples(conns);
	return true;
}

bool AnimationNodeBlendTree::_get_node_field(const String &in_name_arg, const String &in_field, Variant &out_ret) const {
	const Node *found = nodes.getptr(in_name_arg);
	if (!found) {
		return false;
	}
	if (in_field == "node") {
		out_ret = found->node;
	} else if (in_field == "position") {
		out_ret = found->position;
	} else {
		return false;
	}
	return true;
}

Array AnimationNodeBlendTree::_get_connection_triples() const {
	LocalVector<NodeConnection> links;
	get_node_connections(&links);
	Array triples;
	triples.resize(links.size() * 3);
	int at = 0;
	for (const NodeConnection &link : links) {
		triples[at++] = link.input_node;
		triples[at++] = link.input_index;
		triples[at++] = link.output_node;
	}
	return triples;
}

bool AnimationNodeBlendTree::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String path = in_name_arg;
	if (path.begins_with("nodes/")) {
		return _get_node_field(path.get_slicec('/', 1), path.get_slicec('/', 2), out_ret);
	}
	if (path != "node_connections") {
		return false;
	}
	out_ret = _get_connection_triples();
	return true;
}

void AnimationNodeBlendTree::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<StringName, Node> &E : nodes) {
		const String prefix = "nodes/" + String(E.key);
		// The output node is built by the tree itself, so only its place is saved.
		if (E.key != SCENE_NAME(output)) {
			in_list_arg->push_back(PropertyInfo(Variant::OBJECT, prefix + "/node", PROPERTY_HINT_RESOURCE_TYPE, AnimationNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR));
		}
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, prefix + "/position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	}
	// Listed last, so every node exists before it is connected.
	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "node_connections", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
}

void AnimationNodeBlendTree::reset_state() {
	graph_offset = Vector2();
	nodes.clear();
	_initialize_node_tree();
	emit_changed();
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationNodeBlendTree::validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const {
	AnimationRootNode::validate_node(in_tree_arg, in_path);

	const LocalVector<StringName> *sink = get_node_connection_array(SCENE_NAME(output));
	if (!nodes.has((*sink)[0])) {
		add_validation_error(in_tree_arg, String(in_path) + SCENE_NAME(output) + "/", RTR("Nothing connected to output."));
	}

	for (const KeyValue<StringName, Node> &E : nodes) {
		if (E.key == SCENE_NAME(output)) {
			continue; // Checked above, under its own message.
		}
		const LocalVector<StringName> &sources = E.value.connections;
		for (uint32_t i = 0; i < sources.size(); i++) {
			if (!nodes.has(sources[i])) {
				add_validation_error(in_tree_arg, String(in_path) + String(E.key) + "/", "Nothing connected to", i);
			}
		}
	}
}

void AnimationNodeBlendTree::_child_node_changed(const StringName &in_node_arg) {
	RETURN_IF(!nodes.has(in_node_arg));
	Node &changed = nodes[in_node_arg];
	changed.connections.resize(changed.node->get_input_count());
	emit_signal(CACHED_NAME("node_changed"), in_node_arg);
}

#ifdef TOOLS_ENABLED
void AnimationNodeBlendTree::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	if (animation_blend_tree_takes_node_name(in_function, in_idx_arg)) {
		for (const KeyValue<StringName, Node> &E : nodes) {
			out_options->push_back(String(E.key).quote());
		}
	}
	AnimationRootNode::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationNodeBlendTree::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_node", "name", "node", "position"), &AnimationNodeBlendTree::add_node, DEFVAL(Vector2()));
	ClassRegistry::bind_method(D_METHOD("get_node", "name"), &AnimationNodeBlendTree::get_node);
	ClassRegistry::bind_method(D_METHOD("remove_node", "name"), &AnimationNodeBlendTree::remove_node);
	ClassRegistry::bind_method(D_METHOD("rename_node", "name", "new_name"), &AnimationNodeBlendTree::rename_node);
	ClassRegistry::bind_method(D_METHOD("has_node", "name"), &AnimationNodeBlendTree::has_node);
	ClassRegistry::bind_method(D_METHOD("connect_node", "input_node", "input_index", "output_node"), &AnimationNodeBlendTree::connect_node);
	ClassRegistry::bind_method(D_METHOD("disconnect_node", "input_node", "input_index"), &AnimationNodeBlendTree::disconnect_node);
	ClassRegistry::bind_method(D_METHOD("get_node_list"), &AnimationNodeBlendTree::get_node_list_as_typed_array);

	ClassRegistry::bind_method(D_METHOD("set_node_position", "name", "position"), &AnimationNodeBlendTree::set_node_position);
	ClassRegistry::bind_method(D_METHOD("get_node_position", "name"), &AnimationNodeBlendTree::get_node_position);

	ClassRegistry::bind_method(D_METHOD("set_graph_offset", "offset"), &AnimationNodeBlendTree::set_graph_offset);
	ClassRegistry::bind_method(D_METHOD("get_graph_offset"), &AnimationNodeBlendTree::get_graph_offset);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "graph_offset", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_graph_offset", "get_graph_offset");

	BIND_CONSTANT(CONNECTION_OK);
	BIND_CONSTANT(CONNECTION_ERROR_NO_INPUT);
	BIND_CONSTANT(CONNECTION_ERROR_NO_INPUT_INDEX);
	BIND_CONSTANT(CONNECTION_ERROR_NO_OUTPUT);
	BIND_CONSTANT(CONNECTION_ERROR_SAME_NODE);
	BIND_CONSTANT(CONNECTION_ERROR_CONNECTION_EXISTS);

	ADD_SIGNAL(MethodInfo("node_changed", PropertyInfo(Variant::STRING_NAME, "node_name")));
}

void AnimationNodeBlendTree::_initialize_node_tree() {
	Ref<AnimationNodeOutput> sink;
	sink.instantiate();
	Node placed{ sink, Vector2(300, 150), {} };
	placed.connections.resize(1);
	nodes[SCENE_NAME(output)] = placed;
}

AnimationNodeBlendTree::AnimationNodeBlendTree() {
	_initialize_node_tree();
}
