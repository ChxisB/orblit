/**************************************************************************/
/*  animation_insert_rules.h                                              */

#pragma once

#include "core/object/object.h"
#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"

// What a key insert or a new track needs to know, without the editor around it:
// which value types can be curves, when to ask, and which nodes a track can point to.
namespace AnimationInsertRules {

// Numbers, vectors, planes, quaternions and colours can be split into bezier tracks.
Vector<Variant::Type> get_bezier_value_types();
bool is_bezier_value_type(Variant::Type in_type);

// A new value track for these types interpolates between its keys. The others hold each key.
bool is_continuous_value_type(Variant::Type in_type);

// The track name suffixes of the bezier tracks for a value type. An empty suffix is the value itself.
// `out_valid` is false for a type that has no bezier form.
Vector<String> get_bezier_subindices(Variant::Type in_type, bool &out_valid);

// Reads one component of a value for a bezier track. The track either animates the whole
// property or one named part of it. Returns false when the track belongs to another property.
bool get_bezier_component(const String &in_track_path, const String &in_property_path, const Variant &in_value, Variant &out_component);

// One key that waits in the insert queue.
struct InsertCandidate {
	Animation::TrackType type = Animation::TYPE_VALUE;
	Variant::Type value_type = Variant::NIL;
	// The key goes to a track that does not exist yet.
	bool creates_track = false;
	// Names the target in the confirmation text.
	String query;
};

struct InsertSummary {
	int new_track_count = 0;
	String last_new_track_query;
	// Every key could go to bezier tracks instead.
	bool all_bezier = true;
	bool any_resettable = false;
};

InsertSummary summarize_inserts(const Vector<InsertCandidate> &in_candidates);

// The confirmation dialog is skipped when Shift is held. The editor setting turns that around.
bool needs_insert_confirmation(bool in_shift_held, bool in_confirm_setting, int in_new_track_count);

String get_insert_dialog_text(const InsertSummary &in_summary, bool in_confirm_setting);

// A method key that calls `in_method` with default arguments: the given defaults, and a
// default value of the declared type for the rest.
Dictionary make_method_key(const MethodInfo &in_method);

// The node that the search box of the node picker selects. It is the first match whose name starts with the
// filter, or else the first match. Returns -1 when nothing matched.
int pick_search_result(const Vector<String> &in_names, const String &in_filter);

// The nodes a new track of a type can point to.
struct TrackTarget {
	// Class names. Empty means any node.
	Vector<StringName> classes;
	String pick_title;
	// Shown when the picked node is none of `classes`.
	String wrong_node_warning;
};

TrackTarget get_track_target(Animation::TrackType in_type);
bool is_track_target_node(const TrackTarget &in_target, const Object &in_node);

} //namespace AnimationInsertRules
