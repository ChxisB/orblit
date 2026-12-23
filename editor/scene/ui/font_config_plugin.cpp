/**************************************************************************/
/*  font_config_plugin.cpp                                                */

#include "font_config_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/margin_container.h"

/*************************************************************************/
/*  EditorPropertyFontMetaObject                                         */
/*************************************************************************/

bool EditorPropertyFontMetaObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		String key = name.get_slicec('/', 1);
		dict[key] = in_value;
		return true;
	}

	return false;
}

bool EditorPropertyFontMetaObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		String key = name.get_slicec('/', 1);
		out_ret = dict[key];
		return true;
	}

	return false;
}

void EditorPropertyFontMetaObject::set_dict(const Dictionary &in_dict_arg) {
	dict = in_dict_arg;
}

Dictionary EditorPropertyFontMetaObject::get_dict() {
	return dict;
}

/*************************************************************************/
/*  EditorPropertyFontOTObject                                           */
/*************************************************************************/

bool EditorPropertyFontOTObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		int key = name.get_slicec('/', 1).to_int();
		dict[key] = in_value;
		return true;
	}

	return false;
}

bool EditorPropertyFontOTObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		int key = name.get_slicec('/', 1).to_int();
		out_ret = dict[key];
		return true;
	}

	return false;
}

void EditorPropertyFontOTObject::set_dict(const Dictionary &in_dict_arg) {
	dict = in_dict_arg;
}

Dictionary EditorPropertyFontOTObject::get_dict() {
	return dict;
}

void EditorPropertyFontOTObject::set_defaults(const Dictionary &in_dict_arg) {
	defaults_dict = in_dict_arg;
}

Dictionary EditorPropertyFontOTObject::get_defaults() {
	return defaults_dict;
}

bool EditorPropertyFontOTObject::_property_can_revert(const StringName &in_name_arg) const {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		int key = name.get_slicec('/', 1).to_int();
		return defaults_dict.has(key) && dict.has(key);
	}
	return false;
}

bool EditorPropertyFontOTObject::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	String name = in_name_arg;

	if (name.begins_with("keys")) {
		int key = name.get_slicec('/', 1).to_int();
		if (defaults_dict.has(key)) {
			Vector3i range = defaults_dict[key];
			out_property = range.z;
			return true;
		}
	}
	return false;
}

/*************************************************************************/
/* EditorPropertyFontMetaOverride                                        */
/*************************************************************************/

void EditorPropertyFontMetaOverride::_property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	if (in_property.begins_with("keys")) {
		Dictionary dict = object->get_dict();
		String key = in_property.get_slicec('/', 1);
		dict[key] = (bool)in_value;

		emit_changed(get_edited_property(), dict, "", true);

		dict = dict.duplicate(); // Duplicate, so undo/redo works better.
		object->set_dict(dict);
	}
}

void EditorPropertyFontMetaOverride::_remove(Object *in_button, const String &in_key) {
	Dictionary dict = object->get_dict();

	dict.erase(in_key);

	emit_changed(get_edited_property(), dict, "", false);

	dict = dict.duplicate(); // Duplicate, so undo/redo works better.
	object->set_dict(dict);
	update_property();
}

void EditorPropertyFontMetaOverride::_add_menu() {
	if (script_editor) {
		Size2 size = get_size();
		menu->set_position(get_screen_position() + Size2(0, size.height * get_global_transform().get_scale().y));
		menu->reset_size();
		menu->popup();
	} else {
		locale_select->popup_locale_dialog();
	}
}

void EditorPropertyFontMetaOverride::_add_script(int in_option) {
	Dictionary dict = object->get_dict();

	dict[script_codes[in_option]] = true;

	emit_changed(get_edited_property(), dict, "", false);

	dict = dict.duplicate(); // Duplicate, so undo/redo works better.
	object->set_dict(dict);
	update_property();
}

void EditorPropertyFontMetaOverride::_add_lang(const String &in_locale) {
	Dictionary dict = object->get_dict();

	dict[in_locale] = true;

	emit_changed(get_edited_property(), dict, "", false);

	dict = dict.duplicate(); // Duplicate, so undo/redo works better.
	object->set_dict(dict);
	update_property();
}

void EditorPropertyFontMetaOverride::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyFontMetaOverride::update_property() {
	Variant updated_val = get_edited_property_value();

	Dictionary dict = updated_val;

	edit->set_text(vformat(TTR("Overrides (%d)"), dict.size()));

	bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	if (edit->is_pressed() != unfolded) {
		edit->set_pressed(unfolded);
	}

	if (unfolded) {
		updating = true;

		if (!container) {
			container = heap_new(MarginContainer);
			container->set_theme_type_variation("MarginContainer4px");
			add_child(container);
			set_bottom_editor(container);

			VBoxContainer *vbox = heap_new(VBoxContainer);
			vbox->set_v_size_flags(SIZE_EXPAND_FILL);
			container->add_child(vbox);

			property_vbox = heap_new(VBoxContainer);
			property_vbox->set_h_size_flags(SIZE_EXPAND_FILL);
			vbox->add_child(property_vbox);

			paginator = heap_new(EditorPaginator);
			paginator->connect("page_changed", member_callable(this, &EditorPropertyFontMetaOverride::_page_changed));
			vbox->add_child(paginator);
		} else {
			// Queue children for deletion, deleting immediately might cause errors.
			for (int i = property_vbox->get_child_count() - 1; i >= 0; i--) {
				property_vbox->get_child(i)->queue_destroy();
			}
		}

		int size = dict.size();

		int max_page = MAX(0, size - 1) / page_length;
		page_index = MIN(page_index, max_page);

		paginator->update(page_index, max_page);
		paginator->set_visible(max_page > 0);

		int offset = page_index * page_length;

		int amount = MIN(size - offset, page_length);

		dict = dict.duplicate();
		object->set_dict(dict);

		for (int i = 0; i < amount; i++) {
			String name = dict.get_key_at_index(i);
			EditorProperty *prop = heap_new(EditorPropertyCheck);
			prop->set_object_and_property(object.ptr(), "keys/" + name);

			if (script_editor) {
				prop->set_label(TranslationSystem::get_singleton()->get_script_name(name));
			} else {
				prop->set_label(TranslationSystem::get_singleton()->get_locale_name(name));
			}
			prop->set_tooltip_text(name);
			prop->set_selectable(false);

			prop->connect("property_changed", member_callable(this, &EditorPropertyFontMetaOverride::_property_changed));
			prop->connect("object_id_selected", member_callable(this, &EditorPropertyFontMetaOverride::_object_id_selected));

			HBoxContainer *hbox = heap_new(HBoxContainer);
			property_vbox->add_child(hbox);
			hbox->add_child(prop);
			prop->set_h_size_flags(SIZE_EXPAND_FILL);
			Button *remove = heap_new(Button);
			remove->set_accessibility_name(TTRC("Remove"));
			remove->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
			hbox->add_child(remove);
			remove->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFontMetaOverride::_remove).bind(remove, name));

			prop->update_property();
		}

		EditorInspectorActionButton *button_add;
		if (script_editor) {
			// This property editor is currently only used inside the font import settings dialog.
			// Usually, the dialog needs to be closed in order to change the editor's language.
			// So we can ignore the auto-translation here.

			// TRANSLATORS: Script refers to a writing system.
			button_add = heap_new(EditorInspectorActionButton(TTR("Add Script", "Locale"), CACHED_NAME("Add")));
			button_add->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		} else {
			button_add = heap_new(EditorInspectorActionButton(TTRC("Add Locale"), CACHED_NAME("Add")));
		}
		button_add->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFontMetaOverride::_add_menu));
		property_vbox->add_child(button_add);

		updating = false;
	} else {
		if (container) {
			set_bottom_editor(nullptr);
			heap_delete(container);
			container = nullptr;
		}
	}
}

void EditorPropertyFontMetaOverride::_edit_pressed() {
	Variant prop_val = get_edited_property_value();
	if (prop_val.get_type() == Variant::NIL) {
		Callable::CallError ce;
		Variant::construct(Variant::DICTIONARY, prop_val, nullptr, 0, ce);
		get_edited_object()->set(get_edited_property(), prop_val);
	}

	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyFontMetaOverride::_page_changed(int in_page) {
	if (updating) {
		return;
	}
	page_index = in_page;
	update_property();
}

EditorPropertyFontMetaOverride::EditorPropertyFontMetaOverride(bool in_script) {
	script_editor = in_script;

	object.instantiate();
	page_length = int(GET_EDITOR_SETTING("interface/inspector/max_array_dictionary_items_per_page"));

	edit = heap_new(Button);
	edit->set_accessibility_name(TTRC("Edit"));
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit->set_clip_text(true);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFontMetaOverride::_edit_pressed));
	edit->set_toggle_mode(true);
	add_child(edit);
	add_focusable(edit);

	menu = heap_new(PopupMenu);
	if (script_editor) {
		script_codes = TranslationSystem::get_singleton()->get_all_scripts();
		for (int i = 0; i < script_codes.size(); i++) {
			menu->add_item(TranslationSystem::get_singleton()->get_script_name(script_codes[i]) + " (" + script_codes[i] + ")", i);
		}
	}
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyFontMetaOverride::_add_script));

	locale_select = heap_new(EditorLocaleDialog);
	locale_select->connect("locale_selected", member_callable(this, &EditorPropertyFontMetaOverride::_add_lang));
	add_child(locale_select);
}

/*************************************************************************/
/* EditorPropertyOTVariation                                             */
/*************************************************************************/

void EditorPropertyOTVariation::_property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	if (in_property.begins_with("keys")) {
		Dictionary dict = object->get_dict();
		int key = in_property.get_slicec('/', 1).to_int();
		dict[key] = (int)in_value;

		emit_changed(get_edited_property(), dict, "", true);

		dict = dict.duplicate(); // Duplicate, so undo/redo works better.
		object->set_dict(dict);
	}
}

void EditorPropertyOTVariation::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyOTVariation::update_property() {
	Variant updated_val = get_edited_property_value();

	Dictionary dict = updated_val;

	Ref<Font> fd;
	if (Object::cast_to<Font>(get_edited_object()) != nullptr) {
		fd = get_edited_object();
	} else if (Object::cast_to<DynamicFontImportSettingsData>(get_edited_object()) != nullptr) {
		Ref<DynamicFontImportSettingsData> imp = Object::cast_to<DynamicFontImportSettingsData>(get_edited_object());
		fd = imp->get_font();
	}

	Dictionary supported = (fd.is_valid()) ? fd->get_supported_variation_list() : Dictionary();

	for (const KeyValue<Variant, Variant> &kv : supported) {
		const int &name_tag = kv.key;
		const Vector3i &range = kv.value;
		if ((dict.has(name_tag) && dict[name_tag].get_type() == Variant::NIL) || !dict.has(name_tag)) {
			dict[name_tag] = range.z;
		}
	}

	edit->set_text(vformat(TTR("Variation Coordinates (%d)"), supported.size()));

	bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	if (edit->is_pressed() != unfolded) {
		edit->set_pressed(unfolded);
	}

	if (unfolded) {
		updating = true;

		if (!container) {
			container = heap_new(MarginContainer);
			container->set_theme_type_variation("MarginContainer4px");
			add_child(container);
			set_bottom_editor(container);

			VBoxContainer *vbox = heap_new(VBoxContainer);
			vbox->set_v_size_flags(SIZE_EXPAND_FILL);
			container->add_child(vbox);

			property_vbox = heap_new(VBoxContainer);
			property_vbox->set_h_size_flags(SIZE_EXPAND_FILL);
			vbox->add_child(property_vbox);

			paginator = heap_new(EditorPaginator);
			paginator->connect("page_changed", member_callable(this, &EditorPropertyOTVariation::_page_changed));
			vbox->add_child(paginator);
		} else {
			// Queue children for deletion, deleting immediately might cause errors.
			for (int i = property_vbox->get_child_count() - 1; i >= 0; i--) {
				property_vbox->get_child(i)->queue_destroy();
			}
		}

		int size = supported.size();

		int max_page = MAX(0, size - 1) / page_length;
		page_index = MIN(page_index, max_page);

		paginator->update(page_index, max_page);
		paginator->set_visible(max_page > 0);

		int offset = page_index * page_length;

		int amount = MIN(size - offset, page_length);

		dict = dict.duplicate();
		object->set_dict(dict);
		object->set_defaults(supported);

		for (int i = 0; i < amount; i++) {
			int name_tag = supported.get_key_at_index(i);
			Vector3i range = supported.get_value_at_index(i);

			EditorPropertyInteger *prop = heap_new(EditorPropertyInteger);
			EditorPropertyRangeHint hint;
			hint.min = range.x;
			hint.max = range.y;
			hint.or_greater = false;
			hint.or_less = false;
			prop->setup(hint);
			prop->set_object_and_property(object.ptr(), "keys/" + itos(name_tag));

			String name = TS->tag_to_name(name_tag);
			String name_cap;
			{
				String aux = name.replace_char('_', ' ').strip_edges();
				for (int j = 0; j < aux.get_slice_count(" "); j++) {
					String slice = aux.get_slicec(' ', j);
					if (slice.length() > 0) {
						slice[0] = String::char_uppercase(slice[0]);
						if (i > 0) {
							name_cap += " ";
						}
						name_cap += slice;
					}
				}
			}
			prop->set_label(name_cap);
			prop->set_tooltip_text(name);
			prop->set_selectable(false);

			prop->connect("property_changed", member_callable(this, &EditorPropertyOTVariation::_property_changed));
			prop->connect("object_id_selected", member_callable(this, &EditorPropertyOTVariation::_object_id_selected));

			property_vbox->add_child(prop);

			prop->update_property();
		}

		updating = false;
	} else {
		if (container) {
			set_bottom_editor(nullptr);
			heap_delete(container);
			container = nullptr;
		}
	}
}

void EditorPropertyOTVariation::_edit_pressed() {
	Variant prop_val = get_edited_property_value();
	if (prop_val.get_type() == Variant::NIL) {
		Callable::CallError ce;
		Variant::construct(Variant::DICTIONARY, prop_val, nullptr, 0, ce);
		get_edited_object()->set(get_edited_property(), prop_val);
	}

	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyOTVariation::_page_changed(int in_page) {
	if (updating) {
		return;
	}
	page_index = in_page;
	update_property();
}

EditorPropertyOTVariation::EditorPropertyOTVariation() {
	object.instantiate();
	page_length = int(GET_EDITOR_SETTING("interface/inspector/max_array_dictionary_items_per_page"));

	edit = heap_new(Button);
	edit->set_accessibility_name(TTRC("Edit"));
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit->set_clip_text(true);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyOTVariation::_edit_pressed));
	edit->set_toggle_mode(true);
	add_child(edit);
	add_focusable(edit);
}

/*************************************************************************/
/* EditorPropertyOTFeatures                                              */
/*************************************************************************/

void EditorPropertyOTFeatures::_property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	if (in_property.begins_with("keys")) {
		Dictionary dict = object->get_dict();
		int key = in_property.get_slicec('/', 1).to_int();
		dict[key] = (int)in_value;

		emit_changed(get_edited_property(), dict, "", true);

		dict = dict.duplicate(); // Duplicate, so undo/redo works better.
		object->set_dict(dict);
	}
}

void EditorPropertyOTFeatures::_remove(Object *in_button, int in_key) {
	Dictionary dict = object->get_dict();

	dict.erase(in_key);

	emit_changed(get_edited_property(), dict, "", false);

	dict = dict.duplicate(); // Duplicate, so undo/redo works better.
	object->set_dict(dict);
	update_property();
}

void EditorPropertyOTFeatures::_add_menu() {
	Size2 size = get_size();
	menu->set_position(get_screen_position() + Size2(0, size.height * get_global_transform().get_scale().y));
	menu->reset_size();
	menu->popup();
}

void EditorPropertyOTFeatures::_add_feature(int in_option) {
	Dictionary dict = object->get_dict();

	dict[in_option] = 1;

	emit_changed(get_edited_property(), dict, "", false);

	dict = dict.duplicate(); // Duplicate, so undo/redo works better.
	object->set_dict(dict);
	update_property();
}

void EditorPropertyOTFeatures::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyOTFeatures::update_property() {
	Variant updated_val = get_edited_property_value();

	Dictionary dict = updated_val;

	Ref<Font> fd;
	if (Object::cast_to<FontVariation>(get_edited_object()) != nullptr) {
		fd = get_edited_object();
	} else if (Object::cast_to<DynamicFontImportSettingsData>(get_edited_object()) != nullptr) {
		Ref<DynamicFontImportSettingsData> imp = Object::cast_to<DynamicFontImportSettingsData>(get_edited_object());
		fd = imp->get_font();
	}

	Dictionary supported;
	if (fd.is_valid()) {
		supported = fd->get_supported_feature_list();
	}

	if (supported.is_empty()) {
		edit->set_text(vformat(TTR("No supported features")));
		if (container) {
			set_bottom_editor(nullptr);
			heap_delete(container);
			container = nullptr;
		}
		return;
	}
	edit->set_text(vformat(TTR("Features (%d of %d set)"), dict.size(), supported.size()));

	bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	if (edit->is_pressed() != unfolded) {
		edit->set_pressed(unfolded);
	}

	if (unfolded) {
		updating = true;

		if (!container) {
			container = heap_new(MarginContainer);
			container->set_theme_type_variation("MarginContainer4px");
			add_child(container);
			set_bottom_editor(container);

			VBoxContainer *vbox = heap_new(VBoxContainer);
			vbox->set_v_size_flags(SIZE_EXPAND_FILL);
			container->add_child(vbox);

			property_vbox = heap_new(VBoxContainer);
			property_vbox->set_h_size_flags(SIZE_EXPAND_FILL);
			vbox->add_child(property_vbox);

			paginator = heap_new(EditorPaginator);
			paginator->connect("page_changed", member_callable(this, &EditorPropertyOTFeatures::_page_changed));
			vbox->add_child(paginator);
		} else {
			// Queue children for deletion, deleting immediately might cause errors.
			for (int i = property_vbox->get_child_count() - 1; i >= 0; i--) {
				property_vbox->get_child(i)->queue_destroy();
			}
		}

		// Update add menu items.
		menu->clear(false);
		bool have_sub[FGRP_MAX];
		for (int i = 0; i < FGRP_MAX; i++) {
			menu_sub[i]->clear();
			have_sub[i] = false;
		}

		bool show_hidden = GET_EDITOR_SETTING("interface/inspector/show_low_level_opentype_features");

		for (int i = 0; i < supported.size(); i++) {
			int name_tag = supported.get_key_at_index(i);
			Dictionary info = supported.get_value_at_index(i);
			bool hidden = info["hidden"].operator bool();
			String name = TS->tag_to_name(name_tag);
			FeatureGroups grp = FGRP_MAX;

			if (hidden && !show_hidden) {
				continue;
			}

			if (name.begins_with("stylistic_set_")) {
				grp = FGRP_STYLISTIC_SET;
			} else if (name.begins_with("character_variant_")) {
				grp = FGRP_CHARACTER_VARIANT;
			} else if (name.ends_with("_capitals")) {
				grp = FGRP_CAPITLS;
			} else if (name.ends_with("_ligatures")) {
				grp = FGRP_LIGATURES;
			} else if (name.ends_with("_alternates")) {
				grp = FGRP_ALTERNATES;
			} else if (name.ends_with("_kanji_forms") || name.begins_with("jis") || name == "simplified_forms" || name == "traditional_name_forms" || name == "traditional_forms") {
				grp = FGRP_EAL;
			} else if (name.ends_with("_widths")) {
				grp = FGRP_EAW;
			} else if (name == "tabular_figures" || name == "proportional_figures") {
				grp = FGRP_NUMAL;
			} else if (name.begins_with("custom_")) {
				grp = FGRP_CUSTOM;
			}
			String disp_name = name.capitalize();
			if (info.has("label")) {
				disp_name = vformat("%s (%s)", disp_name, info["label"].operator String());
			}

			if (grp == FGRP_MAX) {
				menu->add_item(disp_name, name_tag);
			} else {
				menu_sub[grp]->add_item(disp_name, name_tag);
				have_sub[grp] = true;
			}
		}
		for (int i = 0; i < FGRP_MAX; i++) {
			if (have_sub[i]) {
				menu->add_submenu_entity_item(TTR(group_names[i]), menu_sub[i]);
			}
		}

		int size = dict.size();

		int max_page = MAX(0, size - 1) / page_length;
		page_index = MIN(page_index, max_page);

		paginator->update(page_index, max_page);
		paginator->set_visible(max_page > 0);

		int offset = page_index * page_length;

		int amount = MIN(size - offset, page_length);

		dict = dict.duplicate();
		object->set_dict(dict);

		for (int i = 0; i < amount; i++) {
			int name_tag = dict.get_key_at_index(i);

			if (supported.has(name_tag)) {
				Dictionary info = supported[name_tag];
				Variant::Type vtype = Variant::Type(info["type"].operator int());
				bool hidden = info["hidden"].operator bool();
				if (hidden && !show_hidden) {
					continue;
				}

				EditorProperty *prop = nullptr;
				switch (vtype) {
					case Variant::NIL: {
						prop = heap_new(EditorPropertyNil);
					} break;
					case Variant::BOOL: {
						prop = heap_new(EditorPropertyCheck);
					} break;
					case Variant::INT: {
						EditorPropertyInteger *editor = heap_new(EditorPropertyInteger);
						EditorPropertyRangeHint hint;
						hint.min = 0;
						hint.max = 255;
						hint.hide_control = false;
						hint.or_greater = false;
						hint.or_less = false;
						editor->setup(hint);
						prop = editor;
					} break;
					default: {
						CONTINUE_IF_MSG(true, vformat("Unsupported OT feature data type %s", Variant::get_type_name(vtype)));
					}
				}
				prop->set_object_and_property(object.ptr(), "keys/" + itos(name_tag));

				String name = TS->tag_to_name(name_tag);
				String disp_name = name.capitalize();
				if (info.has("label")) {
					disp_name = vformat("%s (%s)", disp_name, info["label"].operator String());
				}
				prop->set_label(disp_name);
				prop->set_tooltip_text(name);
				prop->set_selectable(false);

				prop->connect("property_changed", member_callable(this, &EditorPropertyOTFeatures::_property_changed));
				prop->connect("object_id_selected", member_callable(this, &EditorPropertyOTFeatures::_object_id_selected));

				HBoxContainer *hbox = heap_new(HBoxContainer);
				property_vbox->add_child(hbox);
				hbox->add_child(prop);
				prop->set_h_size_flags(SIZE_EXPAND_FILL);
				Button *remove = heap_new(Button);
				remove->set_accessibility_name(TTRC("Remove"));
				remove->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
				hbox->add_child(remove);
				remove->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyOTFeatures::_remove).bind(remove, name_tag));

				prop->update_property();
			}
		}

		EditorInspectorActionButton *button_add = heap_new(EditorInspectorActionButton(TTRC("Add Feature"), CACHED_NAME("Add")));
		button_add->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyOTFeatures::_add_menu));
		property_vbox->add_child(button_add);

		updating = false;
	} else {
		if (container) {
			set_bottom_editor(nullptr);
			heap_delete(container);
			container = nullptr;
		}
	}
}

void EditorPropertyOTFeatures::_edit_pressed() {
	Variant prop_val = get_edited_property_value();
	if (prop_val.get_type() == Variant::NIL) {
		Callable::CallError ce;
		Variant::construct(Variant::DICTIONARY, prop_val, nullptr, 0, ce);
		get_edited_object()->set(get_edited_property(), prop_val);
	}

	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyOTFeatures::_page_changed(int in_page) {
	if (updating) {
		return;
	}
	page_index = in_page;
	update_property();
}

EditorPropertyOTFeatures::EditorPropertyOTFeatures() {
	object.instantiate();
	page_length = int(GET_EDITOR_SETTING("interface/inspector/max_array_dictionary_items_per_page"));

	edit = heap_new(Button);
	edit->set_accessibility_name(TTRC("Edit"));
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit->set_clip_text(true);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyOTFeatures::_edit_pressed));
	edit->set_toggle_mode(true);
	add_child(edit);
	add_focusable(edit);

	menu = heap_new(PopupMenu);
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyOTFeatures::_add_feature));

	for (int i = 0; i < FGRP_MAX; i++) {
		menu_sub[i] = heap_new(PopupMenu);
		menu->add_child(menu_sub[i]);
		menu_sub[i]->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyOTFeatures::_add_feature));
	}

	group_names[FGRP_STYLISTIC_SET] = TTRC("Stylistic Sets");
	group_names[FGRP_CHARACTER_VARIANT] = TTRC("Character Variants");
	group_names[FGRP_CAPITLS] = TTRC("Capitals");
	group_names[FGRP_LIGATURES] = TTRC("Ligatures");
	group_names[FGRP_ALTERNATES] = TTRC("Alternates");
	group_names[FGRP_EAL] = TTRC("East Asian Language");
	group_names[FGRP_EAW] = TTRC("East Asian Widths");
	group_names[FGRP_NUMAL] = TTRC("Numeral Alignment");
	group_names[FGRP_CUSTOM] = TTRC("Custom");
}

/*************************************************************************/
/* EditorInspectorPluginFontVariation                                    */
/*************************************************************************/

bool EditorInspectorPluginFontVariation::can_handle(Object *in_object) {
	return (Object::cast_to<FontVariation>(in_object) != nullptr) || (Object::cast_to<DynamicFontImportSettingsData>(in_object) != nullptr);
}

bool EditorInspectorPluginFontVariation::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (in_path == "variation_opentype") {
		add_property_editor(in_path, heap_new(EditorPropertyOTVariation));
		return true;
	} else if (in_path == "opentype_features") {
		add_property_editor(in_path, heap_new(EditorPropertyOTFeatures));
		return true;
	} else if (in_path == "language_support") {
		add_property_editor(in_path, heap_new(EditorPropertyFontMetaOverride(false)));
		return true;
	} else if (in_path == "script_support") {
		add_property_editor(in_path, heap_new(EditorPropertyFontMetaOverride(true)));
		return true;
	}
	return false;
}

/*************************************************************************/
/* FontPreview                                                           */
/*************************************************************************/

void FontPreview::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			// Draw font name (style).
			Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
			int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
			Color text_color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));

			// Draw font preview.
			bool prev_ok = true;
			if (prev_font.is_valid()) {
				if (prev_font->get_font_name().is_empty()) {
					prev_ok = false;
				} else {
					String name;
					if (prev_font->get_font_style_name().is_empty()) {
						name = prev_font->get_font_name();
					} else {
						name = vformat("%s (%s)", prev_font->get_font_name(), prev_font->get_font_style_name());
					}
					if (prev_font->is_class("FontVariation")) {
						// TRANSLATORS: This refers to variable font config, appended to the font name.
						name += " - " + TTR("Variation");
					}
					font->draw_string(get_canvas_item(), Point2(0, font->get_height(font_size) + 2 * EDSCALE), name, HORIZONTAL_ALIGNMENT_CENTER, get_size().x, font_size, text_color);

					String sample;
					static const String sample_base = U"12漢字ԱբΑαАбΑαאבابܐܒހށआআਆઆଆஆఆಆആආกิກິༀကႠა한글ሀᎣᐁᚁᚠᜀᜠᝀᝠកᠠᤁᥐAb😀";
					for (int i = 0; i < sample_base.length(); i++) {
						if (prev_font->has_char(sample_base[i])) {
							sample += sample_base[i];
						}
					}
					if (sample.is_empty()) {
						sample = prev_font->get_supported_chars().substr(0, 6);
					}
					if (sample.is_empty()) {
						prev_ok = false;
					} else {
						prev_font->draw_string(get_canvas_item(), Point2(0, font->get_height(font_size) + prev_font->get_height(25 * EDSCALE)), sample, HORIZONTAL_ALIGNMENT_CENTER, get_size().x, 25 * EDSCALE, text_color);
					}
				}
			}
			if (!prev_ok) {
				text_color.a *= 0.5;
				font->draw_string(get_canvas_item(), Point2(0, font->get_height(font_size) + 2 * EDSCALE), TTR("Unable to preview font"), HORIZONTAL_ALIGNMENT_CENTER, get_size().x, font_size, text_color);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (prev_font.is_valid()) {
				prev_font->disconnect_changed(member_callable(this, &FontPreview::_preview_changed));
			}
		} break;
	}
}

Size2 FontPreview::get_minimum_size() const {
	return Vector2(64, 64) * EDSCALE;
}

void FontPreview::set_data(const Ref<Font> &in_f) {
	if (prev_font.is_valid()) {
		prev_font->disconnect_changed(member_callable(this, &FontPreview::_preview_changed));
	}
	prev_font = in_f;
	if (prev_font.is_valid()) {
		prev_font->connect_changed(member_callable(this, &FontPreview::_preview_changed));
	}
	queue_redraw();
}

void FontPreview::_preview_changed() {
	queue_redraw();
}

FontPreview::FontPreview() {
	set_clip_contents(true);
}

/*************************************************************************/
/* EditorInspectorPluginFontPreview                                      */
/*************************************************************************/

bool EditorInspectorPluginFontPreview::can_handle(Object *in_object) {
	return Object::cast_to<Font>(in_object) != nullptr;
}

void EditorInspectorPluginFontPreview::parse_begin(Object *in_object) {
	Font *fd = Object::cast_to<Font>(in_object);
	RETURN_IF_NULL(fd);

	FontPreview *editor = heap_new(FontPreview);
	editor->set_data(fd);
	add_custom_control(editor);
}

bool EditorInspectorPluginFontPreview::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	return false;
}

/*************************************************************************/
/* EditorPropertyFontNamesArray                                          */
/*************************************************************************/

void EditorPropertyFontNamesArray::_add_element() {
	Size2 size = get_size();
	menu->set_position(get_screen_position() + Size2(0, size.height * get_global_transform().get_scale().y));
	menu->reset_size();
	menu->popup();
}

void EditorPropertyFontNamesArray::_add_font(int in_option) {
	if (updating) {
		return;
	}

	Variant array = object->get_array();
	int previous_size = array.call("size");

	array.call("resize", previous_size + 1);
	array.set(previous_size, menu->get_item_text(in_option));

	emit_changed(get_edited_property(), array, "", false);
	object->set_array(array);
	update_property();
}

EditorPropertyFontNamesArray::EditorPropertyFontNamesArray() {
	menu = heap_new(PopupMenu);
	menu->add_item("Sans-Serif", 0);
	menu->add_item("Serif", 1);
	menu->add_item("Monospace", 2);
	menu->add_item("Fantasy", 3);
	menu->add_item("Cursive", 4);

	menu->add_separator();

	if (OS::get_singleton()) {
		Vector<String> fonts = OS::get_singleton()->get_system_fonts();
		fonts.sort();
		for (int i = 0; i < fonts.size(); i++) {
			menu->add_item(fonts[i], i + 6);
		}
	}
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyFontNamesArray::_add_font));
}

/*************************************************************************/
/* EditorInspectorPluginSystemFont                                       */
/*************************************************************************/

bool EditorInspectorPluginSystemFont::can_handle(Object *in_object) {
	return Object::cast_to<SystemFont>(in_object) != nullptr;
}

bool EditorInspectorPluginSystemFont::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (in_path == "font_names") {
		EditorPropertyFontNamesArray *editor = heap_new(EditorPropertyFontNamesArray);
		editor->setup(in_type_arg, in_hint_text);
		add_property_editor(in_path, editor);
		return true;
	}
	return false;
}

/*************************************************************************/
/* FontEditorPlugin                                                */
/*************************************************************************/

FontEditorPlugin::FontEditorPlugin() {
	Ref<EditorInspectorPluginFontVariation> fc_plugin;
	fc_plugin.instantiate();
	EditorInspector::add_inspector_plugin(fc_plugin);

	Ref<EditorInspectorPluginSystemFont> fs_plugin;
	fs_plugin.instantiate();
	EditorInspector::add_inspector_plugin(fs_plugin);

	Ref<EditorInspectorPluginFontPreview> fp_plugin;
	fp_plugin.instantiate();
	EditorInspector::add_inspector_plugin(fp_plugin);
}
