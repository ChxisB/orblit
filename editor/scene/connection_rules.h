/**************************************************************************/
/*  connection_rules.h                                                    */

#pragma once

#include "core/object/method_info.h"
#include "editor/scene/signal_connection_data.h"

class Entity;

// The decisions behind the signal connection editor. None of them needs a widget.
namespace connection_rules {

// Fills a project naming pattern such as "_on_{node_name}_{signal_name}".
[[nodiscard]] String callback_name(const String &in_node_name, const String &in_signal_name, const String &in_pattern);

// The method a user typed. Anything from the first parenthesis on is a signature.
[[nodiscard]] String method_name_in(const String &in_field_text);

// Formats "name(arg: Type, ...)" and optionally appends each "arg: Type" on its own.
[[nodiscard]] String signature(const MethodInfo &in_method, PackedStringArray *out_arguments = nullptr);

struct DeliveredArgument {
	Variant::Type type = Variant::NIL;
	StringName class_name;
};

// What a connected method is called with: the signal arguments that are kept, then the binds.
[[nodiscard]] Vector<DeliveredArgument> delivered_arguments(const MethodInfo &in_signal, int in_unbinds, const Vector<Variant> &in_binds);

struct MethodFilter {
	String search;
	bool match_arguments = false;
	Vector<DeliveredArgument> delivered;

	[[nodiscard]] bool accepts(const MethodInfo &in_method) const;
	[[nodiscard]] List<MethodInfo> apply(const List<MethodInfo> &in_methods) const;
};

// The row text of one connection below its signal.
[[nodiscard]] String connection_label(const String &in_target_path, const SignalConnectionData &in_connection);

// The script global name or native class that declares a signal of an object.
[[nodiscard]] String declaring_class_name(const Object &in_source, const StringName &in_signal);

// The first node with a script among those the edited scene owns.
[[nodiscard]] Entity *first_scripted_node(Entity *in_scene_root);

} // namespace connection_rules
