/**************************************************************************/
/*  theme_db.h                                                            */

#pragma once

#include "core/object/ref_counted.h"
#include "scene/resources/theme.h"

#include <functional>

class Font;
class Entity;
class AudioStream;
class StyleBox;
class Texture2D;
class ThemeContext;

// Macros for binding theme items of this class. This information is used for the documentation, theme
// overrides, etc. This is also the basis for theme cache.

#define BIND_THEME_ITEM(m_data_type, m_class, m_prop) \
	ThemeDB::get_singleton()->bind_class_item(m_data_type, get_static_class_name(), #m_prop, #m_prop, \
			[](Entity *in_instance, const StringName &in_item_name, const StringName &in_type_name) { \
				m_class *in_cast = Object::cast_to<m_class>(in_instance); \
				in_cast->theme_cache.m_prop = in_cast->get_theme_item(m_data_type, in_item_name, in_type_name); \
			})

#define BIND_THEME_ITEM_CUSTOM(m_data_type, m_class, m_prop, m_item_name) \
	ThemeDB::get_singleton()->bind_class_item(m_data_type, get_static_class_name(), #m_prop, m_item_name, \
			[](Entity *in_instance, const StringName &in_item_name, const StringName &in_type_name) { \
				m_class *in_cast = Object::cast_to<m_class>(in_instance); \
				in_cast->theme_cache.m_prop = in_cast->get_theme_item(m_data_type, in_item_name, in_type_name); \
			})

// Macro for binding theme items used by this class, but defined/binded by other classes. This is primarily used for
// the theme cache. Can also be used to list such items in documentation.

#define BIND_THEME_ITEM_EXT(m_data_type, m_class, m_prop, m_item_name, m_type_name) \
	ThemeDB::get_singleton()->bind_class_external_item(m_data_type, get_static_class_name(), #m_prop, m_item_name, m_type_name, \
			[](Entity *in_instance, const StringName &in_item_name, const StringName &in_type_name) { \
				m_class *in_cast = Object::cast_to<m_class>(in_instance); \
				in_cast->theme_cache.m_prop = in_cast->get_theme_item(m_data_type, in_item_name, in_type_name); \
			})

class ThemeDB : public Object {
	ORBLIT_CLASS(ThemeDB, Object);

	static ThemeDB *singleton;

	// Global Theme resources used by the default theme context.

	Ref<Theme> default_theme;
	Ref<Theme> project_theme;

	// Universal default values, final fallback for every theme.

	float fallback_base_scale = 1.0;
	Ref<Font> fallback_font;
	int fallback_font_size = 16;
	Ref<Texture2D> fallback_icon;
	Ref<StyleBox> fallback_stylebox;
	Ref<AudioStream> fallback_sound;

	// Global theme contexts used to scope global Theme resources.

	ThemeContext *default_theme_context = nullptr;
	HashMap<Entity *, ThemeContext *> theme_contexts;

	void _propagate_theme_context(Entity *in_from_node, ThemeContext *in_context_arg);
	void _init_default_theme_context();
	void _finalize_theme_contexts();

	// Binding of theme items to Entity classes.

public:
	typedef std::function<void(Entity *, const StringName &, const StringName &)> ThemeItemSetter;

	struct ThemeItemBind {
		Theme::DataType data_type;
		StringName class_name;
		StringName item_name;
		StringName type_name;
		bool external = false;

		ThemeItemSetter setter;

		struct SortByType {
			_FORCE_INLINE_ bool operator()(const ThemeItemBind &l, const ThemeItemBind &r) const {
				return l.data_type < r.data_type;
			}
		};
	};

private:
	HashMap<StringName, HashMap<StringName, ThemeItemBind>> theme_item_binds;
	HashMap<StringName, List<ThemeItemBind>> theme_item_binds_list; // Used for listing purposes.

	void _sort_theme_items();

protected:
	static void register_members();

public:
	void initialize_theme();
	void initialize_theme_noproject();
	void finalize_theme();

	// Global Theme resources.

	void set_default_theme(const Ref<Theme> &in_default);
	Ref<Theme> get_default_theme();

	void set_project_theme(const Ref<Theme> &in_project_default);
	Ref<Theme> get_project_theme();

	// Universal fallback values.

	void set_fallback_base_scale(float in_base_scale);
	float get_fallback_base_scale();

	void set_fallback_font(const Ref<Font> &in_font);
	Ref<Font> get_fallback_font();

	void set_fallback_font_size(int in_font_size);
	int get_fallback_font_size();

	void set_fallback_icon(const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_fallback_icon();

	void set_fallback_stylebox(const Ref<StyleBox> &in_stylebox);
	Ref<StyleBox> get_fallback_stylebox();

	void set_fallback_sound(const Ref<AudioStream> &in_sound);
	Ref<AudioStream> get_fallback_sound();

	void get_native_type_dependencies(const StringName &in_base_type, Vector<StringName> &out_result);

	// Global theme contexts.

	ThemeContext *create_theme_context(Entity *in_node_arg, Vector<Ref<Theme>> &in_themes);
	void destroy_theme_context(Entity *in_node_arg);

	ThemeContext *get_theme_context(Entity *in_node_arg) const;
	ThemeContext *get_default_theme_context() const;
	ThemeContext *get_nearest_theme_context(Entity *in_for_node) const;

	// Theme item binding.

	void bind_class_item(Theme::DataType in_data_type, const StringName &in_class_name, const StringName &in_prop_name, const StringName &in_item_name, ThemeItemSetter in_setter);
	void bind_class_external_item(Theme::DataType in_data_type, const StringName &in_class_name, const StringName &in_prop_name, const StringName &in_item_name, const StringName &in_type_name, ThemeItemSetter in_setter);
	void update_class_instance_items(Entity *in_instance);

	void get_class_list(HashSet<StringName> &out_list) const;
	void get_class_items(const StringName &in_class_name, List<ThemeItemBind> *out_list, bool in_include_inherited = false, Theme::DataType in_filter_type = Theme::DATA_TYPE_MAX);

	// Memory management, reference, and initialization.

	static ThemeDB *get_singleton();
	ThemeDB();
	~ThemeDB();
};

class ThemeContext : public Object {
	ORBLIT_CLASS(ThemeContext, Object);

	friend class ThemeDB;

	Entity *node = nullptr;
	ThemeContext *parent = nullptr;

	// Themes are stacked in the order of relevance, for easy iteration.
	// This means that the first theme is the one you should check first,
	// and the last theme is the fallback theme where every lookup ends.
	Vector<Ref<Theme>> themes;

	void _emit_changed();

protected:
	static void register_members();

public:
	void set_themes(Vector<Ref<Theme>> &in_themes);
	const Vector<Ref<Theme>> get_themes() const;
	Ref<Theme> get_fallback_theme() const;
};
