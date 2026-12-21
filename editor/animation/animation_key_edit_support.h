/**************************************************************************/
/*  animation_key_edit_support.h                                          */

#pragma once

#include "core/object/object.h"
#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"

#include <functional>

class EditorUndoRedoManager;
class Entity;

// Logic shared by the single-key and multi-key inspector proxies. It reads and
// writes the properties a key shows in the inspector and holds no editor state.
namespace AnimationKeyEditSupport {

enum class ReadResult {
	FOUND,
	NOT_FOUND,
	// The key holds malformed data. A caller that walks several keys stops here.
	ABORT,
};

// Reads the inspector property `property` of one key into `out`.
ReadResult read_property(const Animation &in_anim, int in_track, int in_key, const String &property, Variant &out);

// Describes a property that maps to one setter call on the animation.
struct SimpleSetter {
	Animation::TrackType track_type;
	const char *property;
	const char *setter;
	// Changing the key must also refresh the animation player's key panel.
	bool refreshes_player;
	// An entity path value is stored relative to the edited node.
	bool rebases_entity_path;
};

// Finds the setter for `property` on a track of `in_type`. Blend shape tracks use the value track entries.
const SimpleSetter *find_simple_setter(Animation::TrackType in_type, const String &property);

bool is_transform_property(const String &property);

enum class ActionTitle {
	TRANSITION,
	KEYFRAME_VALUE,
	CALL,
};

// Titles carry their translation keys, so the single and multi forms are separate literals.
String get_action_title(ActionTitle in_title, bool in_multi);
String get_transform_action_title(Animation::TrackType in_type, bool in_multi);

struct MethodKeyEdit {
	Dictionary next;
	// Successive edits of the same argument value merge into one undo step.
	bool mergeable = false;
	// The set of arguments changed, so the inspector has to rebuild its rows.
	bool rebuild_inspector = false;
};

// Applies one method key property ("name", "arg_count", "args/N/type" or "args/N/value").
// `in_rebase_path` is called on an argument value that holds an entity path.
// Returns false for an argument index out of range.
bool edit_method_key(const Dictionary &in_old, const String &property, const Variant &in_value, const std::function<void(Variant &)> &in_rebase_path, MethodKeyEdit &out);

// Adds the inspector rows of a method key: name, argument count, then a type and a value per argument.
void append_method_properties(List<PropertyInfo> *out_list, const Dictionary &in_key);

// Adds the "value" row of a value track key. A hint on the track wins over what the sample implies.
void append_value_property(List<PropertyInfo> *out_list, const PropertyInfo &in_hint, const Variant &in_sample);

struct KeyRef {
	Animation *animation = nullptr;
	int track = -1;
	int key = -1;
};

struct SetterChange {
	KeyRef target;
	StringName setter;
	Variant next;
	Variant previous;
};

// Queues the do and undo calls that set one key property through its animation setter.
void queue_setter_change(EditorUndoRedoManager *in_undo_redo, const SetterChange &in_change);

// Queues the calls that change the handle mode of a bezier key. Undo also restores both handles.
// The mode goes through the track editor, which recomputes the handles.
void queue_handle_mode_change(EditorUndoRedoManager *in_undo_redo, Object *in_track_editor, const KeyRef &in_target, const Variant &in_mode);

// Lists the animations of the player at the track path, ending with the "[stop]" entry, as an enum hint.
String get_player_animation_hint(const Entity *in_root, const Animation &in_anim, int in_track);

} //namespace AnimationKeyEditSupport
