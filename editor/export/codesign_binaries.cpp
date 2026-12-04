/**************************************************************************/
/*  codesign_binaries.cpp                                                 */

#include "codesign_binaries.h"

#include "core/io/dir_access.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"
#include "editor/file_system/editor_paths.h"

String CodeSignBinaries::get_temp_dir() {
	return EditorPaths::get_singleton()->get_temp_dir().path_join("_lipo");
}

CodeSignBinaries::Kind CodeSignBinaries::open(const String &in_executable, const String &in_prefix) {
	if (!LipO::is_lipo(in_executable)) {
		if (!MachO::is_macho(in_executable)) {
			return Kind::NOT_MACH_O;
		}
		paths.push_back(in_executable);
		return Kind::THIN;
	}

	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->make_dir_recursive(get_temp_dir()) != OK) {
		return Kind::NO_TEMP_DIR;
	}
	LipO universal;
	if (!universal.open_file(in_executable)) {
		return Kind::UNIVERSAL;
	}
	has_copies = true;
	for (int i = 0; i < universal.get_arch_count(); i++) {
		const String thin = get_temp_dir().path_join(in_prefix + itos(i));
		if (!universal.extract_arch(i, thin)) {
			return Kind::EXTRACT_FAILED;
		}
		paths.push_back(thin);
	}
	return Kind::UNIVERSAL;
}

CodeSignBinaries::~CodeSignBinaries() {
	if (!has_copies) {
		return;
	}
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	for (const String &path : paths) {
		dir->remove(path);
	}
}
