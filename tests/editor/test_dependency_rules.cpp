/**************************************************************************/
/*  test_dependency_rules.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dependency_rules)

#ifdef TOOLS_ENABLED

#include "editor/file_system/dependency_rules.h"

namespace TestDependencyRules {

static List<String> sorted(const List<String> &in_dependencies, DependencyEditorSortBy in_sort_by) {
	List<String> result(in_dependencies);
	DependencyRules::sort(result, in_sort_by);
	return result;
}

TEST_CASE("[Editor][DependencyRules] A dependency is listed with or without a type") {
	CHECK(DependencyRules::get_listed_path("res://a/hero.png") == "res://a/hero.png");
	CHECK(DependencyRules::get_listed_type("res://a/hero.png") == "Resource");
	CHECK(DependencyRules::get_listed_path("uid://none::Texture2D::res://a/hero.png") == "res://a/hero.png");
	CHECK(DependencyRules::get_listed_type("uid://none::Texture2D::res://a/hero.png") == "Texture2D");
	CHECK(DependencyRules::get_resolved_path("res://a/hero.png::Texture2D") == "res://a/hero.png");
	CHECK(DependencyRules::get_stored_path("res://a/hero.png::Texture2D") == "res://a/hero.png");
	CHECK(DependencyRules::get_stored_path("uid://none::Texture2D::res://b.png") == "res://b.png");
}

TEST_CASE("[Editor][DependencyRules] Sorting follows the chosen column") {
	List<String> dependencies;
	dependencies.push_back("uid://x::Mesh::res://z/apple.mesh");
	dependencies.push_back("uid://y::Texture2D::res://a/banana.png");

	CHECK(sorted(dependencies, DependencyEditorSortBy::TYPE).front()->get().contains("apple"));
	CHECK(sorted(dependencies, DependencyEditorSortBy::TYPE_REVERSE).front()->get().contains("banana"));
	CHECK(sorted(dependencies, DependencyEditorSortBy::NAME).front()->get().contains("apple"));
	CHECK(sorted(dependencies, DependencyEditorSortBy::NAME_REVERSE).front()->get().contains("banana"));
	CHECK(sorted(dependencies, DependencyEditorSortBy::PATH).front()->get().contains("banana"));
	CHECK(sorted(dependencies, DependencyEditorSortBy::PATH_REVERSE).front()->get().contains("apple"));

	CHECK(DependencyRules::filter_by_path(dependencies, "").size() == 2);
	CHECK(DependencyRules::filter_by_path(dependencies, "BANANA").size() == 1);
	CHECK(DependencyRules::filter_by_path(dependencies, "uid").is_empty());
}

TEST_CASE("[Editor][DependencyRules] A missing file moves to the closest match") {
	DependencyRepair repair;
	repair.want("res://art/hero/skin.png");
	repair.want("res://gone.png");

	CHECK(repair.wants("skin.png"));
	CHECK_FALSE(repair.wants("other.png"));
	repair.offer("skin.png", "res://old/skin.png");
	repair.offer("skin.png", "res://new/hero/skin.png");
	repair.offer("skin.png", "res://late/hero/skin.png");
	repair.offer("other.png", "res://other.png");

	const HashMap<String, String> remaps = repair.get_remaps();
	CHECK(remaps.size() == 1);
	CHECK(remaps["res://art/hero/skin.png"] == "res://new/hero/skin.png");
}

TEST_CASE("[Editor][DependencyRules] Entries from removed folders come first") {
	Vector<RemovedDependency> broken;
	broken.push_back({ "b", "", "res://a.png", "" });
	broken.push_back({ "a", "", "res://z.png", "res://dir/" });
	broken.sort();
	CHECK(broken[0].file == "a");
}

TEST_CASE("[Editor][DependencyRules] Remap entries and favorites") {
	const DependencyRules::LocaleRemap entry = DependencyRules::split_locale_remap("res://voice.ogg:fr");
	CHECK(entry.path == "res://voice.ogg");
	CHECK(entry.locale == "fr");

	const Vector<String> kept = DependencyRules::keep_favorites(
			{ "res://dir/", "res://a.png", "res://b.png" }, { "res://dir/" }, { "res://a.png" });
	CHECK(kept == Vector<String>({ "res://b.png" }));
}

} // namespace TestDependencyRules

#endif // TOOLS_ENABLED
