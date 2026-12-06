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
Variant _restore_integers(const Variant &p_value) {
	if (p_value.get_type() == Variant::FLOAT) {
		const double number = p_value;
		return Math::floor(number) == number && Math::abs(number) < 9e15 ? Variant(int64_t(number)) : p_value;
	}
	if (p_value.get_type() == Variant::ARRAY) {
		const Array source = p_value;
		Array restored;
		for (int i = 0; i < source.size(); i++) {
			restored.push_back(_restore_integers(source[i]));
		}
		return restored;
	}
	if (p_value.get_type() == Variant::DICTIONARY) {
		const Dictionary source = p_value;
		const Array keys = source.keys();
		Dictionary restored;
		for (int i = 0; i < keys.size(); i++) {
			restored[keys[i]] = _restore_integers(source[keys[i]]);
		}
		return restored;
	}
	return p_value;
}

bool _is_plain(char32_t p_char) {
	return is_ascii_alphanumeric_char(p_char) || String("/._-:=+,@%").find_char(p_char) >= 0;
}

String _quote(const String &p_text) {
#ifdef WINDOWS_ENABLED
	return AiClientConfig::get_windows_quoted(p_text);
#else
	return AiClientConfig::get_posix_quoted(p_text);
#endif
}

// The new file takes the old file's mode, because other entries may hold keys in their environment.
BitField<FileAccess::UnixPermissionFlags> _get_mode(const String &p_file) {
	if (FileAccess::exists(p_file)) {
		const BitField<FileAccess::UnixPermissionFlags> current = FileAccess::get_unix_permissions(p_file);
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

String AiClientConfig::get_paste_text(const AiClient &p_client) const {
	return p_client.paste_command.is_empty() ? get_command_line() : p_client.paste_command.replace("{0}", get_command_line());
}

String AiClientConfig::get_file(const AiClient &p_client) const {
	if (p_client.file.is_empty()) {
		return String();
	}
	const String &folder = p_client.base == AiClient::HOME ? home : settings;
	return folder.is_absolute_path() ? folder.path_join(p_client.file) : String();
}

String AiClientConfig::_refuse(const AiClient &p_client, const String &p_why) {
	return vformat("%s was left alone because %s. Add the command by hand.", p_client.name, p_why);
}

// Plain JSON only. A file with comments would lose them when it is written back, so it is left for the person.
Dictionary AiClientConfig::_load(const AiClient &p_client, const String &p_file, String &r_fault) {
	if (!FileAccess::exists(p_file)) {
		return Dictionary();
	}
	// A file that cannot be opened is not an empty one, or writing the entry back would wipe it.
	const Ref<FileAccess> in = FileAccess::open(p_file, FileAccess::READ);
	if (in.is_null()) {
		r_fault = _refuse(p_client, p_file + " could not be read");
		return Dictionary();
	}
	const String text = in->get_as_text();
	if (text.strip_edges().is_empty()) {
		return Dictionary();
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(text) != OK) {
		r_fault = _refuse(p_client, p_file + " is not plain JSON");
		return Dictionary();
	}
	if (json->get_data().get_type() != Variant::DICTIONARY) {
		r_fault = _refuse(p_client, p_file + " is not a JSON object");
		return Dictionary();
	}
	return _restore_integers(json->get_data());
}

// The object that holds the client's servers, or a new one when the file has none yet. An existing one is the same
// object the root holds, so a change to it is a change to the root.
Dictionary AiClientConfig::_get_servers(const Dictionary &p_root, const AiClient &p_client, String &r_fault) {
	if (!p_root.has(p_client.root_key)) {
		return Dictionary();
	}
	if (p_root[p_client.root_key].get_type() != Variant::DICTIONARY) {
		r_fault = _refuse(p_client, vformat("\"%s\" in its file is not an object", p_client.root_key));
		return Dictionary();
	}
	return p_root[p_client.root_key];
}

// The temporary file sits beside the target, so the move is one step. A linked file is replaced by a plain one.
// shortcut: a client file that is a symbolic link stops being one, resolve the link first if a client keeps its file that way.
String AiClientConfig::_save(const String &p_file, const Dictionary &p_root) {
	if (DirAccess::make_dir_recursive_absolute(p_file.get_base_dir()) != OK) {
		return vformat("The folder %s could not be made.", p_file.get_base_dir());
	}
	const String temporary = vformat("%s.%d.tmp", p_file, OS::get_singleton()->get_process_id());
	const BitField<FileAccess::UnixPermissionFlags> mode = _get_mode(p_file);
	Error written = OK;
	{
		const Ref<FileAccess> out = FileAccess::open(temporary, FileAccess::WRITE, &written);
		if (out.is_valid()) {
			out->store_string(JSON::stringify(p_root, "  ", false) + "\n");
			written = out->get_error();
		}
	}
	if (written == OK) {
		// The editor saves through its own temporary file and renames it on close, so the mode is set on the closed file.
		(void)FileAccess::set_unix_permissions(temporary, mode);
		written = DirAccess::rename_absolute(temporary, p_file);
	}
	if (written != OK) {
		DirAccess::remove_absolute(temporary);
		return vformat("The file %s could not be written.", p_file);
	}
	return String();
}

bool AiClientConfig::is_connected(const AiClient &p_client) const {
	const String file = get_file(p_client);
	if (file.is_empty() || !FileAccess::exists(file)) {
		return false;
	}
	String fault;
	const Dictionary root = _load(p_client, file, fault);
	const Dictionary servers = fault.is_empty() ? _get_servers(root, p_client, fault) : Dictionary();
	if (!fault.is_empty() || !servers.has(ENTRY_NAME)) {
		return false;
	}
	const Variant stored = servers[ENTRY_NAME];
	const Variant wanted = _get_entry();
	return stored == wanted;
}

String AiClientConfig::connect(const AiClient &p_client) {
	const String file = get_file(p_client);
	if (file.is_empty()) {
		return vformat("%s has no file to write. Paste the command instead.", p_client.name);
	}
	String fault;
	Dictionary root = _load(p_client, file, fault);
	Dictionary servers = fault.is_empty() ? _get_servers(root, p_client, fault) : Dictionary();
	if (!fault.is_empty()) {
		return fault;
	}
	root[p_client.root_key] = servers;
	servers[ENTRY_NAME] = _get_entry();
	return _save(file, root);
}

String AiClientConfig::disconnect(const AiClient &p_client) {
	const String file = get_file(p_client);
	if (file.is_empty() || !FileAccess::exists(file)) {
		return String();
	}
	String fault;
	Dictionary root = _load(p_client, file, fault);
	Dictionary servers = fault.is_empty() ? _get_servers(root, p_client, fault) : Dictionary();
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

String AiClientConfig::get_posix_quoted(const String &p_text) {
	bool is_plain = !p_text.is_empty();
	for (int i = 0; i < p_text.length(); i++) {
		is_plain = is_plain && _is_plain(p_text[i]);
	}
	return is_plain ? p_text : "'" + p_text.replace("'", "'\\''") + "'";
}

String AiClientConfig::get_windows_quoted(const String &p_text) {
	bool is_plain = !p_text.is_empty();
	for (int i = 0; i < p_text.length(); i++) {
		is_plain = is_plain && !is_whitespace(p_text[i]) && p_text[i] != '"';
	}
	return is_plain ? p_text : "\"" + p_text.replace("\"", "\\\"") + "\"";
}
