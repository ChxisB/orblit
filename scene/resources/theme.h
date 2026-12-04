/**************************************************************************/
/*  theme.h                                                               */

#pragma once

#include "core/io/resource.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/resources/font.h"
#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"

class Theme : public Resource {
	ORBLIT_CLASS(Theme, Resource);
	RES_BASE_EXTENSION("theme");

#ifdef TOOLS_ENABLED
	friend class ThemeItemImportTree;
	friend class ThemeItemEditorDialog;
	friend class ThemeTypeEditor;
#endif

public:
	using ThemeIconMap = HashMap<StringName, Ref<Texture2D>>;
	using ThemeStyleMap = HashMap<StringName, Ref<StyleBox>>;
	using ThemeFontMap = HashMap<StringName, Ref<Font>>;
	using ThemeFontSizeMap = HashMap<StringName, int>;
	using ThemeColorMap = HashMap<StringName, Color>;
	using ThemeConstantMap = HashMap<StringName, int>;
	using ThemeSoundMap = HashMap<StringName, Ref<AudioStream>>;

	enum DataType {
		DATA_TYPE_COLOR,
		DATA_TYPE_CONSTANT,
		DATA_TYPE_FONT,
		DATA_TYPE_FONT_SIZE,
		DATA_TYPE_ICON,
		DATA_TYPE_STYLEBOX,
		DATA_TYPE_SOUND,
		DATA_TYPE_MAX
	};

private:
	bool no_change_propagation = false;

	void _emit_theme_changed(bool in_notify_list_changed = false);

	Vector<String> _get_icon_list(const String &in_theme_type) const;
	Vector<String> _get_icon_type_list() const;
	Vector<String> _get_stylebox_list(const String &in_theme_type) const;
	Vector<String> _get_stylebox_type_list() const;
	Vector<String> _get_font_list(const String &in_theme_type) const;
	Vector<String> _get_font_type_list() const;
	Vector<String> _get_font_size_list(const String &in_theme_type) const;
	Vector<String> _get_font_size_type_list() const;
	Vector<String> _get_color_list(const String &in_theme_type) const;
	Vector<String> _get_color_type_list() const;
	Vector<String> _get_constant_list(const String &in_theme_type) const;
	Vector<String> _get_constant_type_list() const;
	Vector<String> _get_sound_list(const String &in_theme_type) const;
	Vector<String> _get_sound_type_list() const;

	Vector<String> _get_theme_item_list(DataType in_data_type, const String &in_theme_type) const;
	Vector<String> _get_theme_item_type_list(DataType in_data_type) const;

	Vector<String> _get_type_variation_list(const StringName &in_theme_type) const;
	Vector<String> _get_type_list() const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	// Default values configurable for each individual theme.
	float default_base_scale = 0.0;
	Ref<Font> default_font;
	int default_font_size = -1;

	HashMap<StringName, ThemeIconMap> icon_map;
	HashMap<StringName, ThemeStyleMap> style_map;
	HashMap<StringName, ThemeFontMap> font_map;
	HashMap<StringName, ThemeFontSizeMap> font_size_map;
	HashMap<StringName, ThemeColorMap> color_map;
	HashMap<StringName, ThemeConstantMap> constant_map;
	HashMap<StringName, ThemeSoundMap> sound_map;
	HashMap<StringName, StringName> variation_map;
	HashMap<StringName, List<StringName>> variation_base_map;

	static void register_members();

	void _freeze_change_propagation();
	void _unfreeze_and_propagate_changes();

	virtual void reset_state() override;

public:
	static bool is_valid_type_name(const String &in_name_arg);
	static bool is_valid_item_name(const String &in_name_arg);
	static String validate_type_name(const String &in_name_arg);

	void set_default_base_scale(float in_base_scale);
	float get_default_base_scale() const;
	bool has_default_base_scale() const;

	void set_default_font(const Ref<Font> &in_default_font);
	Ref<Font> get_default_font() const;
	bool has_default_font() const;

	void set_default_font_size(int in_font_size);
	int get_default_font_size() const;
	bool has_default_font_size() const;

	void set_icon(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<Texture2D> &in_icon);
	virtual Ref<Texture2D> get_icon(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_icon(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_icon_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_icon(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_icon(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_icon_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_icon_type(const StringName &in_theme_type);
	void remove_icon_type(const StringName &in_theme_type);
	void rename_icon_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_icon_type_list(List<StringName> *in_list_arg) const;

	void set_stylebox(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<StyleBox> &in_style);
	virtual Ref<StyleBox> get_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_stylebox_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_stylebox(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_stylebox(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_stylebox_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_stylebox_type(const StringName &in_theme_type);
	void remove_stylebox_type(const StringName &in_theme_type);
	void rename_stylebox_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_stylebox_type_list(List<StringName> *in_list_arg) const;

	void set_font(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<Font> &in_font);
	virtual Ref<Font> get_font(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font_no_default(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_font(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_font(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_font_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_font_type(const StringName &in_theme_type);
	void remove_font_type(const StringName &in_theme_type);
	void rename_font_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_font_type_list(List<StringName> *in_list_arg) const;

	void set_font_size(const StringName &in_name_arg, const StringName &in_theme_type, int in_font_size);
	virtual int get_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font_size_no_default(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_font_size_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_font_size(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_font_size(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_font_size_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_font_size_type(const StringName &in_theme_type);
	void remove_font_size_type(const StringName &in_theme_type);
	void rename_font_size_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_font_size_type_list(List<StringName> *in_list_arg) const;

	void set_color(const StringName &in_name_arg, const StringName &in_theme_type, const Color &in_color);
	virtual Color get_color(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_color(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_color_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_color(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_color(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_color_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_color_type(const StringName &in_theme_type);
	void remove_color_type(const StringName &in_theme_type);
	void rename_color_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_color_type_list(List<StringName> *in_list_arg) const;

	void set_constant(const StringName &in_name_arg, const StringName &in_theme_type, int in_constant);
	virtual int get_constant(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_constant(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_constant_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_constant(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_constant(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_constant_list(const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_constant_type(const StringName &in_theme_type);
	void remove_constant_type(const StringName &in_theme_type);
	void rename_constant_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_constant_type_list(List<StringName> *in_list_arg) const;

	void set_sound(const StringName &in_name_arg, const StringName &in_theme_type, const Ref<AudioStream> &in_sound);
	Ref<AudioStream> get_sound(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_sound(const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_sound_nocheck(const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_sound(const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_sound(const StringName &in_name_arg, const StringName &in_theme_type);
	void get_sound_list(StringName in_theme_type, List<StringName> *in_list_arg) const;
	void add_sound_type(const StringName &in_theme_type);
	void remove_sound_type(const StringName &in_theme_type);
	void rename_sound_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_sound_type_list(List<StringName> *in_list_arg) const;

	void set_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type, const Variant &in_value);
	Variant get_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const;
	bool has_theme_item_nocheck(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const;
	void rename_theme_item(DataType in_data_type, const StringName &in_old_name, const StringName &in_name_arg, const StringName &in_theme_type);
	void clear_theme_item(DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type);
	void get_theme_item_list(DataType in_data_type, const StringName &in_theme_type, List<StringName> *in_list_arg) const;
	void add_theme_item_type(DataType in_data_type, const StringName &in_theme_type);
	void remove_theme_item_type(DataType in_data_type, const StringName &in_theme_type);
	void rename_theme_item_type(DataType in_data_type, const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_theme_item_type_list(DataType in_data_type, List<StringName> *in_list_arg) const;

	void set_type_variation(const StringName &in_theme_type, const StringName &in_base_type);
	bool is_type_variation(const StringName &in_theme_type, const StringName &in_base_type) const;
	void clear_type_variation(const StringName &in_theme_type);
	StringName get_type_variation_base(const StringName &in_theme_type) const;
	void get_type_variation_list(const StringName &in_base_type, List<StringName> *in_list_arg) const;

	void add_type(const StringName &in_theme_type);
	void remove_type(const StringName &in_theme_type);
	void rename_type(const StringName &in_old_theme_type, const StringName &in_theme_type);
	void get_type_list(List<StringName> *in_list_arg) const;
	void get_type_dependencies(const StringName &in_base_type, const StringName &in_type_variant, Vector<StringName> &out_result);

	void merge_with(const Ref<Theme> &in_other);
	void clear();

	Theme();
	~Theme();
};

DECLARE_VARIANT_ENUM(Theme::DataType);
