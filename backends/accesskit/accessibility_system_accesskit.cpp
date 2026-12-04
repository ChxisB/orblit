/**************************************************************************/
/*  accessibility_system_accesskit.cpp                                    */

#ifdef ACCESSKIT_ENABLED

#include "accessibility_system_accesskit.h"

#include "systems/text/text_system.h"

#ifdef ANDROID_ENABLED
#include "platform/android/thread_jandroid.h"
#endif

_FORCE_INLINE_ accesskit_role AccessibilitySystemAccessKit::_accessibility_role(AccessibilitySystemEnums::AccessibilityRole in_role) const {
	if (role_map.has(in_role)) {
		return role_map[in_role];
	}
	return ACCESSKIT_ROLE_UNKNOWN;
}

_FORCE_INLINE_ accesskit_action AccessibilitySystemAccessKit::_accessibility_action(AccessibilitySystemEnums::AccessibilityAction in_action_arg) const {
	if (action_map.has(in_action_arg)) {
		return action_map[in_action_arg];
	}
	return ACCESSKIT_ACTION_CLICK;
}

bool AccessibilitySystemAccessKit::window_create(DisplaySystemEnums::WindowID in_window_id, void *in_handle_arg) {
	RETURN_VALUE_IF(windows.has(in_window_id), false);

	WindowData &wd = windows[in_window_id];

	AccessibilityElement *ae = heap_new(AccessibilityElement);
	ae->role = ACCESSKIT_ROLE_WINDOW;
	ae->window_id = in_window_id;
	wd.root_id = rid_owner.make_rid(ae);

#ifdef ANDROID_ENABLED
	wd.adapter = accesskit_android_adapter_new();
#endif
#ifdef WINDOWS_ENABLED
	wd.adapter = accesskit_windows_subclassing_adapter_new(static_cast<HWND>(in_handle_arg), &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, &_accessibility_action_callback, (void *)(size_t)in_window_id);
#endif
#ifdef MACOS_ENABLED
	wd.adapter = accesskit_macos_subclassing_adapter_for_window(in_handle_arg, &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, &_accessibility_action_callback, (void *)(size_t)in_window_id);
#endif
#ifdef LINUXBSD_ENABLED
	wd.adapter = accesskit_unix_adapter_new(&_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, &_accessibility_action_callback, (void *)(size_t)in_window_id, &_accessibility_deactivation_callback, (void *)(size_t)in_window_id);
#endif
#ifdef APPLE_EMBEDDED_ENABLED
	wd.adapter = accesskit_ios_subclassing_adapter_new(in_handle_arg, &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, &_accessibility_action_callback, (void *)(size_t)in_window_id, &_accessibility_deactivation_callback, (void *)(size_t)in_window_id);
#endif
	print_verbose(vformat("Accessibility: window %d adapter created.", in_window_id));

	if (wd.adapter == nullptr) {
		heap_delete(ae);
		rid_owner.free(wd.root_id);
		windows.erase(in_window_id);

		return false;
	} else {
		return true;
	}
}

void *AccessibilitySystemAccessKit::native_create_node_info(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id) {
	WindowData *wd = windows.getptr(in_window_id);
	RETURN_VALUE_IF_NULL(wd, nullptr);
#ifdef ANDROID_ENABLED
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, nullptr);

	if (wd->host == nullptr && in_host != nullptr) {
		wd->host = env->NewGlobalRef((jobject)in_host);
	}

	return accesskit_android_adapter_create_accessibility_node_info(wd->adapter, &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, env, (jobject)wd->host, in_view_id);
#else
	return nullptr;
#endif
}

void *AccessibilitySystemAccessKit::native_find_focus(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_focus_type) {
	WindowData *wd = windows.getptr(in_window_id);
	RETURN_VALUE_IF_NULL(wd, nullptr);
#ifdef ANDROID_ENABLED
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, nullptr);

	if (wd->host == nullptr && in_host != nullptr) {
		wd->host = env->NewGlobalRef((jobject)in_host);
	}

	return accesskit_android_adapter_find_focus(wd->adapter, &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, env, (jobject)wd->host, in_focus_type);
#else
	return nullptr;
#endif
}

bool AccessibilitySystemAccessKit::native_perform_action(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id, int in_action_arg, void *in_arguments) {
	WindowData *wd = windows.getptr(in_window_id);
	RETURN_VALUE_IF_NULL(wd, false);
#ifdef ANDROID_ENABLED
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, false);

	if (wd->host == nullptr && in_host != nullptr) {
		wd->host = env->NewGlobalRef((jobject)in_host);
	}

	accesskit_android_platform_action *platform_action = accesskit_android_platform_action_from_java(env, in_action_arg, (jobject)in_arguments);
	if (!platform_action) {
		return false;
	}

	accesskit_android_queued_events *events = accesskit_android_adapter_perform_action(wd->adapter, &_accessibility_action_callback, (void *)(size_t)in_window_id, in_view_id, platform_action);
	accesskit_android_platform_action_free(platform_action);

	if (events) {
		accesskit_android_queued_events_raise(events, env, (jobject)wd->host);
		return true;
	} else {
		return false;
	}
#else
	return false;
#endif
}

bool AccessibilitySystemAccessKit::native_on_hover(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_action_arg, float in_x_arg, float in_y_arg) {
	WindowData *wd = windows.getptr(in_window_id);
	RETURN_VALUE_IF_NULL(wd, false);
#ifdef ANDROID_ENABLED
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, false);

	if (wd->host == nullptr && in_host != nullptr) {
		wd->host = env->NewGlobalRef((jobject)in_host);
	}

	accesskit_android_queued_events *events = accesskit_android_adapter_on_hover_event(wd->adapter, &_accessibility_initial_tree_update_callback, (void *)(size_t)in_window_id, in_action_arg, in_x_arg, in_y_arg);

	if (events) {
		accesskit_android_queued_events_raise(events, env, (jobject)wd->host);
		return true;
	} else {
		return false;
	}
#else
	return false;
#endif
}

void AccessibilitySystemAccessKit::window_destroy(DisplaySystemEnums::WindowID in_window_id) {
	WindowData *wd = windows.getptr(in_window_id);
	RETURN_IF_NULL(wd);

	print_verbose(vformat("Accessibility: window %d adapter destroyed.", in_window_id));

#ifdef ANDROID_ENABLED
	JNIEnv *env = get_jni_env();
	if (env && wd->host) {
		env->DeleteGlobalRef(wd->host);
		wd->host = nullptr;
	}
	accesskit_android_adapter_free(wd->adapter);
#endif
#ifdef WINDOWS_ENABLED
	accesskit_windows_subclassing_adapter_free(wd->adapter);
#endif
#ifdef MACOS_ENABLED
	accesskit_macos_subclassing_adapter_free(wd->adapter);
#endif
#ifdef LINUXBSD_ENABLED
	accesskit_unix_adapter_free(wd->adapter);
#endif
#ifdef APPLE_EMBEDDED_ENABLED
	accesskit_ios_subclassing_adapter_free(wd->adapter);
#endif
	free_element(wd->root_id);

	windows.erase(in_window_id);
}

bool AccessibilitySystemAccessKit::has_window(DisplaySystemEnums::WindowID in_window_id) {
	return windows.has(in_window_id);
}

void AccessibilitySystemAccessKit::_accessibility_deactivation_callback(void *in_user_data) {
	DisplaySystemEnums::WindowID window_id = (DisplaySystemEnums::WindowID)(size_t)in_user_data;
	WindowData *wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.getptr(window_id);
	RETURN_IF_NULL(wd);

	print_verbose(vformat("Accessibility: window %d adapter deactivated.", window_id));

	if (static_cast<AccessibilitySystemAccessKit *>(get_singleton())->focus.is_valid()) {
		AccessibilityElement *ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(static_cast<AccessibilitySystemAccessKit *>(get_singleton())->focus);
		if (ae && ae->window_id == window_id) {
			static_cast<AccessibilitySystemAccessKit *>(get_singleton())->focus = RID();
		}
	}
	if (wd->deactivate.is_valid()) {
		wd->deactivate.call_deferred(); // Should be called on main thread only.
	}

	wd->activated = false;
	wd->update.clear();
}

void AccessibilitySystemAccessKit::_accessibility_action_callback(struct accesskit_action_request *in_request, void *in_user_data) {
	DisplaySystemEnums::WindowID window_id = (DisplaySystemEnums::WindowID)(size_t)in_user_data;
	RETURN_IF(!static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.has(window_id));

	RID rid = RID::from_uint64(in_request->target_node);
	AccessibilityElement *ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(rid);
	RETURN_IF_NULL(ae);

	Variant rq_data;
	if (!ae->actions.has(in_request->action) && ae->role == ACCESSKIT_ROLE_TEXT_RUN && in_request->action == ACCESSKIT_ACTION_SCROLL_INTO_VIEW) {
		AccessibilityElement *root_ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(ae->parent);
		RETURN_IF_NULL(root_ae);
		ae = root_ae;
		rq_data = ae->run;
	}

	if (ae->actions.has(in_request->action)) {
		Callable &cb = ae->actions[in_request->action];
		if (cb.is_valid()) {
			if (in_request->data.has_value) {
				switch (in_request->data.value.tag) {
					case ACCESSKIT_ACTION_DATA_CUSTOM_ACTION: {
						rq_data = in_request->data.value.custom_action;
					} break;
					case ACCESSKIT_ACTION_DATA_VALUE: {
						rq_data = String::utf8(in_request->data.value.value);
					} break;
					case ACCESSKIT_ACTION_DATA_NUMERIC_VALUE: {
						rq_data = in_request->data.value.numeric_value;
					} break;
					case ACCESSKIT_ACTION_DATA_SCROLL_HINT: {
						switch (in_request->data.value.scroll_hint) {
							case ACCESSKIT_SCROLL_HINT_TOP_LEFT: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_TOP_LEFT;
							} break;
							case ACCESSKIT_SCROLL_HINT_BOTTOM_RIGHT: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_BOTTOM_RIGHT;
							} break;
							case ACCESSKIT_SCROLL_HINT_TOP_EDGE: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_TOP_EDGE;
							} break;
							case ACCESSKIT_SCROLL_HINT_BOTTOM_EDGE: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_BOTTOM_EDGE;
							} break;
							case ACCESSKIT_SCROLL_HINT_LEFT_EDGE: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_LEFT_EDGE;
							} break;
							case ACCESSKIT_SCROLL_HINT_RIGHT_EDGE: {
								rq_data = AccessibilitySystemEnums::SCROLL_HINT_RIGHT_EDGE;
							} break;
							default:
								break;
						}
					} break;
					case ACCESSKIT_ACTION_DATA_SCROLL_UNIT: {
						if (in_request->data.value.scroll_unit == ACCESSKIT_SCROLL_UNIT_ITEM) {
							rq_data = AccessibilitySystemEnums::SCROLL_UNIT_ITEM;
						} else if (in_request->data.value.scroll_unit == ACCESSKIT_SCROLL_UNIT_PAGE) {
							rq_data = AccessibilitySystemEnums::SCROLL_UNIT_PAGE;
						}
					} break;
					case ACCESSKIT_ACTION_DATA_SCROLL_TO_POINT: {
						rq_data = Point2(in_request->data.value.scroll_to_point.x, in_request->data.value.scroll_to_point.y);
					} break;
					case ACCESSKIT_ACTION_DATA_SET_SCROLL_OFFSET: {
						rq_data = Point2(in_request->data.value.set_scroll_offset.x, in_request->data.value.set_scroll_offset.y);
					} break;
					case ACCESSKIT_ACTION_DATA_SET_TEXT_SELECTION: {
						Dictionary sel;

						RID start_rid = RID::from_uint64(in_request->data.value.set_text_selection.anchor.node);
						AccessibilityElement *start_ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(start_rid);
						RETURN_IF_NULL(start_ae);

						RID end_rid = RID::from_uint64(in_request->data.value.set_text_selection.focus.node);
						AccessibilityElement *end_ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(end_rid);
						RETURN_IF_NULL(end_ae);

						sel["start_element"] = start_ae->parent;
						sel["start_char"] = (int64_t)in_request->data.value.set_text_selection.anchor.character_index + start_ae->run.x;
						sel["end_element"] = end_ae->parent;
						sel["end_char"] = (int64_t)in_request->data.value.set_text_selection.focus.character_index + end_ae->run.x;
						rq_data = sel;
					} break;
				}
			}

			cb.call_deferred(rq_data);
		}
	}
}

accesskit_tree_update *AccessibilitySystemAccessKit::_accessibility_initial_tree_update_callback(void *in_user_data) {
	DisplaySystemEnums::WindowID window_id = (DisplaySystemEnums::WindowID)(size_t)in_user_data;
	WindowData *wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.getptr(window_id);
	RETURN_VALUE_IF_NULL(wd, nullptr);

	accesskit_node *win_node = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
	accesskit_node_set_label(win_node, "Orblit Engine");
	accesskit_node_set_busy(win_node);

	accesskit_node_id win_id = (accesskit_node_id)wd->root_id.get_id();

	accesskit_tree_update *tree_update = accesskit_tree_update_with_capacity_and_focus(1, win_id);

	accesskit_tree_info *tree_info = accesskit_tree_info_new(win_id);
	accesskit_tree_update_set_tree_info(tree_update, tree_info);
	accesskit_tree_update_push_node(tree_update, win_id, win_node);

	print_verbose(vformat("Accessibility: window %d adapter activated.", window_id));

	if (wd->activate.is_valid()) {
		wd->activate.call_deferred(); // Should be called on main thread only.
	}
	wd->activated = true;

	return tree_update;
}

void AccessibilitySystemAccessKit::set_window_callbacks(DisplaySystemEnums::WindowID in_window_id, const Callable &in_activate_callable, const Callable &in_deativate_callable) {
	WindowData *wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.getptr(in_window_id);
	RETURN_IF_NULL(wd);

	wd->activate = in_activate_callable;
	wd->deactivate = in_deativate_callable;
}

void AccessibilitySystemAccessKit::window_activation_completed(DisplaySystemEnums::WindowID in_window_id) {
	WindowData *wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.getptr(in_window_id);
	if (!wd) {
		return;
	}

	print_verbose(vformat("Accessibility: window %d adapter initial update completed.", in_window_id));

	wd->initial_update_completed = true;
}

void AccessibilitySystemAccessKit::window_deactivation_completed(DisplaySystemEnums::WindowID in_window_id) {
	WindowData *wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.getptr(in_window_id);
	if (!wd) {
		return;
	}

	print_verbose(vformat("Accessibility: window %d adapter deactivation completed.", in_window_id));

#ifdef DEV_ENABLED
	LocalVector<RID> to_delete;
	for (const RID &rid : rid_owner.get_owned_list()) {
		AccessibilityElement *ae = rid_owner.get_or_null(rid);
		if (rid != wd->root_id && ae && ae->window_id == in_window_id) {
			PRINT_ERROR(vformat("Accessibility/BUG: Accessibility element %d was not deleted on window %d adapter deactivation.", rid.get_id(), in_window_id));
			to_delete.push_back(rid);
		}
	}
	for (const RID &rid : to_delete) {
		_free_recursive(wd, rid);
	}
#endif
	wd->initial_update_completed = false;
}

RID AccessibilitySystemAccessKit::create_element(DisplaySystemEnums::WindowID in_window_id, AccessibilitySystemEnums::AccessibilityRole in_role) {
	AccessibilityElement *ae = heap_new(AccessibilityElement);
	ae->role = _accessibility_role(in_role);
	ae->window_id = in_window_id;
	RID rid = rid_owner.make_rid(ae);

	return rid;
}

RID AccessibilitySystemAccessKit::create_sub_element(const RID &in_parent_rid, AccessibilitySystemEnums::AccessibilityRole in_role, int in_insert_pos) {
	AccessibilityElement *parent_ae = rid_owner.get_or_null(in_parent_rid);
	RETURN_VALUE_IF_NULL(parent_ae, RID());

	WindowData *wd = windows.getptr(parent_ae->window_id);
	RETURN_VALUE_IF_NULL(wd, RID());

	AccessibilityElement *ae = heap_new(AccessibilityElement);
	ae->role = _accessibility_role(in_role);
	ae->window_id = parent_ae->window_id;
	ae->parent = in_parent_rid;
	ae->node = accesskit_node_new(ae->role);
	RID rid = rid_owner.make_rid(ae);
	if (in_insert_pos == -1) {
		parent_ae->children.push_back(rid);
	} else {
		parent_ae->children.insert(in_insert_pos, rid);
	}
	wd->update.insert(rid);

	return rid;
}

RID AccessibilitySystemAccessKit::create_sub_text_edit_elements(const RID &in_parent_rid, const RID &in_shaped_text, float in_min_height, int in_insert_pos, bool in_is_last_line) {
	AccessibilityElement *parent_ae = rid_owner.get_or_null(in_parent_rid);
	RETURN_VALUE_IF_NULL(parent_ae, RID());

	WindowData *wd = windows.getptr(parent_ae->window_id);
	RETURN_VALUE_IF_NULL(wd, RID());

	AccessibilityElement *root_ae = heap_new(AccessibilityElement);
	root_ae->role = ACCESSKIT_ROLE_GENERIC_CONTAINER;
	root_ae->window_id = parent_ae->window_id;
	root_ae->parent = in_parent_rid;
	root_ae->node = accesskit_node_new(root_ae->role);
	RID root_rid = rid_owner.make_rid(root_ae);
	if (in_insert_pos == -1) {
		parent_ae->children.push_back(root_rid);
	} else {
		parent_ae->children.insert(in_insert_pos, root_rid);
	}
	wd->update.insert(root_rid);

	float text_width = 0;
	float text_height = in_min_height;
	Vector<int32_t> words;
	int64_t run_count = 0; // Note: runs in visual order.
	const Glyph *gl = nullptr;
	float run_off_x = 0.0;
	Vector2i full_range;

	if (in_shaped_text.is_valid()) {
		text_width = TS->shaped_text_get_size(in_shaped_text).x;
		text_height = MAX(text_height, TS->shaped_text_get_size(in_shaped_text).y);
		words = TS->shaped_text_get_word_breaks(in_shaped_text);
		run_count = TS->shaped_get_run_count(in_shaped_text);
		gl = TS->shaped_text_get_glyphs(in_shaped_text);
		full_range = TS->shaped_text_get_range(in_shaped_text);
	}

	accesskit_rect root_rect;
	root_rect.x0 = 0;
	root_rect.y0 = 0;
	root_rect.x1 = text_width;
	root_rect.y1 = MAX(in_min_height, text_height);
	accesskit_node_set_bounds(root_ae->node, root_rect);

	// Create text element for each run.
	Vector<AccessibilityElement *> text_elements;
	for (int64_t i = 0; i < run_count; i++) {
		const Vector2i range = TS->shaped_get_run_range(in_shaped_text, i);
		const Vector2i gl_range = TS->shaped_get_run_glyph_range(in_shaped_text, i);
		String run_t = TS->shaped_get_run_text(in_shaped_text, i);
		TextSystem::Direction dir = TS->shaped_get_run_direction(in_shaped_text, i);

		if (run_t.is_empty()) {
			continue;
		}

		// Split long runs in to < 254 char subruns due to AccessKit limitation.
		Vector<Vector2i> subrun_ranges;
		Vector<Vector<uint8_t>> subrun_word_starts;
		{
			Vector2i cur_range = range;
			bool slice = false;
			do {
				// Word starts.
				Vector<uint8_t> word_starts;
				word_starts.push_back(0);

				slice = false;
				for (int j = 0; j < words.size(); j += 2) {
					if (words[j] <= cur_range.x) {
						continue;
					}
					if (words[j] >= cur_range.y) {
						break;
					}
					int32_t wstart = words[j] - cur_range.x;
					int32_t wend = words[j + 1] - cur_range.x;
					if (wend >= 254) {
						cur_range.y = words[j];
						slice = true;
						break;
					}
					word_starts.push_back(wstart);
				}
				subrun_ranges.push_back(cur_range);
				subrun_word_starts.push_back(word_starts);

				if (slice) {
					cur_range.x = cur_range.y;
					cur_range.y = range.y;
				}
			} while (slice);
		}

		// Process subruns.
		int start, end, delta;
		if (dir == TextSystem::DIRECTION_LTR) {
			start = 0;
			end = subrun_ranges.size();
			delta = +1;
		} else {
			start = subrun_ranges.size() - 1;
			end = -1;
			delta = -1;
		}
		for (int rr = start; rr != end; rr += delta) {
			// Word starts.
			const Vector<uint8_t> &word_starts = subrun_word_starts[rr];
			const Vector2i &cur_range = subrun_ranges[rr];

			AccessibilityElement *ae = heap_new(AccessibilityElement);
			ae->role = ACCESSKIT_ROLE_TEXT_RUN;
			ae->window_id = parent_ae->window_id;
			ae->parent = root_rid;
			ae->run = Vector3i(cur_range.x, cur_range.y, i);
			ae->node = accesskit_node_new(ae->role);

			text_elements.push_back(ae);

			String sub_t = run_t.substr(cur_range.x - range.x, cur_range.y - cur_range.x);
			if (sub_t.is_empty()) {
				continue;
			}

			// UTF-8 text and char lengths.
			Vector<uint8_t> char_lengths;
			CharString text = sub_t.utf8(&char_lengths);

			ae->value = sub_t;
			accesskit_node_set_value(ae->node, text.ptr());
			accesskit_node_set_character_lengths(ae->node, char_lengths.size(), char_lengths.ptr());

			accesskit_node_set_word_starts(ae->node, word_starts.size(), word_starts.ptr());

			// Char widths and positions.
			Vector<float> char_positions;
			Vector<float> char_widths;

			char_positions.resize_initialized(sub_t.length());
			float *positions_ptr = char_positions.ptrw();

			char_widths.resize_initialized(sub_t.length());
			float *widths_ptr = char_widths.ptrw();

			float size_x = 0.0;
			for (int j = gl_range.x; j <= gl_range.y; j += gl[j].count) {
				if (gl[j].start >= ae->run.y || gl[j].start < ae->run.x) {
					continue;
				}

				float advance = 0.0; // Graphame advance.
				for (int k = 0; k < gl[j].count; k++) {
					advance += gl[j + k].advance;
				}
				int chars = gl[j].end - gl[j].start;
				float adv_per_char = advance / (float)chars;

				for (int k = 0; k < chars; k++) {
					int index = gl[j].start + k - ae->run.x;
					CONTINUE_IF(index < 0 || index >= sub_t.length());
					positions_ptr[index] = size_x + adv_per_char * k;
					widths_ptr[index] = adv_per_char;
				}
				size_x += advance * gl[j].repeat;
			}
			positions_ptr[sub_t.length() - 1] = size_x;
			widths_ptr[sub_t.length() - 1] = 1.0;

			accesskit_node_set_character_positions(ae->node, char_positions.size(), char_positions.ptr());
			accesskit_node_set_character_widths(ae->node, char_widths.size(), char_widths.ptr());

			RID font_rid = TS->shaped_get_run_font_rid(in_shaped_text, i);
			if (font_rid != RID()) {
				CharString font_name = TS->font_get_name(font_rid).utf8();
				if (font_name.length() > 0) {
					accesskit_node_set_font_family(ae->node, font_name.ptr());
				}
				if (TS->font_get_style(font_rid).has_flag(TextSystem::FONT_ITALIC)) {
					accesskit_node_set_italic(ae->node);
				}
				accesskit_node_set_font_weight(ae->node, TS->font_get_weight(font_rid));
			}
			accesskit_node_set_font_size(ae->node, TS->shaped_get_run_font_size(in_shaped_text, i));
			CharString language = TS->shaped_get_run_language(in_shaped_text, i).utf8();
			if (language.length() > 0) {
				accesskit_node_set_language(ae->node, language.ptr());
			}
			accesskit_node_set_text_direction(ae->node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);

			accesskit_rect rect;
			rect.x0 = run_off_x;
			rect.y0 = 0;
			rect.x1 = run_off_x + size_x;
			rect.y1 = text_height;
			accesskit_node_set_bounds(ae->node, rect);
			accesskit_node_add_action(ae->node, ACCESSKIT_ACTION_SCROLL_INTO_VIEW);

			run_off_x += size_x;
		}
	}
	if (!in_is_last_line || text_elements.is_empty()) {
		// Add "\n" at the end.
		AccessibilityElement *ae = heap_new(AccessibilityElement);
		ae->role = ACCESSKIT_ROLE_TEXT_RUN;
		ae->window_id = parent_ae->window_id;
		ae->parent = root_rid;
		ae->run = Vector3i(full_range.y, full_range.y, run_count);
		ae->node = accesskit_node_new(ae->role);

		text_elements.push_back(ae);

		ae->value = String();
		if (!in_is_last_line) {
			accesskit_node_set_value(ae->node, "\n");

			Vector<uint8_t> char_lengths;
			Vector<float> char_positions;
			Vector<float> char_widths;
			char_lengths.push_back(1);
			char_positions.push_back(0.0);
			char_widths.push_back(1.0);

			accesskit_node_set_character_lengths(ae->node, char_lengths.size(), char_lengths.ptr());
			accesskit_node_set_character_positions(ae->node, char_positions.size(), char_positions.ptr());
			accesskit_node_set_character_widths(ae->node, char_widths.size(), char_widths.ptr());
		} else {
			accesskit_node_set_value(ae->node, "");
		}
		accesskit_node_set_text_direction(ae->node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);

		accesskit_rect rect;
		rect.x0 = run_off_x;
		rect.y0 = 0;
		rect.x1 = run_off_x + 1;
		rect.y1 = text_height;
		accesskit_node_set_bounds(ae->node, rect);
	}

	// Sort runs in logical order.
	struct RunCompare {
		_FORCE_INLINE_ bool operator()(const AccessibilityElement *l, const AccessibilityElement *r) const {
			return l->run.x < r->run.x;
		}
	};
	text_elements.sort_custom<RunCompare>();
	for (int i = 0; i < text_elements.size(); i++) {
		RID rid = rid_owner.make_rid(text_elements[i]);
		root_ae->children.push_back(rid);
		wd->update.insert(rid);

		// Link adjacent TextRuns on the same line.
		if (i > 0) {
			RID prev_rid = root_ae->children[i - 1];
			AccessibilityElement *prev_ae = rid_owner.get_or_null(prev_rid);
			accesskit_node_set_previous_on_line(text_elements[i]->node, (accesskit_node_id)prev_rid.get_id());
			accesskit_node_set_next_on_line(prev_ae->node, (accesskit_node_id)rid.get_id());
		}
	}

	return root_rid;
}

bool AccessibilitySystemAccessKit::has_element(const RID &in_id_arg) const {
	return rid_owner.owns(in_id_arg);
}

void AccessibilitySystemAccessKit::_free_recursive(WindowData *in_wd, const RID &in_id_arg) {
	if (in_wd && in_wd->update.has(in_id_arg)) {
		in_wd->update.erase(in_id_arg);
	}
	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	for (const RID &rid : ae->children) {
		_free_recursive(in_wd, rid);
	}
	if (ae->node) {
		accesskit_node_free(ae->node);
	}
	heap_delete(ae);
	rid_owner.free(in_id_arg);
}

void AccessibilitySystemAccessKit::free_element(const RID &in_id_arg) {
	RETURN_IF_MSG(in_accessibility_update, "Element can't be removed inside NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	if (ae) {
		WindowData *wd = windows.getptr(ae->window_id);
		AccessibilityElement *parent_ae = rid_owner.get_or_null(ae->parent);
		if (parent_ae) {
			parent_ae->children.erase(in_id_arg);
		}
		_free_recursive(wd, in_id_arg);
	}
}

void AccessibilitySystemAccessKit::element_set_meta(const RID &in_id_arg, const Variant &in_meta) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	ae->meta = in_meta;
}

Variant AccessibilitySystemAccessKit::element_get_meta(const RID &in_id_arg) const {
	const AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_VALUE_IF_NULL(ae, Variant());
	return ae->meta;
}

void AccessibilitySystemAccessKit::update_set_focus(const RID &in_id_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	if (in_id_arg.is_valid() && rid_owner.owns(in_id_arg)) {
		focus = in_id_arg;
	} else {
		focus = RID();
	}
}

RID AccessibilitySystemAccessKit::get_window_root(DisplaySystemEnums::WindowID in_window_id) const {
	const WindowData *wd = windows.getptr(in_window_id);
	RETURN_VALUE_IF_NULL(wd, RID());

	return wd->root_id;
}

accesskit_tree_update *AccessibilitySystemAccessKit::_accessibility_build_tree_update(void *in_user_data) {
	DisplaySystemEnums::WindowID window_id = (DisplaySystemEnums::WindowID)(size_t)in_user_data;

	RETURN_VALUE_IF(!static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows.has(window_id), nullptr);
	WindowData &wd = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->windows[window_id];

	static_cast<AccessibilitySystemAccessKit *>(get_singleton())->in_accessibility_update = true;
	if (static_cast<AccessibilitySystemAccessKit *>(get_singleton())->update_cb.is_valid()) {
		static_cast<AccessibilitySystemAccessKit *>(get_singleton())->update_cb.call(window_id);
	}
	static_cast<AccessibilitySystemAccessKit *>(get_singleton())->in_accessibility_update = false;

	AccessibilityElement *focus_ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(static_cast<AccessibilitySystemAccessKit *>(get_singleton())->focus);
	uint32_t update_size = wd.update.size();

	accesskit_node_id ac_focus = (accesskit_node_id)wd.root_id.get_id();
	if (focus_ae && focus_ae->window_id == window_id) {
		ac_focus = (accesskit_node_id) static_cast<AccessibilitySystemAccessKit *>(get_singleton())->focus.get_id();
	}
	accesskit_tree_update *tree_update = (update_size > 0) ? accesskit_tree_update_with_capacity_and_focus(update_size, ac_focus) : accesskit_tree_update_with_focus(ac_focus);
	for (const RID &rid : wd.update) {
		AccessibilityElement *ae = static_cast<AccessibilitySystemAccessKit *>(get_singleton())->rid_owner.get_or_null(rid);
		if (ae && ae->node) {
			for (const RID &child_rid : ae->children) {
				accesskit_node_push_child(ae->node, (accesskit_node_id)child_rid.get_id());
			}
			accesskit_tree_update_push_node(tree_update, (accesskit_node_id)rid.get_id(), ae->node);
			ae->node = nullptr;
		}
	}
	wd.update.clear();

	return tree_update;
}

void AccessibilitySystemAccessKit::update_if_active(const Callable &in_callable) {
	RETURN_IF(!in_callable.is_valid());
	update_cb = in_callable;
	for (KeyValue<DisplaySystemEnums::WindowID, WindowData> &window : windows) {
#ifdef ANDROID_ENABLED
		if (window.value.host == nullptr) {
			continue;
		}
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		accesskit_android_queued_events *events = accesskit_android_adapter_update_if_active(window.value.adapter, _accessibility_build_tree_update, (void *)(size_t)window.key);
		if (events) {
			accesskit_android_queued_events_raise(events, env, window.value.host);
		}
#endif
#ifdef WINDOWS_ENABLED
		accesskit_windows_queued_events *events = accesskit_windows_subclassing_adapter_update_if_active(window.value.adapter, _accessibility_build_tree_update, (void *)(size_t)window.key);
		if (events) {
			accesskit_windows_queued_events_raise(events);
		}
#endif
#ifdef MACOS_ENABLED
		accesskit_macos_queued_events *events = accesskit_macos_subclassing_adapter_update_if_active(window.value.adapter, _accessibility_build_tree_update, (void *)(size_t)window.key);
		if (events) {
			accesskit_macos_queued_events_raise(events);
		}
#endif
#ifdef LINUXBSD_ENABLED
		accesskit_unix_adapter_update_if_active(window.value.adapter, _accessibility_build_tree_update, (void *)(size_t)window.key);
#endif
#ifdef APPLE_EMBEDDED_ENABLED
		accesskit_ios_queued_events *events = accesskit_ios_subclassing_adapter_update_if_active(window.value.adapter, _accessibility_build_tree_update, (void *)(size_t)window.key);
		if (events) {
			accesskit_ios_queued_events_raise(events);
		}
#endif
	}
	update_cb = Callable();
}

_FORCE_INLINE_ void AccessibilitySystemAccessKit::_ensure_node(const RID &in_id_arg, AccessibilityElement *in_ae) {
	if (unlikely(!in_ae->node)) {
		WindowData *wd = windows.getptr(in_ae->window_id);
		RETURN_IF_NULL(wd);

		wd->update.insert(in_id_arg);
		in_ae->node = accesskit_node_new(in_ae->role);

		// Re-apply stored name if any, so nodes recreated by _ensure_node
		// retain their label even if the caller doesn't re-set all properties.
		String full_name = (in_ae->name + " " + in_ae->name_extra_info).strip_edges();
		if (!full_name.is_empty()) {
			accesskit_node_set_label(in_ae->node, full_name.utf8().ptr());
		}
	}
}

void AccessibilitySystemAccessKit::set_window_rect(DisplaySystemEnums::WindowID in_window_id, const Rect2 &in_rect_out, const Rect2 &in_rect_in) {
#ifdef LINUXBSD_ENABLED
	const WindowData *wd = windows.getptr(in_window_id);
	RETURN_IF_NULL(wd);

	accesskit_rect outer_bounds = { in_rect_out.position.x, in_rect_out.position.y, in_rect_out.position.x + in_rect_out.size.width, in_rect_out.position.y + in_rect_out.size.height };
	accesskit_rect inner_bounds = { in_rect_in.position.x, in_rect_in.position.y, in_rect_in.position.x + in_rect_in.size.width, in_rect_in.position.y + in_rect_in.size.height };
	accesskit_unix_adapter_set_root_window_bounds(wd->adapter, outer_bounds, inner_bounds);
#endif
}

void AccessibilitySystemAccessKit::set_window_focused(DisplaySystemEnums::WindowID in_window_id, bool in_focused) {
	const WindowData *wd = windows.getptr(in_window_id);
	RETURN_IF_NULL(wd);

#ifdef LINUXBSD_ENABLED
	accesskit_unix_adapter_update_window_focus_state(wd->adapter, in_focused);
#endif
#ifdef MACOS_ENABLED
	accesskit_macos_queued_events *events = accesskit_macos_subclassing_adapter_update_view_focus_state(wd->adapter, in_focused);
	if (events != nullptr) {
		accesskit_macos_queued_events_raise(events);
	}
#endif
	// Note: On Windows, the subclassing adapter takes care of this.
}

void AccessibilitySystemAccessKit::update_set_role(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityRole in_role) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	if (ae->role == _accessibility_role(in_role)) {
		return;
	}
	ae->role = _accessibility_role(in_role);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_role(ae->node, ae->role);
}

void AccessibilitySystemAccessKit::update_set_name(const RID &in_id_arg, const String &in_name_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	ae->name = in_name_arg;
	String full_name = (ae->name + " " + ae->name_extra_info).strip_edges();
	if (!full_name.is_empty()) {
		accesskit_node_set_label(ae->node, full_name.utf8().ptr());
	} else {
		accesskit_node_clear_label(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_braille_label(const RID &in_id_arg, const String &in_name_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_name_arg.is_empty()) {
		accesskit_node_set_braille_label(ae->node, in_name_arg.utf8().ptr());
	} else {
		accesskit_node_clear_braille_label(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_braille_role_description(const RID &in_id_arg, const String &in_description) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_description.is_empty()) {
		accesskit_node_set_braille_role_description(ae->node, in_description.utf8().ptr());
	} else {
		accesskit_node_clear_braille_role_description(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_extra_info(const RID &in_id_arg, const String &in_name_extra_info) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	ae->name_extra_info = in_name_extra_info;
	String full_name = (ae->name + " " + ae->name_extra_info).strip_edges();
	if (!full_name.is_empty()) {
		accesskit_node_set_label(ae->node, full_name.utf8().ptr());
	} else {
		accesskit_node_clear_label(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_description(const RID &in_id_arg, const String &in_description) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_description.is_empty()) {
		accesskit_node_set_description(ae->node, in_description.utf8().ptr());
	} else {
		accesskit_node_clear_description(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_value(const RID &in_id_arg, const String &in_value) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_value.is_empty()) {
		Vector<uint8_t> ch_length;
		ae->value = in_value;
		accesskit_node_set_value(ae->node, in_value.utf8(&ch_length).ptr());
		accesskit_node_set_character_lengths(ae->node, ch_length.size(), ch_length.ptr());
	} else {
		ae->value = String();
		accesskit_node_clear_value(ae->node);
		accesskit_node_clear_character_lengths(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_tooltip(const RID &in_id_arg, const String &in_tooltip) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_tooltip.is_empty()) {
		accesskit_node_set_tooltip(ae->node, in_tooltip.utf8().ptr());
	} else {
		accesskit_node_clear_tooltip(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_bounds(const RID &in_id_arg, const Rect2 &in_rect_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_rect rect;
	rect.x0 = in_rect_arg.position.x;
	rect.y0 = in_rect_arg.position.y;
	rect.x1 = in_rect_arg.position.x + in_rect_arg.size.x;
	rect.y1 = in_rect_arg.position.y + in_rect_arg.size.y;
	accesskit_node_set_bounds(ae->node, rect);
}

void AccessibilitySystemAccessKit::update_set_transform(const RID &in_id_arg, const Transform2D &in_transform) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_affine transform = { in_transform.columns[0][0], in_transform.columns[0][1], in_transform.columns[1][0], in_transform.columns[1][1], in_transform.columns[2][0], in_transform.columns[2][1] };
	accesskit_node_set_transform(ae->node, transform);
}

void AccessibilitySystemAccessKit::update_add_child(const RID &in_id_arg, const RID &in_child_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_child_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_child(ae->node, (accesskit_node_id)in_child_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_controls(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_controlled(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_details(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_detail(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_described_by(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_described_by(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_flow_to(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_flow_to(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_labeled_by(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_labelled_by(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_add_related_radio_group(const RID &in_id_arg, const RID &in_related_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_related_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_push_to_radio_group(ae->node, (accesskit_node_id)in_related_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_active_descendant(const RID &in_id_arg, const RID &in_other_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_other_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_active_descendant(ae->node, (accesskit_node_id)in_other_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_next_on_line(const RID &in_id_arg, const RID &in_other_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_other_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_next_on_line(ae->node, (accesskit_node_id)in_other_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_previous_on_line(const RID &in_id_arg, const RID &in_other_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_other_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_previous_on_line(ae->node, (accesskit_node_id)in_other_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_member_of(const RID &in_id_arg, const RID &in_group_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_group_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_member_of(ae->node, (accesskit_node_id)in_group_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_in_page_link_target(const RID &in_id_arg, const RID &in_other_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_other_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_in_page_link_target(ae->node, (accesskit_node_id)in_other_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_error_message(const RID &in_id_arg, const RID &in_other_id) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *other_ae = rid_owner.get_or_null(in_other_id);
	RETURN_IF_NULL(other_ae);
	RETURN_IF(other_ae->window_id != ae->window_id);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_error_message(ae->node, (accesskit_node_id)in_other_id.get_id());
}

void AccessibilitySystemAccessKit::update_set_live(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityLiveMode in_live) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	switch (in_live) {
		case AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_OFF: {
			accesskit_node_set_live(ae->node, ACCESSKIT_LIVE_OFF);
		} break;
		case AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_POLITE: {
			accesskit_node_set_live(ae->node, ACCESSKIT_LIVE_POLITE);
		} break;
		case AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_ASSERTIVE: {
			accesskit_node_set_live(ae->node, ACCESSKIT_LIVE_ASSERTIVE);
		} break;
	}
}

void AccessibilitySystemAccessKit::update_add_action(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityAction in_action_arg, const Callable &in_callable) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	ae->actions[_accessibility_action(in_action_arg)] = in_callable;

	accesskit_node_add_action(ae->node, _accessibility_action(in_action_arg));
}

void AccessibilitySystemAccessKit::update_add_custom_action(const RID &in_id_arg, int in_action_id, const String &in_action_description) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_action_description.is_empty()) {
		accesskit_custom_action *ca = accesskit_custom_action_new(in_action_id);
		accesskit_custom_action_set_description(ca, in_action_description.utf8().ptr());
		accesskit_node_push_custom_action(ae->node, ca);
	} else {
		String cs_name = vformat("Custom Action %d", in_action_id);
		accesskit_custom_action *ca = accesskit_custom_action_new(in_action_id);
		accesskit_custom_action_set_description(ca, cs_name.utf8().ptr());
		accesskit_node_push_custom_action(ae->node, ca);
	}
}

void AccessibilitySystemAccessKit::update_set_table_row_count(const RID &in_id_arg, int in_count) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_row_count(ae->node, in_count);
}

void AccessibilitySystemAccessKit::update_set_table_column_count(const RID &in_id_arg, int in_count) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_column_count(ae->node, in_count);
}

void AccessibilitySystemAccessKit::update_set_table_row_index(const RID &in_id_arg, int in_index) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_row_index(ae->node, in_index);
}

void AccessibilitySystemAccessKit::update_set_table_column_index(const RID &in_id_arg, int in_index) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_column_index(ae->node, in_index);
}

void AccessibilitySystemAccessKit::update_set_table_cell_position(const RID &in_id_arg, int in_row_index_arg, int in_column_index) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_row_index(ae->node, in_row_index_arg);
	accesskit_node_set_column_index(ae->node, in_column_index);
}

void AccessibilitySystemAccessKit::update_set_table_cell_span(const RID &in_id_arg, int in_row_span, int in_column_span) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_row_span(ae->node, in_row_span);
	accesskit_node_set_column_span(ae->node, in_column_span);
}

void AccessibilitySystemAccessKit::update_set_list_item_count(const RID &in_id_arg, int in_size_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_size_of_set(ae->node, in_size_arg);
}

void AccessibilitySystemAccessKit::update_set_list_item_index(const RID &in_id_arg, int in_index) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_position_in_set(ae->node, in_index);
}

void AccessibilitySystemAccessKit::update_set_list_item_level(const RID &in_id_arg, int in_level) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_level(ae->node, in_level);
}

void AccessibilitySystemAccessKit::update_set_list_item_selected(const RID &in_id_arg, bool in_selected) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_selected(ae->node, in_selected);
}

void AccessibilitySystemAccessKit::update_set_list_item_expanded(const RID &in_id_arg, bool in_expanded) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_expanded(ae->node, in_expanded);
}

void AccessibilitySystemAccessKit::update_set_popup_type(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityPopupType in_popup) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	switch (in_popup) {
		case AccessibilitySystemEnums::AccessibilityPopupType::POPUP_MENU: {
			accesskit_node_set_has_popup(ae->node, ACCESSKIT_HAS_POPUP_MENU);
		} break;
		case AccessibilitySystemEnums::AccessibilityPopupType::POPUP_LIST: {
			accesskit_node_set_has_popup(ae->node, ACCESSKIT_HAS_POPUP_LISTBOX);
		} break;
		case AccessibilitySystemEnums::AccessibilityPopupType::POPUP_TREE: {
			accesskit_node_set_has_popup(ae->node, ACCESSKIT_HAS_POPUP_TREE);
		} break;
		case AccessibilitySystemEnums::AccessibilityPopupType::POPUP_DIALOG: {
			accesskit_node_set_has_popup(ae->node, ACCESSKIT_HAS_POPUP_DIALOG);
		} break;
	}
}

void AccessibilitySystemAccessKit::update_set_checked(const RID &in_id_arg, bool in_checekd) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (in_checekd) {
		accesskit_node_set_toggled(ae->node, ACCESSKIT_TOGGLED_TRUE);
	} else {
		accesskit_node_set_toggled(ae->node, ACCESSKIT_TOGGLED_FALSE);
	}
}

void AccessibilitySystemAccessKit::update_set_num_value(const RID &in_id_arg, double in_position) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_numeric_value(ae->node, in_position);
	ae->value = in_position;
}

void AccessibilitySystemAccessKit::update_set_num_range(const RID &in_id_arg, double in_min, double in_max) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_min_numeric_value(ae->node, in_min);
	accesskit_node_set_max_numeric_value(ae->node, in_max);
}

void AccessibilitySystemAccessKit::update_set_num_step(const RID &in_id_arg, double in_step_arg) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_numeric_value_step(ae->node, in_step_arg);
}

void AccessibilitySystemAccessKit::update_set_num_jump(const RID &in_id_arg, double in_jump) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_numeric_value_jump(ae->node, in_jump);
}

void AccessibilitySystemAccessKit::update_set_scroll_x(const RID &in_id_arg, double in_position) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_scroll_x(ae->node, in_position);
}

void AccessibilitySystemAccessKit::update_set_scroll_x_range(const RID &in_id_arg, double in_min, double in_max) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_scroll_x_min(ae->node, in_min);
	accesskit_node_set_scroll_x_max(ae->node, in_max);
}

void AccessibilitySystemAccessKit::update_set_scroll_y(const RID &in_id_arg, double in_position) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_scroll_y(ae->node, in_position);
}

void AccessibilitySystemAccessKit::update_set_scroll_y_range(const RID &in_id_arg, double in_min, double in_max) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_scroll_y_min(ae->node, in_min);
	accesskit_node_set_scroll_y_max(ae->node, in_max);
}

void AccessibilitySystemAccessKit::update_set_text_decorations(const RID &in_id_arg, bool in_underline, bool in_strikethrough, bool in_overline, const Color &in_color) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_color color;
	color.red = in_color.get_r8();
	color.blue = in_color.get_b8();
	color.green = in_color.get_g8();
	color.alpha = in_color.get_a8();

	if (in_underline) {
		accesskit_node_set_underline(ae->node, { ACCESSKIT_TEXT_DECORATION_STYLE_SOLID, color });
	} else {
		accesskit_node_clear_underline(ae->node);
	}
	if (in_overline) {
		accesskit_node_set_overline(ae->node, { ACCESSKIT_TEXT_DECORATION_STYLE_SOLID, color });
	} else {
		accesskit_node_clear_overline(ae->node);
	}
	if (in_strikethrough) {
		accesskit_node_set_strikethrough(ae->node, { ACCESSKIT_TEXT_DECORATION_STYLE_SOLID, color });
	} else {
		accesskit_node_clear_strikethrough(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_text_align(const RID &in_id_arg, HorizontalAlignment in_align) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	switch (in_align) {
		case HORIZONTAL_ALIGNMENT_LEFT: {
			accesskit_node_set_text_align(ae->node, ACCESSKIT_TEXT_ALIGN_LEFT);
		} break;
		case HORIZONTAL_ALIGNMENT_CENTER: {
			accesskit_node_set_text_align(ae->node, ACCESSKIT_TEXT_ALIGN_RIGHT);
		} break;
		case HORIZONTAL_ALIGNMENT_RIGHT: {
			accesskit_node_set_text_align(ae->node, ACCESSKIT_TEXT_ALIGN_CENTER);
		} break;
		case HORIZONTAL_ALIGNMENT_FILL: {
			accesskit_node_set_text_align(ae->node, ACCESSKIT_TEXT_ALIGN_JUSTIFY);
		} break;
	}
}

void AccessibilitySystemAccessKit::update_set_text_selection(const RID &in_id_arg, const RID &in_text_start_id, int in_start_char, const RID &in_text_end_id, int in_end_char) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	AccessibilityElement *start_ae = rid_owner.get_or_null(in_text_start_id);
	RETURN_IF_NULL(start_ae);
	RETURN_IF(start_ae->window_id != ae->window_id);
	AccessibilityElement *end_ae = rid_owner.get_or_null(in_text_end_id);
	RETURN_IF_NULL(end_ae);
	RETURN_IF(end_ae->window_id != ae->window_id);

	int start_pos = in_start_char;
	int end_pos = in_end_char;
	RID start_rid;
	RID end_rid;
	for (const RID &rid : start_ae->children) {
		const AccessibilityElement *child_ae = rid_owner.get_or_null(rid);
		if (child_ae && child_ae->role == ACCESSKIT_ROLE_TEXT_RUN) {
			if (in_start_char >= child_ae->run.x && in_start_char <= child_ae->run.y) {
				start_rid = rid;
				start_pos = in_start_char - child_ae->run.x;
				break;
			}
		}
	}
	for (const RID &rid : end_ae->children) {
		const AccessibilityElement *child_ae = rid_owner.get_or_null(rid);
		if (child_ae && child_ae->role == ACCESSKIT_ROLE_TEXT_RUN) {
			if (in_end_char >= child_ae->run.x && in_end_char <= child_ae->run.y) {
				end_rid = rid;
				end_pos = in_end_char - child_ae->run.x;
				break;
			}
		}
	}
	RETURN_IF(start_rid.is_null() && end_rid.is_null());
	_ensure_node(in_id_arg, ae);

	accesskit_text_selection sel;
	sel.anchor.node = (accesskit_node_id)start_rid.get_id();
	sel.anchor.character_index = start_pos;
	sel.focus.node = (accesskit_node_id)end_rid.get_id();
	sel.focus.character_index = end_pos;
	accesskit_node_set_text_selection(ae->node, sel);
}

void AccessibilitySystemAccessKit::update_set_flag(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityFlags p_flag, bool in_value) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (in_value) {
		ae->flags |= (1ULL << (uint64_t)p_flag);
	} else {
		ae->flags &= ~(1ULL << (uint64_t)p_flag);
	}
	switch (p_flag) {
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN: {
			if (in_value) {
				accesskit_node_set_hidden(ae->node);
			} else {
				accesskit_node_clear_hidden(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_MULTISELECTABLE: {
			if (in_value) {
				accesskit_node_set_multiselectable(ae->node);
			} else {
				accesskit_node_clear_multiselectable(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_REQUIRED: {
			if (in_value) {
				accesskit_node_set_required(ae->node);
			} else {
				accesskit_node_clear_required(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_VISITED: {
			if (in_value) {
				accesskit_node_set_visited(ae->node);
			} else {
				accesskit_node_clear_visited(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_BUSY: {
			if (in_value) {
				accesskit_node_set_busy(ae->node);
			} else {
				accesskit_node_clear_busy(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_MODAL: {
			if (in_value) {
				accesskit_node_set_modal(ae->node);
			} else {
				accesskit_node_clear_modal(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_TOUCH_PASSTHROUGH: {
			if (in_value) {
				accesskit_node_set_touch_transparent(ae->node);
			} else {
				accesskit_node_clear_touch_transparent(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_READONLY: {
			if (in_value) {
				accesskit_node_set_read_only(ae->node);
			} else {
				accesskit_node_clear_read_only(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_DISABLED: {
			if (in_value) {
				accesskit_node_set_disabled(ae->node);
			} else {
				accesskit_node_clear_disabled(ae->node);
			}
		} break;
		case AccessibilitySystemEnums::AccessibilityFlags::FLAG_CLIPS_CHILDREN: {
			if (in_value) {
				accesskit_node_set_clips_children(ae->node);
			} else {
				accesskit_node_clear_clips_children(ae->node);
			}
		} break;
	}
}

void AccessibilitySystemAccessKit::update_set_classname(const RID &in_id_arg, const String &in_classname) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_classname.is_empty()) {
		accesskit_node_set_class_name(ae->node, in_classname.utf8().ptr());
	} else {
		accesskit_node_clear_class_name(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_placeholder(const RID &in_id_arg, const String &in_placeholder) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_placeholder.is_empty()) {
		accesskit_node_set_placeholder(ae->node, in_placeholder.utf8().ptr());
	} else {
		accesskit_node_clear_placeholder(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_language(const RID &in_id_arg, const String &in_language) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_node_set_language(ae->node, in_language.utf8().ptr());
}

void AccessibilitySystemAccessKit::update_set_text_orientation(const RID &in_id_arg, bool in_vertical) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (in_vertical) {
		accesskit_node_set_text_direction(ae->node, ACCESSKIT_TEXT_DIRECTION_TOP_TO_BOTTOM);
	} else {
		accesskit_node_set_text_direction(ae->node, ACCESSKIT_TEXT_DIRECTION_LEFT_TO_RIGHT);
	}
}

void AccessibilitySystemAccessKit::update_set_list_orientation(const RID &in_id_arg, bool in_vertical) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (in_vertical) {
		accesskit_node_set_orientation(ae->node, ACCESSKIT_ORIENTATION_VERTICAL);
	} else {
		accesskit_node_set_orientation(ae->node, ACCESSKIT_ORIENTATION_HORIZONTAL);
	}
}

void AccessibilitySystemAccessKit::update_set_shortcut(const RID &in_id_arg, const String &in_shortcut) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_shortcut.is_empty()) {
		accesskit_node_set_keyboard_shortcut(ae->node, in_shortcut.utf8().ptr());
	} else {
		accesskit_node_clear_keyboard_shortcut(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_url(const RID &in_id_arg, const String &in_url) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_url.is_empty()) {
		accesskit_node_set_url(ae->node, in_url.utf8().ptr());
	} else {
		accesskit_node_clear_url(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_role_description(const RID &in_id_arg, const String &in_description) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_description.is_empty()) {
		accesskit_node_set_role_description(ae->node, in_description.utf8().ptr());
	} else {
		accesskit_node_clear_role_description(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_state_description(const RID &in_id_arg, const String &in_description) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	if (!in_description.is_empty()) {
		accesskit_node_set_state_description(ae->node, in_description.utf8().ptr());
	} else {
		accesskit_node_clear_state_description(ae->node);
	}
}

void AccessibilitySystemAccessKit::update_set_color_value(const RID &in_id_arg, const Color &in_color) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	ae->value = in_color;

	accesskit_color color;
	color.red = in_color.get_r8();
	color.blue = in_color.get_b8();
	color.green = in_color.get_g8();
	color.alpha = in_color.get_a8();

	accesskit_node_set_color_value(ae->node, color);
}

void AccessibilitySystemAccessKit::update_set_background_color(const RID &in_id_arg, const Color &in_color) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_color color;
	color.red = in_color.get_r8();
	color.blue = in_color.get_b8();
	color.green = in_color.get_g8();
	color.alpha = in_color.get_a8();

	accesskit_node_set_background_color(ae->node, color);
}

void AccessibilitySystemAccessKit::update_set_foreground_color(const RID &in_id_arg, const Color &in_color) {
	RETURN_IF_MSG(!in_accessibility_update, "Accessibility updates are only allowed inside the NOTIFICATION_ACCESSIBILITY_UPDATE notification.");

	AccessibilityElement *ae = rid_owner.get_or_null(in_id_arg);
	RETURN_IF_NULL(ae);
	_ensure_node(in_id_arg, ae);

	accesskit_color color;
	color.red = in_color.get_r8();
	color.blue = in_color.get_b8();
	color.green = in_color.get_g8();
	color.alpha = in_color.get_a8();

	accesskit_node_set_foreground_color(ae->node, color);
}

AccessibilitySystem *AccessibilitySystemAccessKit::create_func(Error &out_error_arg) {
	print_verbose("Accessibility: AccessKit driver loaded.");
	out_error_arg = OK;
	return heap_new(AccessibilitySystemAccessKit);
}

AccessibilitySystemAccessKit::AccessibilitySystemAccessKit() {
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_UNKNOWN] = ACCESSKIT_ROLE_UNKNOWN;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_DEFAULT_BUTTON] = ACCESSKIT_ROLE_DEFAULT_BUTTON;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_AUDIO] = ACCESSKIT_ROLE_AUDIO;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_VIDEO] = ACCESSKIT_ROLE_VIDEO;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_STATIC_TEXT] = ACCESSKIT_ROLE_LABEL;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER] = ACCESSKIT_ROLE_GENERIC_CONTAINER;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_PANEL] = ACCESSKIT_ROLE_PANE;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON] = ACCESSKIT_ROLE_BUTTON;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_LINK] = ACCESSKIT_ROLE_LINK;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_CHECK_BOX] = ACCESSKIT_ROLE_CHECK_BOX;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_RADIO_BUTTON] = ACCESSKIT_ROLE_RADIO_BUTTON;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_CHECK_BUTTON] = ACCESSKIT_ROLE_SWITCH;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_SCROLL_BAR] = ACCESSKIT_ROLE_SCROLL_BAR;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_SCROLL_VIEW] = ACCESSKIT_ROLE_SCROLL_VIEW;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_SPLITTER] = ACCESSKIT_ROLE_SPLITTER;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_SLIDER] = ACCESSKIT_ROLE_SLIDER;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_SPIN_BUTTON] = ACCESSKIT_ROLE_SPIN_BUTTON;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_PROGRESS_INDICATOR] = ACCESSKIT_ROLE_PROGRESS_INDICATOR;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TEXT_FIELD] = ACCESSKIT_ROLE_TEXT_INPUT;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MULTILINE_TEXT_FIELD] = ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_COLOR_PICKER] = ACCESSKIT_ROLE_COLOR_WELL;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TABLE] = ACCESSKIT_ROLE_TABLE;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_CELL] = ACCESSKIT_ROLE_CELL;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_ROW] = ACCESSKIT_ROLE_ROW;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_ROW_GROUP] = ACCESSKIT_ROLE_ROW_GROUP;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_ROW_HEADER] = ACCESSKIT_ROLE_ROW_HEADER;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_COLUMN_HEADER] = ACCESSKIT_ROLE_COLUMN_HEADER;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TREE] = ACCESSKIT_ROLE_TREE;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TREE_ITEM] = ACCESSKIT_ROLE_TREE_ITEM;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST] = ACCESSKIT_ROLE_LIST;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_ITEM] = ACCESSKIT_ROLE_LIST_ITEM;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX] = ACCESSKIT_ROLE_LIST_BOX;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX_OPTION] = ACCESSKIT_ROLE_LIST_BOX_OPTION;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB_BAR] = ACCESSKIT_ROLE_TAB_LIST;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB] = ACCESSKIT_ROLE_TAB;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB_PANEL] = ACCESSKIT_ROLE_TAB_PANEL;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_BAR] = ACCESSKIT_ROLE_MENU_BAR;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU] = ACCESSKIT_ROLE_MENU;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM] = ACCESSKIT_ROLE_MENU_ITEM;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_CHECK_BOX] = ACCESSKIT_ROLE_MENU_ITEM_CHECK_BOX;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_RADIO] = ACCESSKIT_ROLE_MENU_ITEM_RADIO;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_IMAGE] = ACCESSKIT_ROLE_IMAGE;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_WINDOW] = ACCESSKIT_ROLE_WINDOW;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TITLE_BAR] = ACCESSKIT_ROLE_TITLE_BAR;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_DIALOG] = ACCESSKIT_ROLE_DIALOG;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TOOLTIP] = ACCESSKIT_ROLE_TOOLTIP;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_REGION] = ACCESSKIT_ROLE_REGION;
	role_map[AccessibilitySystemEnums::AccessibilityRole::ROLE_TEXT_RUN] = ACCESSKIT_ROLE_TEXT_RUN;

	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK] = ACCESSKIT_ACTION_CLICK;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS] = ACCESSKIT_ACTION_FOCUS;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR] = ACCESSKIT_ACTION_BLUR;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_COLLAPSE] = ACCESSKIT_ACTION_COLLAPSE;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_EXPAND] = ACCESSKIT_ACTION_EXPAND;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_DECREMENT] = ACCESSKIT_ACTION_DECREMENT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_INCREMENT] = ACCESSKIT_ACTION_INCREMENT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_HIDE_TOOLTIP] = ACCESSKIT_ACTION_HIDE_TOOLTIP;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_TOOLTIP] = ACCESSKIT_ACTION_SHOW_TOOLTIP;
	//action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_INVALIDATE_TREE] = ACCESSKIT_ACTION_INVALIDATE_TREE;
	//action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_LOAD_INLINE_TEXT_BOXES] = ACCESSKIT_ACTION_LOAD_INLINE_TEXT_BOXES;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_TEXT_SELECTION] = ACCESSKIT_ACTION_SET_TEXT_SELECTION;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_REPLACE_SELECTED_TEXT] = ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_BACKWARD] = ACCESSKIT_ACTION_SCROLL_UP;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_DOWN] = ACCESSKIT_ACTION_SCROLL_DOWN;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_FORWARD] = ACCESSKIT_ACTION_SCROLL_DOWN;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_LEFT] = ACCESSKIT_ACTION_SCROLL_LEFT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_RIGHT] = ACCESSKIT_ACTION_SCROLL_RIGHT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_UP] = ACCESSKIT_ACTION_SCROLL_UP;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW] = ACCESSKIT_ACTION_SCROLL_INTO_VIEW;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_TO_POINT] = ACCESSKIT_ACTION_SCROLL_TO_POINT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_SCROLL_OFFSET] = ACCESSKIT_ACTION_SET_SCROLL_OFFSET;
	//action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_SEQUENTIAL_FOCUS_NAVIGATION_STARTING_POINT] = ACCESSKIT_ACTION_SET_SEQUENTIAL_FOCUS_NAVIGATION_STARTING_POINT;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE] = ACCESSKIT_ACTION_SET_VALUE;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU] = ACCESSKIT_ACTION_SHOW_CONTEXT_MENU;
	action_map[AccessibilitySystemEnums::AccessibilityAction::ACTION_CUSTOM] = ACCESSKIT_ACTION_CUSTOM_ACTION;
}

AccessibilitySystemAccessKit::~AccessibilitySystemAccessKit() {}

void AccessibilitySystemAccessKit::register_create_func() {
	register_create_function("accesskit", create_func);
}

#endif // ACCESSKIT_ENABLED
