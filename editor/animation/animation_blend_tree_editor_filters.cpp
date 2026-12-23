/**************************************************************************/
/*  animation_blend_tree_editor_filters.cpp                               */

#include "core/containers/hash_set.h"
#include "editor/animation/animation_blend_tree_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/ui/check_box.h"

namespace {

// The tracks of every animation, with the kinds that have no property.
struct BlendFilterTracks {
	HashSet<EntityPath> paths;
	HashMap<EntityPath, RBSet<String>> types;
};

String _get_blend_track_type_label(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_ANIMATION:
			return TTR("Anim Clips");
		case Animation::TYPE_AUDIO:
			return TTR("Audio Clips");
		case Animation::TYPE_METHOD:
			return TTR("Functions");
		default:
			return String();
	}
}

void _collect_blend_filter_tracks(const AnimationTree *in_tree, BlendFilterTracks &r_tracks) {
	for (const StringName &name : in_tree->get_sorted_animation_list()) {
		const Ref<Animation> animation = in_tree->get_animation(name);
		for (int i = 0; i < animation->get_track_count(); i++) {
			const EntityPath path = animation->track_get_path(i);
			r_tracks.paths.insert(path);
			const String type = _get_blend_track_type_label(animation->track_get_type(i));
			if (!type.is_empty()) {
				r_tracks.types[path].insert(type);
			}
		}
	}
}

// Lays track paths out as a tree of nodes and bones with a box per track.
struct BlendFilterTreeBuilder {
	Tree *tree = nullptr;
	const Entity *base = nullptr;
	Ref<AnimationNode> anode;
	Ref<Texture2D> bone_icon;
	bool read_only = false;
	HashMap<String, TreeItem *> rows;

	void add(const EntityPath &in_path, const RBSet<String> *in_types);
	TreeItem *add_folders(const EntityPath &in_path, String &r_accum);
	TreeItem *add_bones(TreeItem *in_item, const Skeleton3D *in_skeleton, int in_bone, String &r_accum);
	void make_label(TreeItem *in_item, const String &in_text) const;
	void make_toggle(TreeItem *in_item, const String &in_text, const EntityPath &in_path) const;
};

void BlendFilterTreeBuilder::add(const EntityPath &in_path, const RBSet<String> *in_types) {
	String accum;
	TreeItem *item = add_folders(in_path, accum);
	Entity *node = base->get_entity_or_null(accum);
	if (!node) {
		return; // The track points at nothing, so it cannot be edited.
	}

	if (in_path.get_subname_count() == 0) {
		if (item) {
			make_toggle(tree->create_item(item), BlendTreeRules::get_track_types_label(in_types), in_path);
		}
		return;
	}

	const String property = in_path.get_concatenated_subnames();
	const Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(node);
	const int bone = skeleton ? skeleton->find_bone(property) : -1;
	if (bone == -1) {
		make_toggle(tree->create_item(item), property, in_path);
		return;
	}
	TreeItem *leaf = add_bones(item, skeleton, bone, accum);
	make_toggle(leaf, property, in_path);
	leaf->set_icon(0, bone_icon);
}

TreeItem *BlendFilterTreeBuilder::add_folders(const EntityPath &in_path, String &r_accum) {
	TreeItem *item = nullptr;
	for (int i = 0; i < in_path.get_name_count(); i++) {
		const String name = in_path.get_name(i);
		r_accum += r_accum.is_empty() ? name : "/" + name;
		if (TreeItem **known = rows.getptr(r_accum)) {
			item = *known;
			continue;
		}
		item = tree->create_item(item ? item : tree->get_root());
		rows[r_accum] = item;
		make_label(item, name);
		if (Entity *node = base->get_entity_or_null(r_accum)) {
			item->set_icon(0, EditorNode::get_singleton()->get_object_icon(node));
		}
	}
	return item;
}

TreeItem *BlendFilterTreeBuilder::add_bones(TreeItem *in_item, const Skeleton3D *in_skeleton, int in_bone, String &r_accum) {
	LocalVector<String> chain; // Leaf first.
	for (int bone = in_bone; bone != -1; bone = in_skeleton->get_bone_parent(bone)) {
		chain.push_back(in_skeleton->get_bone_name(bone));
	}

	TreeItem *item = in_item;
	const int root = int(chain.size()) - 1;
	r_accum += ":";
	for (int i = root; i >= 0; i--) {
		r_accum += i == root ? chain[i] : "/" + chain[i];
		if (TreeItem **known = rows.getptr(r_accum)) {
			item = *known;
			continue;
		}
		item = tree->create_item(item);
		rows[r_accum] = item;
		make_label(item, chain[i]);
		item->set_icon(0, bone_icon);
	}
	return item;
}

void BlendFilterTreeBuilder::make_label(TreeItem *in_item, const String &in_text) const {
	in_item->set_text(0, in_text);
	in_item->set_selectable(0, false);
	in_item->set_editable(0, false);
}

// The cell mode goes first, because changing it clears the text and icon.
void BlendFilterTreeBuilder::make_toggle(TreeItem *in_item, const String &in_text, const EntityPath &in_path) const {
	in_item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	in_item->set_text(0, in_text);
	in_item->set_editable(0, !read_only);
	in_item->set_selectable(0, true);
	in_item->set_checked(0, anode->is_path_filtered(in_path));
	in_item->set_metadata(0, in_path);
}

String _get_blend_filter_action_name(BlendTreeRules::FilterAction in_action) {
	switch (in_action) {
		case BlendTreeRules::FilterAction::FILL:
			return TTR("Fill Selected Filter Children");
		case BlendTreeRules::FilterAction::INVERT:
			return TTR("Invert Filter Selection");
		case BlendTreeRules::FilterAction::CLEAR:
			return TTR("Clear Filter Selection");
	}
	return String();
}

} // namespace

void AnimationNodeBlendTreeEditor::_inspect_filters(const String &in_which) {
	filter_dialog->set_title(read_only ? TTR("Inspect Filtered Tracks:") : TTR("Edit Filtered Tracks:"));
	filter_enabled->set_disabled(read_only);

	const Ref<AnimationNode> anode = blend_tree->get_node(in_which);
	RETURN_IF(anode.is_null());

	_filter_edit = anode;
	if (_update_filters(anode)) {
		filter_dialog->popup_centered(Size2(500, 500) * EDSCALE);
	}
}

bool AnimationNodeBlendTreeEditor::_update_filters(const Ref<AnimationNode> &anode) {
	if (updating || _filter_edit != anode) {
		return false;
	}
	const AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return false;
	}
	const Entity *base = tree->get_entity(tree->get_root_node());
	if (!base) {
		EditorNode::get_singleton()->show_warning(TTR("Animation player has no valid root node path, so unable to retrieve track names."));
		return false;
	}

	updating = true;
	BlendFilterTracks tracks;
	_collect_blend_filter_tracks(tree, tracks);

	filter_enabled->set_pressed(anode->is_filter_enabled());
	filters->clear();
	filters->create_item();
	BlendFilterTreeBuilder builder{ filters, base, anode, get_editor_theme_icon(CACHED_NAME("Bone")), read_only, {} };
	for (const EntityPath &path : tracks.paths) {
		builder.add(path, tracks.types.getptr(String(path)));
	}
	updating = false;
	return true;
}

void AnimationNodeBlendTreeEditor::_commit_with_filter_refresh(EditorUndoRedoManager *in_undo_redo) {
	in_undo_redo->add_do_method(this, "_update_filters", _filter_edit);
	in_undo_redo->add_undo_method(this, "_update_filters", _filter_edit);
	in_undo_redo->commit_action();
}

void AnimationNodeBlendTreeEditor::_filter_toggled() {
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Toggle Filter On/Off"));
	undo_redo->add_do_method(_filter_edit.ptr(), "set_filter_enabled", filter_enabled->is_pressed());
	undo_redo->add_undo_method(_filter_edit.ptr(), "set_filter_enabled", _filter_edit->is_filter_enabled());
	_commit_with_filter_refresh(undo_redo);
	updating = false;
}

void AnimationNodeBlendTreeEditor::_filter_edited() {
	TreeItem *edited = filters->get_edited();
	RETURN_IF_NULL(edited);

	const EntityPath path = edited->get_metadata(0);
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Change Filter"));
	undo_redo->add_do_method(_filter_edit.ptr(), "set_filter_path", path, edited->is_checked(0));
	undo_redo->add_undo_method(_filter_edit.ptr(), "set_filter_path", path, _filter_edit->is_path_filtered(path));
	_commit_with_filter_refresh(undo_redo);
	updating = false;
}

void AnimationNodeBlendTreeEditor::_change_all_filters(int in_action) {
	const TreeItem *root = filters->get_root();
	if (!root) {
		return;
	}

	const BlendTreeRules::FilterAction action = BlendTreeRules::FilterAction(in_action);
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(_get_blend_filter_action_name(action));
	_change_filters_below(undo_redo, root, action, false);
	_commit_with_filter_refresh(undo_redo);
	updating = false;

	// The commit skipped its own refresh while `updating` was set.
	_update_filters(_filter_edit);
}

void AnimationNodeBlendTreeEditor::_change_filters_below(EditorUndoRedoManager *in_undo_redo, const TreeItem *in_item, BlendTreeRules::FilterAction in_action, bool in_parent_filtered) {
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		const EntityPath path = child->get_metadata(0);
		const bool filtered = _filter_edit->is_path_filtered(path);
		const bool value = BlendTreeRules::get_filter_value(in_action, filtered, in_parent_filtered);
		in_undo_redo->add_do_method(_filter_edit.ptr(), "set_filter_path", path, value);
		in_undo_redo->add_undo_method(_filter_edit.ptr(), "set_filter_path", path, filtered);
		_change_filters_below(in_undo_redo, child, in_action, value);
	}
}
