/**************************************************************************/
/*  status_indicator.h                                                    */

#pragma once

#include "scene/resources/texture.h"
#include "scene/stage/entity.h"
#include "systems/display/display_system_enums.h"

class StatusIndicator : public Entity {
	ORBLIT_CLASS(StatusIndicator, Entity);

	Ref<Texture2D> icon;
	String tooltip;
	bool visible = true;
	DisplaySystemEnums::IndicatorID iid = DisplaySystemEnums::INVALID_INDICATOR_ID;
	EntityPath menu;

protected:
	void _notification(int in_what);
	static void register_members();

	void _callback(MouseButton in_index, const Point2i &in_pos_arg);

public:
	void set_icon(const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_icon() const;

	void set_tooltip(const String &in_tooltip);
	String get_tooltip() const;

	void set_menu(const EntityPath &in_menu);
	EntityPath get_menu() const;

	void set_visible(bool in_visible);
	bool is_visible() const;

	Rect2 get_rect() const;
};
