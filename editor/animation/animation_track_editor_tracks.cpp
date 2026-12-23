/**************************************************************************/
/*  animation_track_editor_tracks.cpp                                     */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_rules.h"
#include "editor/editor_node.h"
#include "editor/scene/stage_editor.h"
#include "scene/animation/animation_player.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"

// The track rows and the group headers above them, in the order they are shown.
struct AnimationTrackEditor::TrackGroups {
	RBMap<String, VBoxContainer *> by_path;
	LocalVector<VBoxContainer *> in_order;
};

namespace {

struct GroupNameLess {
	bool operator()(const VBoxContainer *in_lhs, const VBoxContainer *in_rhs) const {
		const AnimationTrackEditGroup *lhs = Object::cast_to<AnimationTrackEditGroup>(in_lhs->get_child(0));
		const AnimationTrackEditGroup *rhs = Object::cast_to<AnimationTrackEditGroup>(in_rhs->get_child(0));
		return lhs->get_node_name() < rhs->get_node_name();
	}
};

// Sorts by the property name, or by the last node name when the track has no property.
struct TrackLeafLess {
	static String get_leaf(const AnimationTrackEdit *in_edit) {
		const EntityPath path = in_edit->get_path();
		return String(path.slice(-path.get_subname_count() - 1));
	}

	bool operator()(const AnimationTrackEdit *in_lhs, const AnimationTrackEdit *in_rhs) const {
		return get_leaf(in_lhs) < get_leaf(in_rhs);
	}
};

// The first plugin that offers an editor for the track wins.
template <typename Factory>
AnimationTrackEdit *make_edit_with_plugins(const Vector<Ref<AnimationTrackEditPlugin>> &in_plugins, Factory in_factory) {
	for (const Ref<AnimationTrackEditPlugin> &plugin : in_plugins) {
		AnimationTrackEdit *edit = in_factory(plugin.ptr());
		if (edit) {
			return edit;
		}
	}
	return nullptr;
}

} //namespace

bool AnimationTrackEditor::_is_animation_file_read_only() const {
	const String path = animation->get_path();
	if (path.is_resource_file()) {
		return FileAccess::exists(path + ".import");
	}

	const int sub_resource = path.find("::");
	if (sub_resource == -1) {
		return false;
	}
	const String base = path.substr(0, sub_resource);
	if (ResourceLoader::get_resource_type(base) != "Prefab") {
		return FileAccess::exists(base + ".import");
	}
	// An animation inside a prefab can only be changed from the prefab's own scene.
	const Entity *edited_root = get_stage()->get_edited_scene_root();
	return !edited_root || edited_root->get_scene_file_path() != base;
}

bool AnimationTrackEditor::_is_track_listed(int in_track) const {
	const EntityPath path = animation->track_get_path(in_track);
	if (selected_filter->is_pressed() && root) {
		Entity *node = root->get_entity_or_null(path);
		if (!node || !EditorNode::get_singleton()->get_editor_selection()->is_selected(node)) {
			return false;
		}
	}

	const String filter_text = timeline->filter_track->get_text();
	return filter_text.is_empty() || String(path).containsn(filter_text);
}

AnimationTrackEdit *AnimationTrackEditor::_create_value_track_edit(int in_track) {
	const EntityPath path = animation->track_get_path(in_track);
	if (!root || !root->has_entity_and_resource(path)) {
		return nullptr;
	}

	Ref<Resource> resource;
	Vector<StringName> leftover_path;
	Entity *node = root->get_entity_and_resource(path, resource, leftover_path, true);
	EntityPath base_path;
	PropertyInfo info = _find_hint_for_track(in_track, base_path);

	Object *owner = resource.is_valid() ? static_cast<Object *>(resource.ptr()) : static_cast<Object *>(node);
	if (!owner || leftover_path.is_empty()) {
		return nullptr;
	}
	if (info.name.is_empty()) {
		info.name = leftover_path[leftover_path.size() - 1];
	}

	return make_edit_with_plugins(track_edit_plugins, [&](AnimationTrackEditPlugin *in_plugin) {
		return in_plugin->create_value_track_edit(owner, info.type, info.name, info.hint, info.hint_string, info.usage);
	});
}

AnimationTrackEdit *AnimationTrackEditor::_create_track_edit(int in_track) {
	AnimationTrackEdit *track_edit = nullptr;
	switch (animation->track_get_type(in_track)) {
		case Animation::TYPE_VALUE:
			track_edit = _create_value_track_edit(in_track);
			break;
		case Animation::TYPE_AUDIO:
			track_edit = make_edit_with_plugins(track_edit_plugins, [](AnimationTrackEditPlugin *in_plugin) {
				return in_plugin->create_audio_track_edit();
			});
			break;
		case Animation::TYPE_ANIMATION: {
			Entity *node = root ? root->get_entity_or_null(animation->track_get_path(in_track)) : nullptr;
			if (Object::cast_to<AnimationPlayer>(node)) {
				track_edit = make_edit_with_plugins(track_edit_plugins, [node](AnimationTrackEditPlugin *in_plugin) {
					return in_plugin->create_animation_track_edit(node);
				});
			}
		} break;
		default:
			break;
	}

	// No plugin took the track, so it gets the plain row.
	return track_edit ? track_edit : heap_new(AnimationTrackEdit);
}

AnimationTrackEditGroup *AnimationTrackEditor::_create_track_group(const String &in_base_path, int in_track) {
	Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("Entity"));
	String title = in_base_path;
	String tooltip;
	if (Entity *node = root ? root->get_entity_or_null(in_base_path) : nullptr) {
		icon = EditorNode::get_singleton()->get_object_icon(node);
		title = node->get_name();
		tooltip = String(root->get_path_to(node));
	}

	AnimationTrackEditGroup *group = heap_new(AnimationTrackEditGroup);
	group->set_type_and_name(icon, title, animation->track_get_path(in_track));
	group->set_root(root);
	group->set_tooltip_text(tooltip);
	group->set_timeline(timeline);
	group->set_editor(this);
	groups.push_back(group);
	return group;
}

bool AnimationTrackEditor::_add_to_track_group(TrackGroups &in_groups, AnimationTrackEdit *in_track_edit, int in_track) {
	const String base_path = AnimationTrackRules::get_track_group_path(animation->track_get_path(in_track));
	if (!in_groups.by_path.has(base_path)) {
		VBoxContainer *rows = heap_new(VBoxContainer);
		rows->add_theme_constant_override("separation", 0);
		rows->add_child(_create_track_group(base_path, in_track));
		in_groups.by_path[base_path] = rows;
		in_groups.in_order.push_back(rows);
	}

	VBoxContainer *rows = in_groups.by_path[base_path];
	in_track_edit->set_in_group(true);
	rows->add_child(in_track_edit);

	AnimationTrackEditGroup *header = Object::cast_to<AnimationTrackEditGroup>(rows->get_child(0));
	RETURN_VALUE_IF_NULL_MSG(header, false, "The first child of this group's VBoxContainer isn't an AnimationTrackEditGroup. Collapsing this animation group may not work.");
	header->track_edits.push_back(in_track_edit);
	return true;
}

void AnimationTrackEditor::_connect_track_edit(AnimationTrackEdit *in_track_edit, int in_track) {
	struct Link {
		const char *signal;
		Callable target;
		uint32_t flags;
	};
	// The order is the order in which the editor hears about a row's actions.
	const Link links[] = {
		{ "timeline_changed", member_callable(this, &AnimationTrackEditor::_timeline_changed), 0 },
		{ "remove_request", member_callable(this, &AnimationTrackEditor::_track_remove_request), CONNECT_DEFERRED },
		{ "dropped", member_callable(this, &AnimationTrackEditor::_dropped_track), CONNECT_DEFERRED },
		{ "insert_key", member_callable(this, &AnimationTrackEditor::_insert_key_from_track).bind(in_track), CONNECT_DEFERRED },
		{ "select_key", member_callable(this, &AnimationTrackEditor::_key_selected).bind(in_track), CONNECT_DEFERRED },
		{ "deselect_key", member_callable(this, &AnimationTrackEditor::_key_deselected).bind(in_track), CONNECT_DEFERRED },
		{ "move_selection_begin", member_callable(this, &AnimationTrackEditor::_move_selection_begin), 0 },
		{ "move_selection", member_callable(this, &AnimationTrackEditor::_move_selection), 0 },
		{ "move_selection_commit", member_callable(this, &AnimationTrackEditor::_move_selection_commit), 0 },
		{ "move_selection_cancel", member_callable(this, &AnimationTrackEditor::_move_selection_cancel), 0 },
		{ "duplicate_request", member_callable(this, &AnimationTrackEditor::_anim_duplicate_keys).bind(in_track), CONNECT_DEFERRED },
		{ "cut_request", member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_CUT_KEYS), CONNECT_DEFERRED },
		{ "copy_request", member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_COPY_KEYS), CONNECT_DEFERRED },
		{ "paste_request", member_callable(this, &AnimationTrackEditor::_anim_paste_keys).bind(in_track), CONNECT_DEFERRED },
		{ "create_reset_request", member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_ADD_RESET_KEY), CONNECT_DEFERRED },
		{ "delete_request", member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_DELETE_SELECTION), CONNECT_DEFERRED },
	};
	for (const Link &link : links) {
		in_track_edit->connect(link.signal, link.target, link.flags);
	}
}

void AnimationTrackEditor::_place_track_rows(TrackGroups &in_groups) {
	const bool sorted = alphabetic_sorting->is_pressed();
	if (!is_grouping_tracks()) {
		if (sorted) {
			track_edits.sort_custom<TrackLeafLess>();
		}
		for (AnimationTrackEdit *track_edit : track_edits) {
			track_vbox->add_child(track_edit);
		}
		return;
	}

	if (sorted) {
		in_groups.in_order.sort_custom<GroupNameLess>();
	}
	for (VBoxContainer *rows : in_groups.in_order) {
		track_vbox->add_child(rows);

		const AnimationTrackEditGroup *header = Object::cast_to<AnimationTrackEditGroup>(rows->get_child(0));
		if (!header) {
			continue;
		}
		const bool folded = animation->editor_is_group_folded(header->node_name);
		for (AnimationTrackEdit *track_edit : header->track_edits) {
			track_edit->set_visible(!folded);
		}
	}
}

void AnimationTrackEditor::_update_tracks() {
	const int selected = _get_track_selected();

	while (track_vbox->get_child_count()) {
		heap_delete(track_vbox->get_child(0));
	}
	timeline->set_track_edit(nullptr);
	track_edits.clear();
	groups.clear();

	if (animation.is_null()) {
		return;
	}

	const bool file_read_only = _is_animation_file_read_only();
	const bool use_grouping = is_grouping_tracks();
	TrackGroups track_groups;
	AnimationTrackEdit *selected_edit = nullptr;

	for (int i = 0; i < animation->get_track_count(); i++) {
		if (!_is_track_listed(i)) {
			continue;
		}

		AnimationTrackEdit *track_edit = _create_track_edit(i);
		track_edits.push_back(track_edit);
		if (!use_grouping) {
			track_edit->set_in_group(false);
		} else if (!_add_to_track_group(track_groups, track_edit, i)) {
			return;
		}

		track_edit->set_timeline(timeline);
		track_edit->set_root(root);
		track_edit->set_animation_and_track(animation, i, file_read_only);
		track_edit->set_play_position(timeline->get_play_position());
		track_edit->set_editor(this);
		if (selected == i) {
			selected_edit = track_edit;
		}
		_connect_track_edit(track_edit, i);
	}

	_place_track_rows(track_groups);
	if (selected_edit) {
		selected_edit->grab_focus();
	}
}
