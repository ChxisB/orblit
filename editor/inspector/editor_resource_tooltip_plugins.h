/**************************************************************************/
/*  editor_resource_tooltip_plugins.h                                     */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "scene/ui/control.h"

class Texture2D;
class TextureRect;
class VBoxContainer;

class EditorResourceTooltipPlugin : public RefCounted {
	ORBLIT_CLASS(EditorResourceTooltipPlugin, RefCounted);

	void _thumbnail_ready(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, ObjectID in_trect_id);

protected:
	static void register_members();

	ORBLIT_VIRTUAL1RC(bool, _handles, String)
	ORBLIT_VIRTUAL3RC(Control *, _make_tooltip_for_path, String, Dictionary, Control *)

public:
	static VBoxContainer *make_default_tooltip(const String &in_resource_path);
	void request_thumbnail(const String &in_path, TextureRect *in_for_control) const;

	virtual bool handles(const String &in_resource_type) const;
	virtual Control *make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const;
};

class EditorTextureTooltipPlugin : public EditorResourceTooltipPlugin {
	ORBLIT_CLASS(EditorTextureTooltipPlugin, EditorResourceTooltipPlugin);

public:
	virtual bool handles(const String &in_resource_type) const override;
	virtual Control *make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const override;
};

class EditorAudioStreamTooltipPlugin : public EditorResourceTooltipPlugin {
	ORBLIT_CLASS(EditorAudioStreamTooltipPlugin, EditorResourceTooltipPlugin);

public:
	virtual bool handles(const String &in_resource_type) const override;
	virtual Control *make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const override;
};
