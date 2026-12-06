/**************************************************************************/
/*  ai_link_record.cpp                                                    */

#include "ai_link_record.h"

#include "core/crypto/crypto.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/os.h"

namespace {

const int TOKEN_BYTES = 32;
const int NAME_LENGTH = 16;
const int MAX_PORT = 65535;

// The folder the project's own path points to, so a link named by a symbolic path and one named by the real path
// share a file.
String _get_full_path(const String &p_project) {
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->change_dir(p_project) != OK) {
		return p_project.simplify_path();
	}
	return dir->get_current_dir().simplify_path();
}

} // namespace

AiLinkRecord::AiLinkRecord(int p_port, const String &p_token) {
	if (p_port > 0 && p_port <= MAX_PORT && !p_token.is_empty()) {
		port = p_port;
		token = p_token;
	}
}

String AiLinkRecord::make_token() {
	const Ref<Crypto> crypto = Ref<Crypto>(Crypto::create());
	if (crypto.is_null()) {
		return String();
	}
	const PackedByteArray bytes = crypto->generate_random_bytes(TOKEN_BYTES);
	return String::hex_encode_buffer(bytes.ptr(), bytes.size());
}

String AiLinkRecord::get_folder() {
	return OS::get_singleton()->get_config_path().path_join(OS::get_singleton()->get_orblit_dir_name()).path_join("link");
}

String AiLinkRecord::get_path_for(const String &p_folder, const String &p_project) {
	return p_folder.path_join(_get_full_path(p_project).sha256_text().substr(0, NAME_LENGTH) + ".json");
}

Error AiLinkRecord::write(const String &p_file) const {
	const String folder = p_file.get_base_dir();
	const Error made = DirAccess::make_dir_recursive_absolute(folder);
	if (made != OK) {
		return made;
	}
	// The folder is closed before the file exists, so no one else can reach the token. Windows has no such modes,
	// and its folder for the signed in person is closed already.
	const BitField<FileAccess::UnixPermissionFlags> owner_only = FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER | FileAccess::UNIX_EXECUTE_OWNER;
	(void)FileAccess::set_unix_permissions(folder, owner_only);
	Error opened = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::WRITE, &opened);
	if (file.is_null()) {
		return opened;
	}
	Dictionary record;
	record["port"] = port;
	record["token"] = token;
	file->store_string(JSON::stringify(record, "", false));
	const Error stored = file->get_error();
	// The editor saves through a temporary file and renames it on close, so the mode is set on the closed file.
	file.unref();
	(void)FileAccess::set_unix_permissions(p_file, FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER);
	return stored;
}

AiLinkRecord AiLinkRecord::read(const String &p_file) {
	if (!FileAccess::exists(p_file)) {
		return AiLinkRecord();
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(p_file)) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return AiLinkRecord();
	}
	const Dictionary record = json->get_data();
	if (!record.has("port") || !record.has("token") || record["token"].get_type() != Variant::STRING) {
		return AiLinkRecord();
	}
	return AiLinkRecord(record["port"], record["token"]);
}

void AiLinkRecord::remove(const String &p_file) {
	if (FileAccess::exists(p_file)) {
		DirAccess::remove_absolute(p_file);
	}
}
