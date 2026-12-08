/**************************************************************************/
/*  swarm_view.cpp                                                        */

#include "swarm_view.h"

#include "core/config/engine.h"
#include "core/math/math_funcs_binary.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

#include <cstring>

namespace {

// The least a MultiMesh holds once it is used, so a few motes coming and going do not resize it.
constexpr uint32_t MIN_CAPACITY = 64;
// The buffer shrinks when it holds this many times what is drawn.
constexpr uint32_t SHRINK_FACTOR = 4;
constexpr uint32_t COLOR_FLOATS = 4;

// The Transform3D of a mote as the MultiMesh lays out three rows of four floats.
void write_transform_3d(const uint8_t *in_value, float *out_row_arg) {
	const Transform3D &transform = *reinterpret_cast<const Transform3D *>(in_value);
	for (int i = 0; i < 3; i++) {
		out_row_arg[i * 4 + 0] = transform.basis.rows[i][0];
		out_row_arg[i * 4 + 1] = transform.basis.rows[i][1];
		out_row_arg[i * 4 + 2] = transform.basis.rows[i][2];
		out_row_arg[i * 4 + 3] = transform.origin[i];
	}
}

// The x and y axes and the origin of a Transform3D as the two rows of four floats a 2D MultiMesh takes.
void write_transform_3d_as_2d(const uint8_t *in_value, float *out_row_arg) {
	const Transform3D &transform = *reinterpret_cast<const Transform3D *>(in_value);
	for (int i = 0; i < 2; i++) {
		out_row_arg[i * 4 + 0] = transform.basis.rows[i][0];
		out_row_arg[i * 4 + 1] = transform.basis.rows[i][1];
		out_row_arg[i * 4 + 2] = 0;
		out_row_arg[i * 4 + 3] = transform.origin[i];
	}
}

void write_position_2d(const uint8_t *in_value, float *out_row_arg) {
	const Vector2 &position = *reinterpret_cast<const Vector2 *>(in_value);
	out_row_arg[0] = 1;
	out_row_arg[1] = 0;
	out_row_arg[2] = 0;
	out_row_arg[3] = position.x;
	out_row_arg[4] = 0;
	out_row_arg[5] = 1;
	out_row_arg[6] = 0;
	out_row_arg[7] = position.y;
}

// Writes the first `in_limit` motes of the query into the buffer, and returns how many it wrote. The writer is
// a template argument so the loop has no call in it.
template <void (*Write)(const uint8_t *, float *)>
uint32_t write_rows(SwarmQuery &in_query, const SwarmViewLayout &in_layout, float *out_buffer_arg, uint32_t in_limit) {
	uint32_t written = 0;
	const SwarmViewSource &transform = in_layout.transform;
	in_query.each([&](const SwarmSpan &in_span) {
		const uint8_t *values = in_span.columns[transform.column] + transform.field_offset;
		const uint8_t *colors = in_layout.color ? in_span.columns[in_layout.color->column] + in_layout.color->field_offset : nullptr;
		for (uint32_t i = 0; i < in_span.count && written < in_limit; i++, written++) {
			float *row = out_buffer_arg + size_t(written) * in_layout.stride;
			Write(values + size_t(i) * transform.component_size, row);
			if (colors) {
				memcpy(row + in_layout.transform_floats, colors + size_t(i) * in_layout.color->component_size, COLOR_FLOATS * sizeof(float));
			}
		}
	});
	return written;
}

uint32_t write_all(SwarmQuery &in_query, const SwarmViewLayout &in_layout, float *out_buffer_arg, uint32_t in_limit) {
	switch (in_layout.kind) {
		case SwarmViewLayout::ROW_TRANSFORM_3D:
			return write_rows<write_transform_3d>(in_query, in_layout, out_buffer_arg, in_limit);
		case SwarmViewLayout::ROW_TRANSFORM_3D_AS_2D:
			return write_rows<write_transform_3d_as_2d>(in_query, in_layout, out_buffer_arg, in_limit);
		case SwarmViewLayout::ROW_POSITION_2D:
			return write_rows<write_position_2d>(in_query, in_layout, out_buffer_arg, in_limit);
	}
	return 0;
}

// "Component.field" as its two names. False when either half is missing.
bool split_source(const String &in_source, StringName &out_component, StringName &out_field) {
	const int dot = in_source.find_char('.');
	if (dot <= 0 || dot == in_source.length() - 1) {
		return false;
	}
	out_component = in_source.substr(0, dot);
	out_field = in_source.substr(dot + 1);
	return true;
}

// Looks up a source, or says why it cannot be used. `in_accepted` has a bit for each field type that fits.
String find_source(const SwarmWorld &in_world, const String &in_text, uint32_t in_accepted, SwarmViewSource &out_source) {
	StringName component_name;
	StringName field_name;
	if (!split_source(in_text, component_name, field_name)) {
		return vformat("\"%s\" is not a source. Write it as \"Component.field\".", in_text);
	}
	const ComponentId id = in_world.find_component(component_name);
	if (id == INVALID_COMPONENT) {
		return vformat("The component \"%s\" does not exist in the world yet.", component_name);
	}
	const SwarmComponent &info = in_world.get_component_info(id);
	const SwarmField *field = info.find_field(field_name);
	if (field == nullptr) {
		return vformat("The component \"%s\" has no field \"%s\".", component_name, field_name);
	}
	if (!(in_accepted & (1u << field->type))) {
		return vformat("The field \"%s\" has a type the view cannot draw from.", in_text);
	}
	out_source.component = id;
	out_source.type = field->type;
	out_source.component_size = info.size;
	out_source.field_offset = field->offset;
	return String();
}

constexpr uint32_t type_bit(SwarmFieldType in_type_arg) {
	return 1u << in_type_arg;
}

// The kind and size of an instance for this MultiMesh and transform field.
void set_shape(const MultiMesh &in_multimesh, SwarmViewLayout &out_layout) {
	if (in_multimesh.get_transform_format() == MultiMesh::TRANSFORM_3D) {
		out_layout.kind = SwarmViewLayout::ROW_TRANSFORM_3D;
		out_layout.transform_floats = 12;
	} else {
		out_layout.kind = out_layout.transform.type == FIELD_VECTOR2 ? SwarmViewLayout::ROW_POSITION_2D : SwarmViewLayout::ROW_TRANSFORM_3D_AS_2D;
		out_layout.transform_floats = 8;
	}
	out_layout.stride = out_layout.transform_floats + (in_multimesh.is_using_colors() ? COLOR_FLOATS : 0) + (in_multimesh.is_using_custom_data() ? COLOR_FLOATS : 0);
}

} // namespace

void SwarmView::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_multimesh", "multimesh"), &SwarmView::set_multimesh);
	ClassRegistry::bind_method(D_METHOD("get_multimesh"), &SwarmView::get_multimesh);
	ClassRegistry::bind_method(D_METHOD("set_transform_source", "source"), &SwarmView::set_transform_source);
	ClassRegistry::bind_method(D_METHOD("get_transform_source"), &SwarmView::get_transform_source);
	ClassRegistry::bind_method(D_METHOD("set_color_source", "source"), &SwarmView::set_color_source);
	ClassRegistry::bind_method(D_METHOD("get_color_source"), &SwarmView::get_color_source);
	ClassRegistry::bind_method(D_METHOD("set_without", "components"), &SwarmView::set_without);
	ClassRegistry::bind_method(D_METHOD("get_without"), &SwarmView::get_without);
	ClassRegistry::bind_method(D_METHOD("refresh"), &SwarmView::refresh);
	ClassRegistry::bind_method(D_METHOD("get_drawn_count"), &SwarmView::get_drawn_count);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "multimesh", PROPERTY_HINT_RESOURCE_TYPE, "MultiMesh"), "set_multimesh", "get_multimesh");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "transform_source"), "set_transform_source", "get_transform_source");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "color_source"), "set_color_source", "get_color_source");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "without"), "set_without", "get_without");
}

SwarmView::SwarmView() {
	set_frame_enabled(true);
}

void SwarmView::set_multimesh(const Ref<MultiMesh> &in_multimesh) {
	multimesh = in_multimesh;
	_reset();
}

void SwarmView::set_transform_source(const String &in_source) {
	transform_source = in_source;
	_reset();
}

void SwarmView::set_color_source(const String &in_source) {
	color_source = in_source;
	_reset();
}

void SwarmView::set_without(const PackedStringArray &in_components) {
	without = in_components;
	_reset();
}

// Drops what was worked out, so the next refresh reads the sources again. The world is let go too, so a stage
// that is freed frees its world.
void SwarmView::_reset() {
	layout.reset();
	query.reset();
	buffer.clear();
	capacity = 0;
	drawn = 0;
	visible_set = false;
	reported = false;
}

String SwarmView::_read_layout(const SwarmWorld &in_world, SwarmViewLayout &out_layout) const {
	if (multimesh.is_null()) {
		return "The view has no MultiMesh.";
	}
	const bool is_3d = multimesh->get_transform_format() == MultiMesh::TRANSFORM_3D;
	const uint32_t accepted = is_3d ? type_bit(FIELD_TRANSFORM3D) : (type_bit(FIELD_TRANSFORM3D) | type_bit(FIELD_VECTOR2));
	String problem = find_source(in_world, transform_source, accepted, out_layout.transform);
	if (!problem.is_empty()) {
		return problem;
	}
	set_shape(*multimesh.ptr(), out_layout);
	if (color_source.is_empty()) {
		return String();
	}
	if (!multimesh->is_using_colors()) {
		return "The view has a color source, so its MultiMesh needs use_colors turned on.";
	}
	SwarmViewSource color;
	problem = find_source(in_world, color_source, type_bit(FIELD_COLOR), color);
	color.column = color.component == out_layout.transform.component ? 0 : 1;
	out_layout.color = color;
	return problem;
}

bool SwarmView::_resolve() {
	const Ref<SwarmWorld> world = get_stage()->get_swarm();
	SwarmViewLayout built;
	String problem = _read_layout(*world.ptr(), built);
	SwarmQueryTerms terms;
	terms.with.push_back(built.transform.component);
	if (problem.is_empty() && built.color && built.color->column == 1) {
		terms.with.push_back(built.color->component);
	}
	for (int i = 0; i < without.size() && problem.is_empty(); i++) {
		const ComponentId id = world->find_component(without[i]);
		if (id == INVALID_COMPONENT) {
			problem = vformat("The component \"%s\" in without does not exist in the world yet.", without[i]);
		} else {
			terms.without.push_back(id);
		}
	}
	if (!problem.is_empty()) {
		if (!reported) {
			PRINT_ERROR(vformat("%s: %s", get_description(), problem));
			reported = true;
		}
		return false;
	}
	query.emplace(world, terms);
	layout = built;
	return true;
}

uint32_t SwarmView::_count_rows() {
	uint32_t total = 0;
	query->each([&total](const SwarmSpan &in_span) { total += in_span.count; });
	return MIN(total, MAX_INSTANCES);
}

// Sizes the MultiMesh and the buffer for `in_count` instances. It grows by doubling and shrinks only when it holds
// far more than it draws, so motes coming and going do not resize it each frame.
void SwarmView::_fit_buffer(uint32_t in_count) {
	const uint32_t wanted = MAX(MIN_CAPACITY, Math::next_power_of_2(in_count));
	if (in_count <= capacity && capacity <= wanted * SHRINK_FACTOR) {
		return;
	}
	capacity = wanted;
	multimesh->set_instance_count(int(capacity));
	buffer.resize(int64_t(capacity) * layout->stride);
	memset(buffer.ptrw(), 0, size_t(buffer.size()) * sizeof(float));
	visible_set = false;
}

void SwarmView::_publish(uint32_t in_count) {
	if (in_count > 0) {
		multimesh->set_buffer(buffer);
	}
	if (!visible_set || in_count != drawn) {
		multimesh->set_visible_instance_count(int(in_count));
		visible_set = true;
	}
	drawn = in_count;
}

void SwarmView::refresh() {
	RETURN_IF_MSG(!is_inside_stage(), "A view draws only while it is in a stage.");
	if (!layout && !_resolve()) {
		return;
	}
	const uint32_t count = _count_rows();
	_fit_buffer(count);
	(void)write_all(*query, *layout, buffer.ptrw(), count);
	_publish(count);
}

void SwarmView::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
		case NOTIFICATION_EXIT_STAGE: {
			_reset();
		} break;
		case NOTIFICATION_FRAME: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				refresh();
			}
		} break;
	}
}
