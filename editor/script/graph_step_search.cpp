/**************************************************************************/
/*  graph_step_search.cpp                                                 */

#include "graph_step_search.h"

#include "core/variant/variant.h"

namespace {

struct Place {
	float x = 0;
	float y = 0;
	int id = 0;
};

// Left to right, then top to bottom, then by id.
struct ReadingOrder {
	bool operator()(const Place &in_a_arg, const Place &in_b_arg) const {
		if (in_a_arg.x != in_b_arg.x) {
			return in_a_arg.x < in_b_arg.x;
		}
		if (in_a_arg.y != in_b_arg.y) {
			return in_a_arg.y < in_b_arg.y;
		}
		return in_a_arg.id < in_b_arg.id;
	}
};

Vector<int> _get_ids_in_reading_order(Vector<Place> in_places) {
	in_places.sort_custom<ReadingOrder>();
	Vector<int> ids;
	for (const Place &place : in_places) {
		ids.push_back(place.id);
	}
	return ids;
}

Place _get_place(const Dictionary &in_step_arg) {
	return Place{ in_step_arg.get("x", 0.0f), in_step_arg.get("y", 0.0f), in_step_arg.get("id", -1) };
}

bool _has_port_named(const Array &in_ports, const String &in_needle) {
	for (const Variant &port : in_ports) {
		if (String(Dictionary(port).get("name", String())).containsn(in_needle)) {
			return true;
		}
	}
	return false;
}

bool _has_parameter_with(const Dictionary &in_parameters, const String &in_needle) {
	for (const Variant &key : in_parameters.keys()) {
		if (String(in_parameters[key]).containsn(in_needle)) {
			return true;
		}
	}
	return false;
}

bool _shows(const Dictionary &in_step_arg, const String &in_needle) {
	return itos(int(in_step_arg.get("id", -1))) == in_needle ||
			GraphStepSearch::get_title(in_step_arg).containsn(in_needle) ||
			String(in_step_arg.get("kind", String())).containsn(in_needle) ||
			_has_port_named(in_step_arg.get("inputs", Array()), in_needle) ||
			_has_port_named(in_step_arg.get("outputs", Array()), in_needle) ||
			_has_parameter_with(in_step_arg.get("parameters", Dictionary()), in_needle);
}

} // namespace

String GraphStepSearch::get_title(const Dictionary &in_step_arg) {
	return String(in_step_arg.get("kind", String())).replace("_", " ").capitalize();
}

Vector<int> GraphStepSearch::find(const Array &in_steps, const String &in_text) {
	const String needle = in_text.strip_edges();
	Vector<Place> found;
	if (needle.is_empty()) {
		return Vector<int>();
	}
	for (const Variant &entry : in_steps) {
		const Dictionary step = entry;
		if (_shows(step, needle)) {
			found.push_back(_get_place(step));
		}
	}
	return _get_ids_in_reading_order(found);
}

Vector<int> GraphStepSearch::find_marked(const Array &in_steps, const HashSet<int> &in_marked) {
	Vector<Place> found;
	for (const Variant &entry : in_steps) {
		const Dictionary step = entry;
		if (in_marked.has(int(step.get("id", -1)))) {
			found.push_back(_get_place(step));
		}
	}
	return _get_ids_in_reading_order(found);
}

int GraphStepSearch::get_next(const Vector<int> &in_ids, int in_current, bool in_forward) {
	if (in_ids.is_empty()) {
		return -1;
	}
	const int at = in_ids.find(in_current);
	if (at < 0) {
		return in_forward ? in_ids[0] : in_ids[in_ids.size() - 1];
	}
	return in_ids[(at + (in_forward ? 1 : in_ids.size() - 1)) % in_ids.size()];
}
