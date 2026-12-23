/**************************************************************************/
/*  export_template_manager_ui.cpp                                        */

#include "core/object/callable_mp.h"
#include "core/version.h"
#include "editor/export/export_template_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/link_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

namespace {

Label *make_header_label(const String &in_text) {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation("HeaderSmall");
	return label;
}

// A tree of the lists. The names of the items are made from the data, so they are not translated again.
void set_up_list_tree(Tree *in_tree, const String &in_accessibility_name) {
	in_tree->set_accessibility_name(in_accessibility_name);
	in_tree->set_hide_root(true);
	in_tree->set_theme_type_variation("TreeSecondary");
	in_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_tree->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
}

} //namespace

void ExportTemplateManager::_build_download_header(VBoxContainer *in_main) {
	HBoxContainer *header = heap_new(HBoxContainer);
	header->set_alignment(BoxContainer::ALIGNMENT_BEGIN);
	in_main->add_child(header);

	header->add_child(heap_new(Label(TTRC("Download from:"))));

	mirrors_list = heap_new(OptionButton);
	mirrors_list->set_accessibility_name(TTRC("Mirror"));
	header->add_child(mirrors_list);

	open_mirror = heap_new(Button);
	open_mirror->set_tooltip_text(TTRC("Open in Web Browser"));
	header->add_child(open_mirror);
	open_mirror->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_open_mirror));

	install_button = heap_new(Button);
	install_button->set_h_size_flags(Control::SIZE_SHRINK_END | Control::SIZE_EXPAND);
	header->add_child(install_button);
	install_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_install_templates).bind((TreeItem *)nullptr));

	tpz_button = heap_new(Button);
	tpz_button->set_tooltip_text(TTRC("Install from a TPZ file."));
	header->add_child(tpz_button);

	// The dialog opens where the last template file was taken from.
	tpz_selection_dialog = heap_new(EditorFileDialog);
	tpz_selection_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	tpz_selection_dialog->set_title(TTRC("Select Template File"));
	tpz_selection_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	tpz_selection_dialog->set_current_dir(DEFINE_EDITOR_SETTING("_export_template_download_directory", ""));
	tpz_selection_dialog->add_filter("*.tpz", TTRC("Orblit Export Templates"));
	tpz_selection_dialog->connect("file_selected", member_callable(this, &ExportTemplateManager::_tpz_file_selected));
	add_child(tpz_selection_dialog);

	tpz_button->connect(SCENE_NAME(pressed), member_callable((FileDialog *)tpz_selection_dialog, &FileDialog::popup_file_dialog));
}

void ExportTemplateManager::_build_version_list(HSplitContainer *in_split) {
	VBoxContainer *side = heap_new(VBoxContainer);
	in_split->add_child(side);
	side->add_child(make_header_label(TTRC("Orblit Version")));

	version_list = heap_new(ItemList);
	version_list->set_accessibility_name(TTRC("Orblit Version List"));
	version_list->set_theme_type_variation("ItemListSecondary");
	version_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	side->add_child(version_list);
	version_list->connect(SCENE_NAME(item_selected), member_callable(this, &ExportTemplateManager::_version_selected).unbind(1));
}

void ExportTemplateManager::_build_available_tree() {
	VBoxContainer *container = heap_new(VBoxContainer);
	container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->add_child(container);

	Label *header = make_header_label(TTRC("Available Templates"));
	header->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	container->add_child(header);

	available_templates_tree = heap_new(Tree);
	set_up_list_tree(available_templates_tree, TTRC("Available Templates"));
	container->add_child(available_templates_tree);
	available_templates_tree->connect("button_clicked", member_callable(this, &ExportTemplateManager::_tree_button_clicked));
	available_templates_tree->connect("item_edited", member_callable(this, &ExportTemplateManager::_tree_item_edited));
}

void ExportTemplateManager::_build_installed_tree() {
	VBoxContainer *container = heap_new(VBoxContainer);
	container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->add_child(container);

	HBoxContainer *header_row = heap_new(HBoxContainer);
	container->add_child(header_row);
	header_row->add_child(make_header_label(TTRC("Installed Templates")));

	open_folder_button = heap_new(Button);
	open_folder_button->set_tooltip_text(TTRC("Open templates directory."));
	open_folder_button->set_h_size_flags(Control::SIZE_EXPAND | Control::SIZE_SHRINK_END);
	header_row->add_child(open_folder_button);
	open_folder_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_open_template_directory));

	delete_all_button = heap_new(Button);
	delete_all_button->set_tooltip_text(TTRC("Remove all installed templates."));
	header_row->add_child(delete_all_button);
	delete_all_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_delete_all));

	installed_templates_tree = heap_new(Tree);
	set_up_list_tree(installed_templates_tree, TTRC("Installed Templates"));
	container->add_child(installed_templates_tree);
	installed_templates_tree->connect("button_clicked", member_callable(this, &ExportTemplateManager::_tree_button_clicked));
}

void ExportTemplateManager::_build_offline_bar(VBoxContainer *in_main) {
	offline_container = heap_new(HBoxContainer);
	offline_container->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	offline_container->hide();
	in_main->add_child(offline_container);

	offline_mode_label = heap_new(Label(TTRC("Offline mode, some functionality is not available.")));
	offline_container->add_child(offline_mode_label);

	LinkButton *go_online = heap_new(LinkButton);
	go_online->set_text(TTRC("Go Online"));
	go_online->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	offline_container->add_child(go_online);
	go_online->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_force_online_mode));
}

void ExportTemplateManager::_build_downloaders() {
	// Five files download at once.
	const String template_directory = _get_template_folder_path(ORBLIT_VERSION_FULL_CONFIG);
	for (int i = 0; i < 5; i++) {
		TemplateDownloader *downloader = heap_new(TemplateDownloader(template_directory));
		downloaders.push_back(downloader);
		add_child(downloader);
		downloader->set_use_threads(true);
		downloader->connect("download_completed", member_callable(this, &ExportTemplateManager::_download_request_completed));
		downloader->connect("download_failed", member_callable(this, &ExportTemplateManager::_download_request_failed));
	}
}

ExportTemplateManager::ExportTemplateManager() {
	// The dialog only has a close button. Downloads and installs are started from its lists.
	get_ok_button()->set_theme_type_variation("DialogCloseButton");
	set_ok_button_text(TTRC("Close"));
	set_title(TTRC("Export Template Manager"));

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);
	_build_download_header(main_vb);

	HSplitContainer *main_split = heap_new(HSplitContainer);
	main_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_vb->add_child(main_split);
	_build_version_list(main_split);

	center_split = heap_new(VSplitContainer);
	center_split->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
	main_split->add_child(center_split);
	_build_available_tree();
	_build_installed_tree();
	_build_offline_bar(main_vb);

	confirm_delete = heap_new(ConfirmationDialog);
	confirm_delete->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(confirm_delete);
	confirm_delete->connect(SCENE_NAME(confirmed), member_callable(this, &ExportTemplateManager::_delete_confirmed));

	mirrors_requester = heap_new(HTTPRequest);
	mirrors_requester->connect("request_completed", member_callable(this, &ExportTemplateManager::_mirrors_request_completed));
	add_child(mirrors_requester);

	_build_downloaders();
}
