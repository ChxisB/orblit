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
	bool operator()(const Place &p_a, const Place &p_b) const {
		if (p_a.x != p_b.x) {
			return p_a.x < p_b.x;
		}
		if (p_a.y != p_b.y) {
			return p_a.y < p_b.y;
		}
		return p_a.id < p_b.id;
	}
};

Vector<int> _get_ids_in_reading_order(Vector<Place> p_places) {
	p_places.sort_custom<ReadingOrder>();
	Vector<int> ids;
	for (const Place &place : p_places) {
		ids.push_back(place.id);
	}
	return ids;
}

Place _get_place(const Dictionary &p_step) {
	return Place{ p_step.get("x", 0.0f), p_step.get("y", 0.0f), p_step.get("id", -1) };
}

bool _has_port_named(const Array &p_ports, const String &p_needle) {
	for (const Variant &port : p_ports) {
		if (String(Dictionary(port).get("name", String())).containsn(p_needle)) {
			return true;
		}
	}
	return false;
}

bool _has_parameter_with(const Dictionary &p_parameters, const String &p_needle) {
	for (const Variant &key : p_parameters.keys()) {
		if (String(p_parameters[key]).containsn(p_needle)) {
			return true;
		}
	}
	return false;
}

bool _shows(const Dictionary &p_step, const String &p_needle) {
	return itos(int(p_step.get("id", -1))) == p_needle ||
			GraphStepSearch::get_title(p_step).containsn(p_needle) ||
			String(p_step.get("kind", String())).containsn(p_needle) ||
			_has_port_named(p_step.get("inputs", Array()), p_needle) ||
			_has_port_named(p_step.get("outputs", Array()), p_needle) ||
			_has_parameter_with(p_step.get("parameters", Dictionary()), p_needle);
}

} // namespace

String GraphStepSearch::get_title(const Dictionary &p_step) {
	return String(p_step.get("kind", String())).replace("_", " ").capitalize();
}

Vector<int> GraphStepSearch::find(const Array &p_steps, const String &p_text) {
	const String needle = p_text.strip_edges();
	Vector<Place> found;
	if (needle.is_empty()) {
		return Vector<int>();
	}
	for (const Variant &entry : p_steps) {
		const Dictionary step = entry;
		if (_shows(step, needle)) {
			found.push_back(_get_place(step));
		}
	}
	return _get_ids_in_reading_order(found);
}

Vector<int> GraphStepSearch::find_marked(const Array &p_steps, const HashSet<int> &p_marked) {
	Vector<Place> found;
	for (const Variant &entry : p_steps) {
		const Dictionary step = entry;
		if (p_marked.has(int(step.get("id", -1)))) {
			found.push_back(_get_place(step));
		}
	}
	return _get_ids_in_reading_order(found);
}

int GraphStepSearch::get_next(const Vector<int> &p_ids, int p_current, bool p_forward) {
	if (p_ids.is_empty()) {
		return -1;
	}
	const int at = p_ids.find(p_current);
	if (at < 0) {
		return p_forward ? p_ids[0] : p_ids[p_ids.size() - 1];
	}
	return p_ids[(at + (p_forward ? 1 : p_ids.size() - 1)) % p_ids.size()];
}
