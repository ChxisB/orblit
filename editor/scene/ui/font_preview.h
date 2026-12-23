/**************************************************************************/
/*  font_preview.h                                                        */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "scene/resources/font.h"
#include "scene/ui/control.h"

// The picture at the top of a font's inspector: its name, then a few glyphs it has.
class FontPreview : public Control {
	ORBLIT_CLASS(FontPreview, Control);

	Ref<Font> shown_font;

	void _draw_preview();
	[[nodiscard]] String _title() const;
	[[nodiscard]] String _sample() const;
	void _release_font();

protected:
	void _notification(int in_what);

public:
	[[nodiscard]] virtual Size2 get_minimum_size() const override;
	void set_data(const Ref<Font> &in_font);

	FontPreview();
};

class EditorInspectorPluginFontPreview : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginFontPreview, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};
