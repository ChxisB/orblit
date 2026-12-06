/**************************************************************************/
/*  ai_client_config.cpp                                                  */

#include "ai_client_config.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/os/os.h"
#include "core/string/char_utils.h"

const char *AiClientConfig::ENTRY_NAME = "orblit";

namespace {

// A number in a client's file parses as a float. A whole one goes back as an integer, so a file rewritten for the
// client keeps its ports and versions as they were.
Variant _restore_integers(const Variant &in_value) {
	if (in_value.get_type() == Variant::FLOAT) {
		const double number = in_value;
		return Math::floor(number) == number && Math::abs(number) < 9e15 ? Variant(int64_t(number)) : in_value;
	}
	if (in_value.get_type() == Variant::ARRAY) {
		const Array source = in_value;
		Array restored;
		for (int i = 0; i < source.size(); i++) {
			restored.push_back(_restore_integers(source[i]));
		}
		return restored;
	}
	if (in_value.get_type() == Variant::DICTIONARY) {
		const Dictionary source = in_value;
		const Array keys = source.keys();
		Dictionary restored;
		for (int i = 0; i < keys.size(); i++) {
			restored[keys[i]] = _restore_integers(source[keys[i]]);
		}
		return restored;
	}
	return in_value;
}

bool _is_plain(char32_t in_char) {
	return is_ascii_alphanumeric_char(in_char) || String("/._-:=+,@%").find_char(in_char) >= 0;
}

String _quote(const String &in_text) {
#ifdef WINDOWS_ENABLED
	return AiClientConfig::get_windows_quoted(in_text);
#else
	return AiClientConfig::get_posix_quoted(in_text);
#endif
}

// The new file takes the old file's mode, because other entries may hold keys in their environment.
BitField<FileAccess::UnixPermissionFlags> _get_mode(const String &in_file) {
	if (FileAccess::exists(in_file)) {
		const BitField<FileAccess::UnixPermissionFlags> current = FileAccess::get_unix_permissions(in_file);
		if (int64_t(current) != 0) {
			return current;
		}
	}
	return BitField<FileAccess::UnixPermissionFlags>(FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER);
}

} // namespace

Vector<AiClient> AiClientConfig::get_clients() {
	// Every client keeps its file at the same place under its base folder on every system, so each one is data.
	Vector<AiClient> all;
	all.push_back({ "Claude Desktop", AiClient::SETTINGS, "Claude/claude_desktop_config.json", "mcpServers", String() });
	all.push_back({ "Cursor", AiClient::HOME, ".cursor/mcp.json", "mcpServers", String() });
	all.push_back({ "VS Code", AiClient::SETTINGS, "Code/User/mcp.json", "servers", String() });
	all.push_back({ "Claude Code", AiClient::HOME, String(), String(), String("claude mcp add ") + ENTRY_NAME + " -- {0}" });
	all.push_back({ "Codex", AiClient::HOME, String(), String(), String("codex mcp add ") + ENTRY_NAME + " -- {0}" });
	return all;
}

Vector<String> AiClientConfig::_get_arguments() const {
	Vector<String> arguments;
	arguments.push_back("--mcp");
	arguments.push_back("--attach");
	arguments.push_back("--project");
	arguments.push_back(project);
	return arguments;
}

Dictionary AiClientConfig::_get_entry() const {
	Array arguments;
	for (const String &argument : _get_arguments()) {
		arguments.push_back(argument);
	}
	Dictionary entry;
	entry["command"] = program;
	entry["args"] = arguments;
	return entry;
}

String AiClientConfig::get_command_line() const {
	String line = _quote(program);
	for (const String &argument : _get_arguments()) {
		line += " " + _quote(argument);
	}
	return line;
}

String AiClientConfig::get_paste_text(const AiClient &in_client) const {
	return in_client.paste_command.is_empty() ? get_command_line() : in_client.paste_command.replace("{0}", get_command_line());
}

String AiClientConfig::get_file(const AiClient &in_client) const {
	if (in_client.file.is_empty()) {
		return String();
	}
	const String &folder = in_client.base == AiClient::HOME ? home : settings;
	return folder.is_absolute_path() ? folder.path_join(in_client.file) : String();
}

String AiClientConfig::_refuse(const AiClient &in_client, const String &in_why) {
	return vformat("%s was left alone because %s. Add the command by hand.", in_client.name, in_why);
}

// Plain JSON only. A file with comments would lose them when it is written back, so it is left for the person.
Dictionary AiClientConfig::_load(const AiClient &in_client, const String &in_file, String &out_fault) {
	if (!FileAccess::exists(in_file)) {
		return Dictionary();
	}
	// A file that cannot be opened is not an empty one, or writing the entry back would wipe it.
	const Ref<FileAccess> in = FileAccess::open(in_file, FileAccess::READ);
	if (in.is_null()) {
		out_fault = _refuse(in_client, in_file + " could not be read");
		return Dictionary();
	}
	const String text = in->get_as_text();
	if (text.strip_edges().is_empty()) {
		return Dictionary();
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(text) != OK) {
		out_fault = _refuse(in_client, in_file + " is not plain JSON");
		return Dictionary();
	}
	if (json->get_data().get_type() != Variant::DICTIONARY) {
		out_fault = _refuse(in_client, in_file + " is not a JSON object");
		return Dictionary();
	}
	return _restore_integers(json->get_data());
}

// The object that holds the client's servers, or a new one when the file has none yet. An existing one is the same
// object the root holds, so a change to it is a change to the root.
Dictionary AiClientConfig::_get_servers(const Dictionary &in_root, const AiClient &in_client, String &out_fault) {
	if (!in_root.has(in_client.root_key)) {
		return Dictionary();
	}
	if (in_root[in_client.root_key].get_type() != Variant::DICTIONARY) {
		out_fault = _refuse(in_client, vformat("\"%s\" in its file is not an object", in_client.root_key));
		return Dictionary();
	}
	return in_root[in_client.root_key];
}

// The temporary file sits beside the target, so the move is one step. A linked file is replaced by a plain one.
// shortcut: a client file that is a symbolic link stops being one, resolve the link first if a client keeps its file that way.
String AiClientConfig::_save(const String &in_file, const Dictionary &in_root) {
	if (DirAccess::make_dir_recursive_absolute(in_file.get_base_dir()) != OK) {
		return vformat("The folder %s could not be made.", in_file.get_base_dir());
	}
	const String temporary = vformat("%s.%d.tmp", in_file, OS::get_singleton()->get_process_id());
	const BitField<FileAccess::UnixPermissionFlags> mode = _get_mode(in_file);
	Error written = OK;
	{
		const Ref<FileAccess> out = FileAccess::open(temporary, FileAccess::WRITE, &written);
		if (out.is_valid()) {
			out->store_string(JSON::stringify(in_root, "  ", false) + "\n");
			written = out->get_error();
		}
	}
	if (written == OK) {
		// The editor saves through its own temporary file and renames it on close, so the mode is set on the closed file.
		(void)FileAccess::set_unix_permissions(temporary, mode);
		written = DirAccess::rename_absolute(temporary, in_file);
	}
	if (written != OK) {
		DirAccess::remove_absolute(temporary);
		return vformat("The file %s could not be written.", in_file);
	}
	return String();
}

bool AiClientConfig::is_connected(const AiClient &in_client) const {
	const String file = get_file(in_client);
	if (file.is_empty() || !FileAccess::exists(file)) {
		return false;
	}
	String fault;
	const Dictionary root = _load(in_client, file, fault);
	const Dictionary servers = fault.is_empty() ? _get_servers(root, in_client, fault) : Dictionary();
	if (!fault.is_empty() || !servers.has(ENTRY_NAME)) {
		return false;
	}
	const Variant stored = servers[ENTRY_NAME];
	const Variant wanted = _get_entry();
	return stored == wanted;
}

String AiClientConfig::connect(const AiClient &in_client) {
	const String file = get_file(in_client);
	if (file.is_empty()) {
		return vformat("%s has no file to write. Paste the command instead.", in_client.name);
	}
	String fault;
	Dictionary root = _load(in_client, file, fault);
	Dictionary servers = fault.is_empty() ? _get_servers(root, in_client, fault) : Dictionary();
	if (!fault.is_empty()) {
		return fault;
	}
	root[in_client.root_key] = servers;
	servers[ENTRY_NAME] = _get_entry();
	return _save(file, root);
}

String AiClientConfig::disconnect(const AiClient &in_client) {
	const String file = get_file(in_client);
	if (file.is_empty() || !FileAccess::exists(file)) {
		return String();
	}
	String fault;
	Dictionary root = _load(in_client, file, fault);
	Dictionary servers = fault.is_empty() ? _get_servers(root, in_client, fault) : Dictionary();
	if (!fault.is_empty()) {
		return fault;
	}
	const Variant stored = servers.get(ENTRY_NAME, Variant());
	const Variant wanted = _get_entry();
	if (stored != wanted) {
		return String();
	}
	servers.erase(ENTRY_NAME);
	return _save(file, root);
}

String AiClientConfig::get_posix_quoted(const String &in_text) {
	bool is_plain = !in_text.is_empty();
	for (int i = 0; i < in_text.length(); i++) {
		is_plain = is_plain && _is_plain(in_text[i]);
	}
	return is_plain ? in_text : "'" + in_text.replace("'", "'\\''") + "'";
}

String AiClientConfig::get_windows_quoted(const String &in_text) {
	bool is_plain = !in_text.is_empty();
	for (int i = 0; i < in_text.length(); i++) {
		is_plain = is_plain && !is_whitespace(in_text[i]) && in_text[i] != '"';
	}
	return is_plain ? in_text : "\"" + in_text.replace("\"", "\\\"") + "\"";
}
