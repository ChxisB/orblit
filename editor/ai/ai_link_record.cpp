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
String _get_full_path(const String &in_project) {
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->change_dir(in_project) != OK) {
		return in_project.simplify_path();
	}
	return dir->get_current_dir().simplify_path();
}

} // namespace

AiLinkRecord::AiLinkRecord(int in_port_arg, const String &in_token) {
	if (in_port_arg > 0 && in_port_arg <= MAX_PORT && !in_token.is_empty()) {
		port = in_port_arg;
		token = in_token;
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

String AiLinkRecord::get_path_for(const String &in_folder, const String &in_project) {
	return in_folder.path_join(_get_full_path(in_project).sha256_text().substr(0, NAME_LENGTH) + ".json");
}

Error AiLinkRecord::write(const String &in_file) const {
	const String folder = in_file.get_base_dir();
	const Error made = DirAccess::make_dir_recursive_absolute(folder);
	if (made != OK) {
		return made;
	}
	// The folder is closed before the file exists, so no one else can reach the token. Windows has no such modes,
	// and its folder for the signed in person is closed already.
	const BitField<FileAccess::UnixPermissionFlags> owner_only = FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER | FileAccess::UNIX_EXECUTE_OWNER;
	(void)FileAccess::set_unix_permissions(folder, owner_only);
	Error opened = OK;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &opened);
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
	(void)FileAccess::set_unix_permissions(in_file, FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER);
	return stored;
}

AiLinkRecord AiLinkRecord::read(const String &in_file) {
	if (!FileAccess::exists(in_file)) {
		return AiLinkRecord();
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(in_file)) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return AiLinkRecord();
	}
	const Dictionary record = json->get_data();
	if (!record.has("port") || !record.has("token") || record["token"].get_type() != Variant::STRING) {
		return AiLinkRecord();
	}
	return AiLinkRecord(record["port"], record["token"]);
}

void AiLinkRecord::remove(const String &in_file) {
	if (FileAccess::exists(in_file)) {
		DirAccess::remove_absolute(in_file);
	}
}
