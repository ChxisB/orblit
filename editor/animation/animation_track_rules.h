/**************************************************************************/
/*  animation_track_rules.h                                               */

#pragma once

#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"

// Small rules the track rows share: what a track type can do and how a key reads as text.
namespace AnimationTrackRules {

// Value, blend shape and transform tracks interpolate between keys. The other types fire at their key.
bool has_interpolation(Animation::TrackType in_type);

// The menu lists makima next to cubic, but the enum cannot be reordered without breaking saved files.
// These two map between the order of the menu and the enum.
int get_interpolation_menu_index(Animation::InterpolationType in_type);
Animation::InterpolationType get_interpolation_for_menu_index(int in_index);

// "name(arg, arg)" for a method key. A missing method or argument list reads as empty.
String format_method_call(const Dictionary &in_key);

// A key on these tracks can be copied to the RESET animation. Method, audio and animation tracks cannot.
bool is_resettable(Animation::TrackType in_type);

// The word the track copy dialog adds after a track name. Value tracks have none.
String get_copy_dialog_type_label(Animation::TrackType in_type);

// The node part of a track path, without the property: the key a track group is named by.
String get_track_group_path(const EntityPath &in_path);

// A translated name for a bezier handle mode. A mode from a newer file reads as its number.
String get_handle_mode_label(int in_mode);

// The file name, resource name or class of an audio stream, or "null" without one.
String get_stream_label(const Ref<Resource> &in_stream);

} //namespace AnimationTrackRules
