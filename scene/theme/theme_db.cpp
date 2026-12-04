/**************************************************************************/
/*  theme_db.cpp                                                          */

#include "theme_db.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "scene/resources/font.h"
#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"
#include "scene/stage/entity.h"
#include "scene/stage/window.h"
#include "scene/theme/default_theme.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

// Default engine theme creation and configuration.

void ThemeDB::initialize_theme() {
	// Default theme-related project settings.

	// Allow creating the default theme at a different scale to suit higher/lower base resolutions.
	float default_theme_scale = DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "gui/theme/default_theme_scale", PROPERTY_HINT_RANGE, "0.5,8,0.01", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), 1.0);

	String project_theme_path = DEFINE_PROJECT_SETTING_RESTART_BASIC(PropertyInfo(Variant::STRING, "gui/theme/custom", PROPERTY_HINT_FILE, "*.ores,*.oresb,*.theme", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), "");
	String project_font_path = DEFINE_PROJECT_SETTING_RESTART_BASIC(PropertyInfo(Variant::STRING, "gui/theme/custom_font", PROPERTY_HINT_FILE, "*.ores,*.oresb,*.otf,*.ttf,*.woff,*.woff2,*.fnt,*.font,*.pfb,*.pfm", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), "");

	TextSystem::FontAntialiasing font_antialiasing = (TextSystem::FontAntialiasing)(int)GET_PROJECT_SETTING("gui/theme/default_font_antialiasing");
	TextSystem::Hinting font_hinting = (TextSystem::Hinting)(int)GET_PROJECT_SETTING("gui/theme/default_font_hinting");
	TextSystem::SubpixelPositioning font_subpixel_positioning = (TextSystem::SubpixelPositioning)(int)GET_PROJECT_SETTING("gui/theme/default_font_subpixel_positioning");

	const bool font_msdf = GET_PROJECT_SETTING("gui/theme/default_font_multichannel_signed_distance_field");
	const bool font_generate_mipmaps = GET_PROJECT_SETTING("gui/theme/default_font_generate_mipmaps");

	// Attempt to load custom project theme and font.

	if (!project_theme_path.is_empty()) {
		Ref<Theme> theme = ResourceLoader::load(project_theme_path);
		if (theme.is_valid()) {
			set_project_theme(theme);
		} else {
			PRINT_ERROR("Error loading custom project theme '" + project_theme_path + "'");
		}
	}

	Ref<Font> project_font;
	if (!project_font_path.is_empty()) {
		project_font = ResourceLoader::load(project_font_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		if (project_font.is_valid()) {
			set_fallback_font(project_font);
		} else {
			PRINT_ERROR("Error loading custom project font '" + project_font_path + "'");
		}
	}

	// Always generate the default theme to serve as a fallback for all required theme definitions.

	if (RenderingSystem::get_singleton()) {
		DefaultThemeOptions options;
		options.scale = default_theme_scale;
		options.font = project_font;
		options.subpixel_positioning = font_subpixel_positioning;
		options.hinting = font_hinting;
		options.antialiasing = font_antialiasing;
		options.msdf = font_msdf;
		options.generate_mipmaps = font_generate_mipmaps;
		install_default_theme(options);
	}

	_init_default_theme_context();
}

void ThemeDB::initialize_theme_noproject() {
	if (RenderingSystem::get_singleton()) {
		install_default_theme(DefaultThemeOptions());
	}

	_init_default_theme_context();
}

void ThemeDB::finalize_theme() {
	if (!RenderingSystem::get_singleton()) {
		PRINT_WARNING("Finalizing theme when there is no RenderingSystem is an error; check the order of operations.");
	}

	_finalize_theme_contexts();
	default_theme.unref();

	fallback_font.unref();
	fallback_icon.unref();
	fallback_stylebox.unref();
}

// Global Theme resources.

void ThemeDB::set_default_theme(const Ref<Theme> &in_default) {
	default_theme = in_default;
}

Ref<Theme> ThemeDB::get_default_theme() {
	return default_theme;
}

void ThemeDB::set_project_theme(const Ref<Theme> &in_project_default) {
	project_theme = in_project_default;
}

Ref<Theme> ThemeDB::get_project_theme() {
	return project_theme;
}

// Universal fallback values for theme item types.

void ThemeDB::set_fallback_base_scale(float in_base_scale) {
	if (fallback_base_scale == in_base_scale) {
		return;
	}

	fallback_base_scale = in_base_scale;
	emit_signal(CACHED_NAME("fallback_changed"));
}

float ThemeDB::get_fallback_base_scale() {
	return fallback_base_scale;
}

void ThemeDB::set_fallback_font(const Ref<Font> &in_font) {
	if (fallback_font == in_font) {
		return;
	}

	fallback_font = in_font;
	emit_signal(CACHED_NAME("fallback_changed"));
}

Ref<Font> ThemeDB::get_fallback_font() {
	return fallback_font;
}

void ThemeDB::set_fallback_font_size(int in_font_size) {
	if (fallback_font_size == in_font_size) {
		return;
	}

	fallback_font_size = in_font_size;
	emit_signal(CACHED_NAME("fallback_changed"));
}

int ThemeDB::get_fallback_font_size() {
	return fallback_font_size;
}

void ThemeDB::set_fallback_icon(const Ref<Texture2D> &in_icon) {
	if (fallback_icon == in_icon) {
		return;
	}

	fallback_icon = in_icon;
	emit_signal(CACHED_NAME("fallback_changed"));
}

Ref<Texture2D> ThemeDB::get_fallback_icon() {
	return fallback_icon;
}

void ThemeDB::set_fallback_stylebox(const Ref<StyleBox> &in_stylebox) {
	if (fallback_stylebox == in_stylebox) {
		return;
	}

	fallback_stylebox = in_stylebox;
	emit_signal(CACHED_NAME("fallback_changed"));
}

Ref<StyleBox> ThemeDB::get_fallback_stylebox() {
	return fallback_stylebox;
}

void ThemeDB::set_fallback_sound(const Ref<AudioStream> &in_sound) {
	if (fallback_sound == in_sound) {
		return;
	}

	fallback_sound = in_sound;
	emit_signal(CACHED_NAME("fallback_changed"));
}

Ref<AudioStream> ThemeDB::get_fallback_sound() {
	return fallback_sound;
}

void ThemeDB::get_native_type_dependencies(const StringName &in_base_type, Vector<StringName> &out_result) {
	if (in_base_type == StringName()) {
		return;
	}

	// TODO: It may make sense to stop at Control/Window, because their parent classes cannot be used in
	// a meaningful way.
	if (!ClassRegistry::get_inheritance_chain_nocheck(in_base_type, out_result)) {
		out_result.push_back(in_base_type);
	}
}

// Global theme contexts.

ThemeContext *ThemeDB::create_theme_context(Entity *in_node_arg, Vector<Ref<Theme>> &in_themes) {
	RETURN_VALUE_IF(!in_node_arg->is_inside_stage(), nullptr);
	RETURN_VALUE_IF(theme_contexts.has(in_node_arg), nullptr);
	RETURN_VALUE_IF(in_themes.is_empty(), nullptr);

	ThemeContext *context = heap_new(ThemeContext);
	context->node = in_node_arg;
	context->parent = get_nearest_theme_context(in_node_arg);
	context->set_themes(in_themes);

	theme_contexts[in_node_arg] = context;
	_propagate_theme_context(in_node_arg, context);

	in_node_arg->connect(SCENE_NAME(stage_exited), member_callable(this, &ThemeDB::destroy_theme_context).bind(in_node_arg));

	return context;
}

void ThemeDB::destroy_theme_context(Entity *in_node_arg) {
	RETURN_IF(!theme_contexts.has(in_node_arg));

	in_node_arg->disconnect(SCENE_NAME(stage_exited), member_callable(this, &ThemeDB::destroy_theme_context));

	ThemeContext *context = theme_contexts[in_node_arg];

	theme_contexts.erase(in_node_arg);
	_propagate_theme_context(in_node_arg, context->parent);

	heap_delete(context);
}

void ThemeDB::_propagate_theme_context(Entity *in_from_node, ThemeContext *in_context_arg) {
	Control *from_control = Object::cast_to<Control>(in_from_node);
	Window *from_window = from_control ? nullptr : Object::cast_to<Window>(in_from_node);

	if (from_control) {
		from_control->set_theme_context(in_context_arg);
	} else if (from_window) {
		from_window->set_theme_context(in_context_arg);
	}

	for (int i = 0; i < in_from_node->get_child_count(); i++) {
		Entity *child_node = in_from_node->get_child(i);

		// If the child is the root of another global context, stop the propagation
		// in this branch.
		if (theme_contexts.has(child_node)) {
			theme_contexts[child_node]->parent = in_context_arg;
			continue;
		}

		_propagate_theme_context(child_node, in_context_arg);
	}
}

void ThemeDB::_init_default_theme_context() {
	default_theme_context = heap_new(ThemeContext);

	Vector<Ref<Theme>> themes;

	// Only add the project theme to the default context when running projects.

#ifdef TOOLS_ENABLED
	if (!Engine::get_singleton()->is_editor_hint()) {
		themes.push_back(project_theme);
	}
#else
	themes.push_back(project_theme);
#endif

	themes.push_back(default_theme);
	default_theme_context->set_themes(themes);
}

void ThemeDB::_finalize_theme_contexts() {
	if (default_theme_context) {
		heap_delete(default_theme_context);
		default_theme_context = nullptr;
	}
	while (theme_contexts.size()) {
		HashMap<Entity *, ThemeContext *>::Iterator E = theme_contexts.begin();
		heap_delete(E->value);
		theme_contexts.remove(E);
	}
}

ThemeContext *ThemeDB::get_theme_context(Entity *in_node_arg) const {
	if (!theme_contexts.has(in_node_arg)) {
		return nullptr;
	}

	return theme_contexts[in_node_arg];
}

ThemeContext *ThemeDB::get_default_theme_context() const {
	return default_theme_context;
}

ThemeContext *ThemeDB::get_nearest_theme_context(Entity *in_for_node) const {
	RETURN_VALUE_IF(!in_for_node->is_inside_stage(), nullptr);

	Entity *parent_node = in_for_node->get_parent();
	while (parent_node) {
		if (theme_contexts.has(parent_node)) {
			return theme_contexts[parent_node];
		}

		parent_node = parent_node->get_parent();
	}

	return nullptr;
}

// Theme item binding.

void ThemeDB::bind_class_item(Theme::DataType in_data_type, const StringName &in_class_name, const StringName &in_prop_name, const StringName &in_item_name, ThemeItemSetter in_setter) {
	RETURN_IF_MSG(theme_item_binds[in_class_name].has(in_prop_name), vformat("Failed to bind theme item '%s' in class '%s': already bound", in_prop_name, in_class_name));

	ThemeItemBind bind;
	bind.data_type = in_data_type;
	bind.class_name = in_class_name;
	bind.item_name = in_item_name;
	bind.setter = in_setter;

	theme_item_binds[in_class_name][in_prop_name] = bind;
	theme_item_binds_list[in_class_name].push_back(bind);
}

void ThemeDB::bind_class_external_item(Theme::DataType in_data_type, const StringName &in_class_name, const StringName &in_prop_name, const StringName &in_item_name, const StringName &in_type_name, ThemeItemSetter in_setter) {
	RETURN_IF_MSG(theme_item_binds[in_class_name].has(in_prop_name), vformat("Failed to bind theme item '%s' in class '%s': already bound", in_prop_name, in_class_name));

	ThemeItemBind bind;
	bind.data_type = in_data_type;
	bind.class_name = in_class_name;
	bind.item_name = in_item_name;
	bind.type_name = in_type_name;
	bind.external = true;
	bind.setter = in_setter;

	theme_item_binds[in_class_name][in_prop_name] = bind;
	theme_item_binds_list[in_class_name].push_back(bind);
}

void ThemeDB::update_class_instance_items(Entity *in_instance) {
	RETURN_IF_NULL(in_instance);

	// Use the hierarchy to initialize all inherited theme caches. Setters carry the necessary
	// context and will set the values appropriately.
	StringName class_name = in_instance->get_class();
	while (class_name != StringName()) {
		HashMap<StringName, HashMap<StringName, ThemeItemBind>>::Iterator E = theme_item_binds.find(class_name);
		if (E) {
			for (const KeyValue<StringName, ThemeItemBind> &F : E->value) {
				F.value.setter(in_instance, F.value.item_name, F.value.type_name);
			}
		}

		class_name = ClassRegistry::get_parent_class_nocheck(class_name);
	}
}

void ThemeDB::get_class_list(HashSet<StringName> &out_list) const {
	for (const KeyValue<StringName, List<ThemeDB::ThemeItemBind>> &KV : theme_item_binds_list) {
		if (ClassRegistry::get_api_type(KV.key) == ClassRegistry::API_CORE) {
			// Don't include editor and extension classes.
			out_list.insert(KV.key);
		}
	}
}

void ThemeDB::get_class_items(const StringName &in_class_name, List<ThemeItemBind> *out_list, bool in_include_inherited, Theme::DataType in_filter_type) {
	List<StringName> class_hierarchy;
	StringName class_name = in_class_name;
	while (class_name != StringName()) {
		class_hierarchy.push_front(class_name); // Put parent classes in front.
		class_name = ClassRegistry::get_parent_class_nocheck(class_name);
	}

	HashSet<StringName> inherited_props;
	for (const StringName &theme_type : class_hierarchy) {
		HashMap<StringName, List<ThemeItemBind>>::Iterator E = theme_item_binds_list.find(theme_type);
		if (E) {
			for (const ThemeItemBind &F : E->value) {
				if (in_filter_type != Theme::DATA_TYPE_MAX && F.data_type != in_filter_type) {
					continue;
				}
				if (inherited_props.has(F.item_name)) {
					continue; // Skip inherited properties.
				}
				if (F.external || F.class_name != in_class_name) {
					inherited_props.insert(F.item_name);

					if (!in_include_inherited) {
						continue; // Track properties defined in parent classes, and skip them.
					}
				}

				out_list->push_back(F);
			}
		}
	}
}

void ThemeDB::_sort_theme_items() {
	for (KeyValue<StringName, List<ThemeDB::ThemeItemBind>> &E : theme_item_binds_list) {
		E.value.sort_custom<ThemeItemBind::SortByType>();
	}
}

// Object methods.

void ThemeDB::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_default_theme"), &ThemeDB::get_default_theme);
	ClassRegistry::bind_method(D_METHOD("get_project_theme"), &ThemeDB::get_project_theme);

	ClassRegistry::bind_method(D_METHOD("set_fallback_base_scale", "base_scale"), &ThemeDB::set_fallback_base_scale);
	ClassRegistry::bind_method(D_METHOD("get_fallback_base_scale"), &ThemeDB::get_fallback_base_scale);
	ClassRegistry::bind_method(D_METHOD("set_fallback_font", "font"), &ThemeDB::set_fallback_font);
	ClassRegistry::bind_method(D_METHOD("get_fallback_font"), &ThemeDB::get_fallback_font);
	ClassRegistry::bind_method(D_METHOD("set_fallback_font_size", "font_size"), &ThemeDB::set_fallback_font_size);
	ClassRegistry::bind_method(D_METHOD("get_fallback_font_size"), &ThemeDB::get_fallback_font_size);
	ClassRegistry::bind_method(D_METHOD("set_fallback_icon", "icon"), &ThemeDB::set_fallback_icon);
	ClassRegistry::bind_method(D_METHOD("get_fallback_icon"), &ThemeDB::get_fallback_icon);
	ClassRegistry::bind_method(D_METHOD("set_fallback_stylebox", "stylebox"), &ThemeDB::set_fallback_stylebox);
	ClassRegistry::bind_method(D_METHOD("get_fallback_stylebox"), &ThemeDB::get_fallback_stylebox);
	ClassRegistry::bind_method(D_METHOD("set_fallback_sound", "audio"), &ThemeDB::set_fallback_sound);
	ClassRegistry::bind_method(D_METHOD("get_fallback_sound"), &ThemeDB::get_fallback_sound);

	ADD_GROUP("Fallback values", "fallback_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fallback_base_scale", PROPERTY_HINT_RANGE, "0.0,2.0,0.01,or_greater"), "set_fallback_base_scale", "get_fallback_base_scale");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fallback_font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name(), PROPERTY_USAGE_NONE), "set_fallback_font", "get_fallback_font");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fallback_font_size", PROPERTY_HINT_RANGE, "0,256,1,or_greater,suffix:px"), "set_fallback_font_size", "get_fallback_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fallback_icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name(), PROPERTY_USAGE_NONE), "set_fallback_icon", "get_fallback_icon");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fallback_stylebox", PROPERTY_HINT_RESOURCE_TYPE, StyleBox::get_static_class_name(), PROPERTY_USAGE_NONE), "set_fallback_stylebox", "get_fallback_stylebox");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fallback_sound", PROPERTY_HINT_RESOURCE_TYPE, AudioStream::get_static_class_name(), PROPERTY_USAGE_NONE), "set_fallback_sound", "get_fallback_sound");

	ADD_SIGNAL(MethodInfo("fallback_changed"));
}

// Memory management, reference, and initialization.

ThemeDB *ThemeDB::singleton = nullptr;

ThemeDB *ThemeDB::get_singleton() {
	return singleton;
}

ThemeDB::ThemeDB() {
	singleton = this;
	if (MessageQueue::get_singleton()) { // May not exist in tests etc.
		member_callable(this, &ThemeDB::_sort_theme_items).call_deferred();
	}
}

ThemeDB::~ThemeDB() {
	// For technical reasons unit tests recreate and destroy the default
	// theme over and over again. Make sure that finalize_theme() also
	// frees any objects that can be recreated by initialize_theme*().

	_finalize_theme_contexts();

	default_theme.unref();
	project_theme.unref();

	fallback_font.unref();
	fallback_icon.unref();
	fallback_stylebox.unref();
	fallback_sound.unref();

	singleton = nullptr;
}

void ThemeContext::_emit_changed() {
	emit_signal(CoreStringName(changed));
}

void ThemeContext::set_themes(Vector<Ref<Theme>> &in_themes) {
	for (const Ref<Theme> &theme : themes) {
		theme->disconnect_changed(member_callable(this, &ThemeContext::_emit_changed));
	}

	themes.clear();

	for (const Ref<Theme> &theme : in_themes) {
		if (theme.is_null()) {
			continue;
		}

		themes.push_back(theme);
		theme->connect_changed(member_callable(this, &ThemeContext::_emit_changed));
	}

	_emit_changed();
}

const Vector<Ref<Theme>> ThemeContext::get_themes() const {
	return themes;
}

Ref<Theme> ThemeContext::get_fallback_theme() const {
	// We expect all contexts to be valid and non-empty, but just in case...
	if (themes.is_empty()) {
		return ThemeDB::get_singleton()->get_default_theme();
	}

	return themes[themes.size() - 1];
}

void ThemeContext::register_members() {
	ADD_SIGNAL(MethodInfo("changed"));
}
