/**************************************************************************/
/*  floating_docks.cpp                                                    */

#include "floating_docks.h"

#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

namespace {

constexpr int RAIL_BUTTON = 40;
constexpr int RAIL_PADDING = 6;
constexpr int EDGE_GAP = 10;
constexpr int CARD_WIDTH = 330;
// The card starts below the scene tab row and a one-row toolbar, with a gap, so it floats over the viewport.
constexpr int CARD_TOP = 86;
constexpr int CARD_ICON = 16;
constexpr int CARD_BUTTON = 28;

enum MenuItem {
	MENU_WINDOW,
	MENU_CLOSE,
};

} //namespace

int FloatingDocks::_find(const EditorDock *p_dock) const {
	for (uint32_t i = 0; i < cards.size(); i++) {
		if (cards[i].dock == p_dock) {
			return i;
		}
	}
	return -1;
}

void FloatingDocks::_set_shown(const Card &p_card, bool p_shown) {
	p_card.panel->set_visible(p_shown);
	p_card.rail_button->set_pressed_no_signal(p_shown);
}

void FloatingDocks::_rail_toggled(bool p_pressed, EditorDock *p_dock) {
	const int index = _find(p_dock);
	ERR_FAIL_COND(index < 0);
	if (p_pressed) {
		show_dock(p_dock);
	} else {
		_set_shown(cards[index], false);
	}
	EditorNode::get_singleton()->save_editor_layout_delayed();
}

void FloatingDocks::_menu_selected(int p_id, EditorDock *p_dock) {
	EditorDockManager *manager = EditorDockManager::get_singleton();
	switch (p_id) {
		case MENU_WINDOW: {
			manager->make_dock_floating(p_dock);
		} break;
		case MENU_CLOSE: {
			manager->close_dock(p_dock);
		} break;
	}
}

void FloatingDocks::_update_menu(PopupMenu *p_popup, const EditorDock *p_dock) {
	// Whether windows work is only known once the editor exists, so this runs when the menu opens.
	const bool window_ok = EditorNode::get_singleton()->is_multi_window_enabled() && (p_dock->get_available_layouts() & EditorDock::DOCK_LAYOUT_FLOATING);
	p_popup->set_item_disabled(MENU_WINDOW, !window_ok);
	p_popup->set_item_disabled(MENU_CLOSE, !(p_dock->is_global() || p_dock->is_closable()));
}

void FloatingDocks::_pin(EditorDock *p_dock) {
	EditorDockManager::get_singleton()->pin_dock(p_dock);
}

void FloatingDocks::_update_theme_parts() {
	const Ref<Texture2D> fallback = get_editor_theme_icon(SNAME("Window"));
	const Callable fetch = callable_mp((Control *)this, &Control::get_editor_theme_icon);
	for (const Card &card : cards) {
		Ref<Texture2D> icon = card.dock->get_effective_icon(fetch);
		if (icon.is_null()) {
			icon = fallback;
		}
		card.icon->set_texture(icon);
		card.rail_button->set_button_icon(icon);
		card.pin_button->set_button_icon(get_editor_theme_icon(SNAME("Pin")));
		card.menu->set_button_icon(get_editor_theme_icon(SNAME("GuiEllipsis")));
	}
}

void FloatingDocks::_update_rail() {
	rail->set_visible(!cards.is_empty());
}

Control *FloatingDocks::add_dock(EditorDock *p_dock, bool p_right) {
	ERR_FAIL_COND_V(_find(p_dock) >= 0, nullptr);

	Card card;
	card.dock = p_dock;
	card.right = p_right;

	card.panel = memnew(PanelContainer);
	card.panel->set_theme_type_variation("DockCard");
	card.panel->set_visible(false);
	card.panel->set_clip_contents(true);
	card.panel->set_anchor_and_offset(SIDE_TOP, 0, EDSCALE_RND(CARD_TOP));
	card.panel->set_anchor_and_offset(SIDE_BOTTOM, 1, -EDSCALE_RND(EDGE_GAP));
	if (p_right) {
		card.panel->set_anchor_and_offset(SIDE_LEFT, 1, -EDSCALE_RND(CARD_WIDTH + EDGE_GAP));
		card.panel->set_anchor_and_offset(SIDE_RIGHT, 1, -EDSCALE_RND(EDGE_GAP));
		card.panel->set_h_grow_direction(GROW_DIRECTION_BEGIN);
	} else {
		const int left = EDGE_GAP + RAIL_BUTTON + 2 * RAIL_PADDING + EDGE_GAP;
		card.panel->set_anchor_and_offset(SIDE_LEFT, 0, EDSCALE_RND(left));
		card.panel->set_anchor_and_offset(SIDE_RIGHT, 0, EDSCALE_RND(left + CARD_WIDTH));
	}
	add_child(card.panel);

	VBoxContainer *column = memnew(VBoxContainer);
	column->add_theme_constant_override("separation", 0);
	card.panel->add_child(column);

	PanelContainer *header = memnew(PanelContainer);
	header->set_theme_type_variation("DockCardHeader");
	column->add_child(header);
	HBoxContainer *row = memnew(HBoxContainer);
	header->add_child(row);

	card.icon = memnew(TextureRect);
	card.icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	card.icon->set_custom_minimum_size(Size2(EDSCALE_RND(CARD_ICON), 0));
	row->add_child(card.icon);

	Label *title = memnew(Label);
	title->set_theme_type_variation("DockCardTitle");
	title->set_text(p_dock->get_display_title());
	title->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	title->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(title);

	card.pin_button = memnew(Button);
	card.pin_button->set_theme_type_variation("DockCardButton");
	card.pin_button->set_tooltip_text(TTR("Pin to the side"));
	card.pin_button->set_custom_minimum_size(Size2(EDSCALE_RND(CARD_BUTTON), EDSCALE_RND(CARD_BUTTON)));
	card.pin_button->connect(SceneStringName(pressed), callable_mp(this, &FloatingDocks::_pin).bind(p_dock));
	row->add_child(card.pin_button);

	card.menu = memnew(MenuButton);
	card.menu->set_theme_type_variation("DockCardMenu");
	card.menu->set_flat(true);
	card.menu->set_custom_minimum_size(Size2(EDSCALE_RND(CARD_BUTTON), EDSCALE_RND(CARD_BUTTON)));
	PopupMenu *popup = card.menu->get_popup();
	popup->add_item(TTR("Open in a window"), MENU_WINDOW);
	popup->add_item(TTR("Close"), MENU_CLOSE);
	popup->connect("about_to_popup", callable_mp(this, &FloatingDocks::_update_menu).bind(popup, p_dock));
	popup->connect(SceneStringName(id_pressed), callable_mp(this, &FloatingDocks::_menu_selected).bind(p_dock));
	row->add_child(card.menu);

	card.content = memnew(MarginContainer);
	card.content->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(card.content);

	card.rail_button = memnew(Button);
	card.rail_button->set_theme_type_variation("DockRailButton");
	card.rail_button->set_toggle_mode(true);
	card.rail_button->set_tooltip_text(p_dock->get_display_title());
	card.rail_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	card.rail_button->set_custom_minimum_size(Size2(EDSCALE_RND(RAIL_BUTTON), EDSCALE_RND(RAIL_BUTTON)));
	card.rail_button->connect(SceneStringName(toggled), callable_mp(this, &FloatingDocks::_rail_toggled).bind(p_dock));
	rail_buttons->add_child(card.rail_button);

	cards.push_back(card);
	_update_theme_parts();
	_update_rail();
	return card.content;
}

void FloatingDocks::remove_dock(const EditorDock *p_dock) {
	const int index = _find(p_dock);
	ERR_FAIL_COND(index < 0);

	Card &card = cards[index];
	rail_buttons->remove_child(card.rail_button);
	card.rail_button->queue_destroy();
	remove_child(card.panel);
	card.panel->queue_destroy();
	cards.remove_at(index);
	_update_rail();
}

void FloatingDocks::show_dock(const EditorDock *p_dock) {
	const int index = _find(p_dock);
	ERR_FAIL_COND(index < 0);

	for (const Card &card : cards) {
		if (card.right == cards[index].right) {
			_set_shown(card, card.dock == p_dock);
		}
	}
}

bool FloatingDocks::is_dock_shown(const EditorDock *p_dock) const {
	const int index = _find(p_dock);
	return index >= 0 && cards[index].panel->is_visible();
}

void FloatingDocks::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme_parts();
		} break;
	}
}

FloatingDocks::FloatingDocks() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);

	rail = memnew(PanelContainer);
	rail->set_theme_type_variation("DockRail");
	rail->set_visible(false);
	rail->set_anchors_and_offsets_preset(PRESET_CENTER_LEFT, PRESET_MODE_MINSIZE, EDSCALE_RND(EDGE_GAP));
	rail->set_v_grow_direction(GROW_DIRECTION_BOTH);
	// Center the rail in the viewport, which starts where the cards start.
	rail->set_offset(SIDE_TOP, EDSCALE_RND(CARD_TOP) / 2);
	rail->set_offset(SIDE_BOTTOM, EDSCALE_RND(CARD_TOP) / 2);
	add_child(rail);

	rail_buttons = memnew(VBoxContainer);
	rail_buttons->add_theme_constant_override("separation", EDSCALE_RND(4));
	rail->add_child(rail_buttons);
}
