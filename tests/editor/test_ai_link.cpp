/**************************************************************************/
/*  test_ai_link.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_link)

#ifdef TOOLS_ENABLED

#include "core/containers/safe_refcount.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "editor/ai/ai_call_log.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_link_http.h"
#include "editor/ai/ai_link_record.h"
#include "editor/ai/ai_link_service.h"
#include "editor/ai/ai_live_link.h"
#include "editor/ai/ai_mcp_attach.h"
#include "editor/ai/ai_mcp_server.h"
#include "tests/ai_memory_store.h"
#include "tests/test_utils.h"

namespace TestAiLink {

const char *CALL_ECHO = R"json({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"echo","arguments":{}}})json";

const char *NEWEST_VERSION = "2026-07-28";

// A catalog with two tools. One answers and one fails, and the fixture counts the calls to the first.
class Tools {
	AiUndo undo;

public:
	AiCatalogue catalog;
	int echoed = 0;

	Tools() :
			undo([](const AiStep &) {}),
			catalog(undo) {
		AiTool echo;
		echo.name = "echo";
		echo.description = "Says a word.";
		echo.args.push_back(AiArg::text("word", "A word.").optional());
		echo.run = [this](const AiArgs &) {
			echoed++;
			return AiResult::ok();
		};
		catalog.add(echo);
		AiTool broken;
		broken.name = "broken";
		broken.description = "Always fails.";
		broken.run = [](const AiArgs &) { return AiResult::fail("not_found", "Nothing is here."); };
		catalog.add(broken);
	}
};

Dictionary _parse(const String &in_json) {
	return JSON::parse_string(in_json);
}

int _get_code(const Dictionary &in_reply) {
	return Dictionary(in_reply.get("error", Dictionary())).get("code", 0);
}

// The params of a request that names its version, as a client that sends no initialize writes them.
Dictionary _make_params(const Variant &in_version_arg) {
	Dictionary meta;
	meta["io.modelcontextprotocol/protocolVersion"] = in_version_arg;
	meta["io.modelcontextprotocol/clientCapabilities"] = Dictionary();
	Dictionary params;
	params["_meta"] = meta;
	return params;
}

String _make_request(const String &in_method, const Dictionary &in_params) {
	Dictionary request;
	request["jsonrpc"] = "2.0";
	request["id"] = 5;
	request["method"] = in_method;
	request["params"] = in_params;
	return JSON::stringify(request);
}

Dictionary _ask(AiMcpServer &in_server, const String &in_method, const Dictionary &in_params) {
	return _parse(in_server.handle(_make_request(in_method, in_params)));
}

Dictionary _make_call(const String &in_tool) {
	Dictionary params = _make_params(NEWEST_VERSION);
	params["name"] = in_tool;
	return params;
}

void _check_complete(const Dictionary &in_result) {
	CHECK(String(in_result["resultType"]) == "complete");
	const Dictionary about = Dictionary(in_result["_meta"])["io.modelcontextprotocol/serverInfo"];
	CHECK(String(about["name"]) == "orblit-editor");
	CHECK(String(about["version"]) == "9.9.9");
}

void _check_cache_hints(const Dictionary &in_result) {
	CHECK(int(in_result["ttlMs"]) > 0);
	CHECK(String(in_result["cacheScope"]) == "public");
}

Vector<uint8_t> _bytes_of(const String &in_text) {
	const CharString chars = in_text.utf8();
	Vector<uint8_t> bytes;
	bytes.resize(chars.length());
	memcpy(bytes.ptrw(), chars.get_data(), chars.length());
	return bytes;
}

String _fresh_file(const String &in_folder, const String &in_name_arg) {
	DirAccess::make_dir_recursive_absolute(in_folder);
	const String file = in_folder.path_join(in_name_arg);
	AiLinkRecord::remove(file);
	return file;
}

void _write_text(const String &in_file, const String &in_text) {
	DirAccess::make_dir_recursive_absolute(in_file.get_base_dir());
	const Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(in_text);
}

TEST_CASE("[Editor][AiLink] A request head is read and its blank line found") {
	const AiHttpHead head = AiHttpHead::parse("POST / HTTP/1.1\r\nHost: 127.0.0.1:9\r\nContent-Length: 12\r\nAuthorization: Bearer abc");
	CHECK(head.method == "POST");
	CHECK(head.path == "/");
	CHECK(head.get_header("host") == "127.0.0.1:9");
	CHECK(head.get_header("authorization") == "Bearer abc");
	CHECK(head.get_content_length() == 12);
	CHECK(AiHttpHead::parse("nonsense").method.is_empty());
	CHECK(AiHttpHead::parse("POST / HTTP/1.1\r\nContent-Length: ten").get_content_length() == -1);
	CHECK(AiHttpHead::find_end(_bytes_of("POST / HTTP/1.1\r\nHost: a\r\n\r\nbody")) == 24);
	CHECK(AiHttpHead::find_end(_bytes_of("POST / HTTP/1.1\r\nHost: a\r\n")) == -1);
}

TEST_CASE("[Editor][AiLink] The rules refuse in a fixed order") {
	const String good = "POST / HTTP/1.1\r\nHost: 127.0.0.1:77\r\nAuthorization: Bearer tok\r\nContent-Length: 5";
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good), "tok", 77) == 200);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good), "tok", 78) == 404);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good.replace("127.0.0.1", "evil.test")), "tok", 77) == 404);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good + "\r\nOrigin: https://evil.test"), "tok", 77) == 403);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good + "\r\nOrigin: https://evil.test"), "other", 77) == 403);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good), "other", 77) == 401);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good.replace("Bearer tok", "tok")), "tok", 77) == 401);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good.replace("POST", "GET")), "tok", 77) == 405);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good.replace("Content-Length: 5", "Content-Length: 99999999")), "tok", 77) == 413);
	CHECK(AiLinkRules::get_refusal(AiHttpHead::parse(good.replace("Content-Length: 5", "X: 1")), "tok", 77) == 413);
}

TEST_CASE("[Editor][AiLink] A response states the length of its body in bytes") {
	CHECK(AiLinkRules::build_response(202, String()).begins_with("HTTP/1.1 202 Accepted\r\n"));
	const String accented = String::chr(0xE9);
	const String response = AiLinkRules::build_response(200, accented);
	CHECK(response.contains("Content-Length: 2\r\n"));
	CHECK(response.ends_with("\r\n\r\n" + accented));
}

TEST_CASE("[Editor][AiLink] The server answers the four calls a client needs") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	String called;
	bool called_ok = false;
	server.set_on_call([&](const String &in_tool, bool in_ok_arg) {
		called = in_tool;
		called_ok = in_ok_arg;
	});

	const String started = server.handle(R"json({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05"}})json");
	CHECK(started.contains("\"id\":1,"));
	const Dictionary result = _parse(started)["result"];
	CHECK(String(result["protocolVersion"]) == "2024-11-05");
	CHECK(String(Dictionary(result["serverInfo"])["version"]) == "9.9.9");

	const Dictionary listed = _parse(server.handle(R"json({"jsonrpc":"2.0","id":"a","method":"tools/list"})json"));
	String names;
	for (const Variant &tool : Array(Dictionary(listed["result"])["tools"])) {
		names += String(Dictionary(tool)["name"]) + " ";
	}
	CHECK(names.contains("echo "));
	CHECK(names.contains("broken "));

	const Dictionary done = _parse(server.handle(CALL_ECHO));
	CHECK(bool(Dictionary(done["result"])["isError"]) == false);
	CHECK(tools.echoed == 1);
	CHECK(called == "echo");
	CHECK(called_ok);

	const Dictionary failed = _parse(server.handle(R"json({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"broken"}})json"));
	CHECK(bool(Dictionary(failed["result"])["isError"]) == true);
	CHECK(called == "broken");
	CHECK_FALSE(called_ok);
}

TEST_CASE("[Editor][AiLink] The server gives a notification no answer and a bad message an error") {
	Tools tools;
	AiMcpServer server(tools.catalog, "1");
	CHECK(server.handle(R"json({"jsonrpc":"2.0","method":"notifications/initialized"})json").is_empty());
	CHECK(server.handle(R"json({"jsonrpc":"2.0","method":"tools/call","params":{"name":"echo"}})json").is_empty());
	CHECK(tools.echoed == 1);
	CHECK(int(Dictionary(_parse(server.handle("not json"))["error"])["code"]) == -32700);
	CHECK(int(Dictionary(_parse(server.handle("[1]"))["error"])["code"]) == -32600);
	// A null id would look like a notification, so the tool must not run.
	CHECK(int(Dictionary(_parse(server.handle(R"json({"jsonrpc":"2.0","id":null,"method":"tools/call","params":{"name":"echo"}})json"))["error"])["code"]) == -32600);
	CHECK(tools.echoed == 1);
	CHECK(int(Dictionary(_parse(server.handle(R"json({"jsonrpc":"2.0","id":2,"method":"nothing"})json"))["error"])["code"]) == -32601);
	CHECK(int(Dictionary(_parse(server.handle(R"json({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{}})json"))["error"])["code"]) == -32602);
}

TEST_CASE("[Editor][AiLink] A client that opens with initialize gets the version it asks for") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	const auto open_with = [&server](const String &in_version_arg) {
		Dictionary params;
		params["protocolVersion"] = in_version_arg;
		return Dictionary(_ask(server, "initialize", params)["result"]);
	};
	for (const String &known : { "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" }) {
		CHECK(String(open_with(known)["protocolVersion"]) == known);
	}
	CHECK(String(open_with("1999-01-01")["protocolVersion"]) == "2025-11-25");
	// This one has no initialize, so a client that sends one is offered the newest that has.
	CHECK(String(open_with(NEWEST_VERSION)["protocolVersion"]) == "2025-11-25");
}

TEST_CASE("[Editor][AiLink] Answers to a client that opened with initialize keep their old shape") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	const Dictionary pinged = _ask(server, "ping", Dictionary());
	REQUIRE(pinged.has("result"));
	CHECK(Dictionary(pinged["result"]).is_empty());
	const Dictionary listed = _ask(server, "tools/list", Dictionary())["result"];
	CHECK(listed.size() == 1);
	CHECK(listed.has("tools"));
	Dictionary unknown;
	unknown["name"] = "nothing";
	const Dictionary called = _ask(server, "tools/call", unknown)["result"];
	CHECK(called.size() == 2);
	CHECK(bool(called["isError"]));
	// A client of any version may send _meta, such as a progress token, and that alone does not name a version.
	Dictionary meta;
	meta["progressToken"] = 1;
	Dictionary params;
	params["_meta"] = meta;
	CHECK_FALSE(Dictionary(_ask(server, "tools/list", params)["result"]).has("resultType"));
}

TEST_CASE("[Editor][AiLink] A request that names its version is served without initialize") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");

	const String discovered = server.handle(_make_request("server/discover", _make_params(NEWEST_VERSION)));
	CHECK(discovered.contains("\"ttlMs\":300000"));
	const Dictionary found = _parse(discovered)["result"];
	_check_complete(found);
	_check_cache_hints(found);
	const Array versions = found["supportedVersions"];
	REQUIRE(versions.size() == 1);
	CHECK(String(versions[0]) == NEWEST_VERSION);
	CHECK(Dictionary(found["capabilities"]).has("tools"));
	CHECK(String(found["instructions"]).contains("guide"));

	const Dictionary listed = _ask(server, "tools/list", _make_params(NEWEST_VERSION))["result"];
	_check_complete(listed);
	_check_cache_hints(listed);

	const Dictionary done = _ask(server, "tools/call", _make_call("echo"))["result"];
	_check_complete(done);
	CHECK_FALSE(done.has("ttlMs"));
	CHECK_FALSE(bool(done["isError"]));
	CHECK(tools.echoed == 1);

	const Dictionary failed = _ask(server, "tools/call", _make_call("broken"))["result"];
	_check_complete(failed);
	CHECK(bool(failed["isError"]));
}

TEST_CASE("[Editor][AiLink] A request that names its version is refused what that version leaves out") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	for (const String &gone : { "initialize", "ping", "logging/setLevel", "subscriptions/listen" }) {
		CHECK(_get_code(_ask(server, gone, _make_params(NEWEST_VERSION))) == -32601);
	}
	CHECK(_get_code(_ask(server, "tools/call", _make_call("nothing"))) == -32602);
	CHECK(_get_code(_ask(server, "tools/call", _make_params(NEWEST_VERSION))) == -32602);
	CHECK(_get_code(_ask(server, "server/discover", Dictionary())) == -32602);
	CHECK(_get_code(_ask(server, "tools/list", _make_params(3))) == -32602);
	Dictionary bare = _make_params(NEWEST_VERSION);
	Dictionary(bare["_meta"]).erase("io.modelcontextprotocol/clientCapabilities");
	CHECK(_get_code(_ask(server, "tools/list", bare)) == -32602);
	CHECK(tools.echoed == 0);
}

TEST_CASE("[Editor][AiLink] A version the server does not know is an error that lists the ones it does") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	// The second one is known, but only to a client that opens with initialize.
	for (const String &asked : { "1900-01-01", "2025-11-25" }) {
		const Dictionary reply = _ask(server, "server/discover", _make_params(asked));
		CHECK(_get_code(reply) == -32022);
		CHECK(int(reply["id"]) == 5);
		const Dictionary data = Dictionary(reply["error"])["data"];
		CHECK(String(data["requested"]) == asked);
		const Array supported = data["supported"];
		REQUIRE(supported.size() == 1);
		CHECK(String(supported[0]) == NEWEST_VERSION);
	}
	Dictionary call = _make_params("1900-01-01");
	call["name"] = "echo";
	CHECK(_get_code(_ask(server, "tools/call", call)) == -32022);
	CHECK(tools.echoed == 0);
	// An error with no details has no data at all.
	CHECK_FALSE(Dictionary(_ask(server, "nothing", Dictionary())["error"]).has("data"));
}

TEST_CASE("[Editor][AiLink] The tools are listed in the order they were added, every time") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	const String request = _make_request("tools/list", _make_params(NEWEST_VERSION));
	const String first = server.handle(request);
	const Array listed = Dictionary(_parse(first)["result"])["tools"];
	REQUIRE(listed.size() == 3);
	CHECK(String(Dictionary(listed[0])["name"]) == "batch");
	CHECK(String(Dictionary(listed[1])["name"]) == "echo");
	CHECK(String(Dictionary(listed[2])["name"]) == "broken");
	CHECK_FALSE(server.handle(CALL_ECHO).is_empty());
	CHECK(server.handle(request) == first);
}

TEST_CASE("[Editor][AiLink] The call log keeps the newest calls and no arguments") {
	int clock = 0;
	AiCallLog log([&clock]() { return itos(clock++); }, 2);
	int added = 0;
	log.set_on_added([&added]() { added++; });
	log.add("one", true);
	log.add("two", false);
	log.add("three", true);
	CHECK(added == 3);
	REQUIRE(log.get_recent().size() == 2);
	CHECK(log.get_recent().front()->get().tool == "two");
	CHECK_FALSE(log.get_recent().front()->get().ok);
	CHECK(log.get_recent().back()->get().tool == "three");
	CHECK(log.get_recent().back()->get().at == "2");
}

TEST_CASE("[Editor][AiLink] A link record holds a port and a token for its owner only") {
	CHECK_FALSE(AiLinkRecord().is_open());
	CHECK_FALSE(AiLinkRecord(0, "t").is_open());
	CHECK_FALSE(AiLinkRecord(70000, "t").is_open());
	CHECK_FALSE(AiLinkRecord(4000, String()).is_open());

	const String folder = TestUtils::get_temp_path("ai_link_record");
	const String file = _fresh_file(folder, "link.json");
	const String token = AiLinkRecord::make_token();
	CHECK(token.length() == 64);
	CHECK(token != AiLinkRecord::make_token());
	REQUIRE(AiLinkRecord(4242, token).write(file) == OK);
	const AiLinkRecord back = AiLinkRecord::read(file);
	CHECK(back.is_open());
	CHECK(back.get_port() == 4242);
	CHECK(back.get_token() == token);
#ifndef WINDOWS_ENABLED
	CHECK(int(FileAccess::get_unix_permissions(file)) == 0600);
	CHECK(int(FileAccess::get_unix_permissions(folder)) == 0700);
#endif
	_write_text(file, "{\"port\":4242}");
	CHECK_FALSE(AiLinkRecord::read(file).is_open());
	_write_text(file, "not json");
	CHECK_FALSE(AiLinkRecord::read(file).is_open());
	AiLinkRecord::remove(file);
	CHECK_FALSE(AiLinkRecord::read(file).is_open());
}

TEST_CASE("[Editor][AiLink] Each project has its own record file") {
	const String folder = TestUtils::get_temp_path("ai_link_paths");
	const String first = AiLinkRecord::get_path_for(folder, "/projects/a");
	CHECK(first != AiLinkRecord::get_path_for(folder, "/projects/b"));
	CHECK(first.get_base_dir() == folder);
	CHECK(first.get_file().length() == 16 + 5);
}

AiClient _find_client(const String &in_name_arg) {
	for (const AiClient &client : AiClientConfig::get_clients()) {
		if (client.name == in_name_arg) {
			return client;
		}
	}
	return AiClient();
}

TEST_CASE("[Editor][AiLink] Connecting a client keeps its other entries as they were") {
	const String home = TestUtils::get_temp_path("ai_link_home");
	AiClientConfig config(home, home, "/apps/orblit", "/projects/a b");
	const AiClient client = _find_client("Cursor");
	const String file = _fresh_file(home.path_join(".cursor"), "mcp.json");
	_write_text(file, "{\"theme\":\"dark\",\"mcpServers\":{\"other\":{\"command\":\"x\",\"port\":8080}}}");
	CHECK_FALSE(config.is_connected(client));

	CHECK(config.connect(client).is_empty());
	CHECK(config.is_connected(client));
	const String text = FileAccess::get_file_as_string(file);
	CHECK(text.contains("8080"));
	CHECK_FALSE(text.contains("8080."));
	CHECK_FALSE(text.contains("token"));
	const Dictionary root = _parse(text);
	CHECK(String(root["theme"]) == "dark");
	const Dictionary servers = root["mcpServers"];
	CHECK(servers.has("other"));
	const Dictionary entry = servers["orblit"];
	CHECK(String(entry["command"]) == "/apps/orblit");
	CHECK(Array(entry["args"]).size() == 4);
	CHECK(String(Array(entry["args"])[3]) == "/projects/a b");

	CHECK(config.disconnect(client).is_empty());
	CHECK_FALSE(config.is_connected(client));
	CHECK(_parse(FileAccess::get_file_as_string(file)).has("theme"));
	CHECK(Dictionary(_parse(FileAccess::get_file_as_string(file))["mcpServers"]).has("other"));
}

#ifndef WINDOWS_ENABLED
// The editor turns this on, and it writes a file under a temporary name first.
TEST_CASE("[Editor][AiLink] Owner only files stay owner only when saves go through a temporary file") {
	const bool was_on = FileAccess::is_backup_save_enabled();
	FileAccess::set_backup_save(true);

	const String file = _fresh_file(TestUtils::get_temp_path("ai_link_backup"), "link.json");
	const Error recorded = AiLinkRecord(4242, "t").write(file);

	const String home = TestUtils::get_temp_path("ai_link_backup_home");
	AiClientConfig config(home, home, "/apps/orblit", "/projects/a");
	const AiClient client = _find_client("Cursor");
	const String client_file = _fresh_file(home.path_join(".cursor"), "mcp.json");
	_write_text(client_file, "{}");
	const Error closed = FileAccess::set_unix_permissions(client_file, FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER);
	const String fault = config.connect(client);

	FileAccess::set_backup_save(was_on);
	REQUIRE(recorded == OK);
	REQUIRE(closed == OK);
	CHECK(fault.is_empty());
	CHECK(int(FileAccess::get_unix_permissions(file)) == 0600);
	CHECK(int(FileAccess::get_unix_permissions(client_file)) == 0600);
}
#endif

TEST_CASE("[Editor][AiLink] A file that is not plain JSON is left alone") {
	const String home = TestUtils::get_temp_path("ai_link_odd");
	AiClientConfig config(home, home, "/apps/orblit", "/projects/a");
	const AiClient client = _find_client("Cursor");
	const String file = _fresh_file(home.path_join(".cursor"), "mcp.json");
	const String commented = "// mine\n{\"mcpServers\":{}}";
	_write_text(file, commented);
	CHECK_FALSE(config.connect(client).is_empty());
	CHECK(FileAccess::get_file_as_string(file) == commented);
	_write_text(file, "[1]");
	CHECK_FALSE(config.connect(client).is_empty());
	_write_text(file, "{\"mcpServers\":3}");
	CHECK_FALSE(config.connect(client).is_empty());
	CHECK(FileAccess::get_file_as_string(file) == "{\"mcpServers\":3}");
}

TEST_CASE("[Editor][AiLink] A client opened on another project keeps its entry") {
	const String home = TestUtils::get_temp_path("ai_link_other");
	AiClientConfig first(home, home, "/apps/orblit", "/projects/a");
	AiClientConfig second(home, home, "/apps/orblit", "/projects/b");
	const AiClient client = _find_client("VS Code");
	const String file = _fresh_file(home.path_join("Code/User"), "mcp.json");
	CHECK(first.connect(client).is_empty());
	CHECK(second.disconnect(client).is_empty());
	CHECK(first.is_connected(client));
	CHECK_FALSE(second.is_connected(client));
	CHECK(Dictionary(_parse(FileAccess::get_file_as_string(file))["servers"]).has("orblit"));
}

TEST_CASE("[Editor][AiLink] A client with no file gets a command to paste") {
	AiClientConfig config("/home/me", "/home/me/.config", "/apps/my orblit", "/projects/a b");
	const AiClient claude_code = _find_client("Claude Code");
	CHECK(config.get_file(claude_code).is_empty());
	CHECK(config.connect(claude_code).contains("Paste"));
#ifndef WINDOWS_ENABLED
	CHECK(config.get_paste_text(claude_code) == "claude mcp add orblit -- '/apps/my orblit' --mcp --attach --project '/projects/a b'");
#endif
	CHECK(config.get_file(_find_client("Cursor")) == "/home/me/.cursor/mcp.json");
	CHECK(AiClientConfig("", "", "/a", "/b").get_file(_find_client("Cursor")).is_empty());
}

TEST_CASE("[Editor][AiLink] Quoting suits the shell it is for") {
	CHECK(AiClientConfig::get_posix_quoted("/usr/bin/orblit") == "/usr/bin/orblit");
	CHECK(AiClientConfig::get_posix_quoted("it's") == "'it'\\''s'");
	CHECK(AiClientConfig::get_posix_quoted(String()) == "''");
	CHECK(AiClientConfig::get_windows_quoted("C:\\Orblit\\orblit.exe") == "C:\\Orblit\\orblit.exe");
	CHECK(AiClientConfig::get_windows_quoted("C:\\My Files\\orblit.exe") == "\"C:\\My Files\\orblit.exe\"");
	CHECK(AiClientConfig::get_windows_quoted("a\"b") == "\"a\\\"b\"");
}

AiMcpAttach::Post _make_post(bool in_reached, int in_status, const String &in_body, String *out_token_arg = nullptr) {
	return [=](int, const String &in_token, const String &) {
		if (out_token_arg) {
			*out_token_arg = in_token;
		}
		AiMcpAttach::Reply reply;
		reply.reached = in_reached;
		reply.status = in_status;
		reply.body = in_body;
		return reply;
	};
}

TEST_CASE("[Editor][AiLink] The relay answers a client for every way the editor can reply") {
	const AiLinkRecord open(4000, "tok");
	const String line = R"json({"jsonrpc":"2.0","id":7,"method":"ping"})json";
	const String notice = R"json({"jsonrpc":"2.0","method":"notifications/initialized"})json";
	String token;

	CHECK(AiMcpAttach::answer(open, _make_post(true, 200, "{\"ok\":1}", &token), line) == "{\"ok\":1}");
	CHECK(token == "tok");
	CHECK(AiMcpAttach::answer(open, _make_post(true, 202, String()), notice).is_empty());

	const Dictionary shut = _parse(AiMcpAttach::answer(AiLinkRecord(), _make_post(true, 200, "{}"), line));
	CHECK(int(Dictionary(shut["error"])["code"]) == AiMcpAttach::UNAVAILABLE);
	CHECK(int(shut["id"]) == 7);
	CHECK(AiMcpAttach::answer(AiLinkRecord(), _make_post(true, 200, "{}"), notice).is_empty());

	const Dictionary lost = _parse(AiMcpAttach::answer(open, _make_post(false, 0, String()), line));
	CHECK(int(Dictionary(lost["error"])["code"]) == AiMcpAttach::UNAVAILABLE);
	const Dictionary refused = _parse(AiMcpAttach::answer(open, _make_post(true, 401, String()), line));
	CHECK(String(Dictionary(refused["error"])["message"]).contains("401"));
	CHECK(AiMcpAttach::answer(open, _make_post(true, 401, String()), notice).is_empty());
}

// A client that probes takes any error but the protocol's own as a server that needs initialize. The server answers
// both ways of opening, so the client connects by either one once the editor is open.
TEST_CASE("[Editor][AiLink] A client that probed a closed editor connects once it opens") {
	Tools tools;
	AiMcpServer server(tools.catalog, "9.9.9");
	const AiMcpAttach::Post post = [&server](int, const String &, const String &in_message) {
		AiMcpAttach::Reply reply;
		reply.reached = true;
		reply.status = 200;
		reply.body = server.handle(in_message);
		return reply;
	};
	const AiLinkRecord open(4000, "tok");
	CHECK((AiMcpAttach::UNAVAILABLE > -32020 || AiMcpAttach::UNAVAILABLE < -32099));

	const String probe = _make_request("server/discover", _make_params(NEWEST_VERSION));
	const String start = R"json({"jsonrpc":"2.0","id":5,"method":"initialize","params":{"protocolVersion":"2025-11-25"}})json";
	for (const String &line : { probe, start }) {
		CHECK(_get_code(_parse(AiMcpAttach::answer(AiLinkRecord(), post, line))) == AiMcpAttach::UNAVAILABLE);
		CHECK(_parse(AiMcpAttach::answer(open, post, line)).has("result"));
	}
}

TEST_CASE("[Editor][AiLink] The relay reads the record again for each line") {
	const String file = _fresh_file(TestUtils::get_temp_path("ai_link_relay"), "link.json");
	List<String> input;
	input.push_back(R"json({"jsonrpc":"2.0","id":1,"method":"ping"})json");
	input.push_back("");
	input.push_back(R"json({"jsonrpc":"2.0","id":2,"method":"ping"})json");
	Vector<String> output;
	Vector<String> tokens;
	AiMcpAttach::run(
			file,
			[&](int, const String &in_token, const String &) {
				tokens.push_back(in_token);
				AiMcpAttach::Reply reply;
				reply.reached = true;
				reply.status = 200;
				reply.body = "{}";
				return reply;
			},
			[&](String &out_line_arg) {
				if (input.is_empty()) {
					return false;
				}
				out_line_arg = input.front()->get();
				input.pop_front();
				// The editor opens between the first line and the second.
				if (output.size() == 1) {
					CHECK(AiLinkRecord(4000, "late").write(file) == OK);
				}
				return true;
			},
			[&](const String &in_line) { output.push_back(in_line); });
	CHECK(output.size() == 2);
	REQUIRE(tokens.size() == 1);
	CHECK(tokens[0] == "late");
	CHECK(String(Dictionary(_parse(output[0])["error"])["message"]).contains("No editor"));
	AiLinkRecord::remove(file);
}

// A client on a thread of its own, because the main thread has to run the tool.
class Caller {
	int port;
	String token;
	String message;
	SafeFlag finished;
	Thread thread;

	static void _run(void *in_caller) {
		Caller *caller = static_cast<Caller *>(in_caller);
		caller->reply = AiMcpAttach::post_http(caller->port, caller->token, caller->message);
		caller->finished.set();
	}

public:
	AiMcpAttach::Reply reply;

	Caller(int in_port_arg, const String &in_token, const String &in_message) :
			port(in_port_arg), token(in_token), message(in_message) {
		thread.start(_run, this);
	}

	// Runs the tools the link asks the main thread for until the caller has its answer. A caller that waits too long
	// is let go by the abort, so the join below cannot hang.
	void serve(const std::function<void()> &in_abort) {
		const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + 10000;
		while (!finished.is_set() && OS::get_singleton()->get_ticks_msec() < deadline) {
			MessageQueue::get_singleton()->flush();
			OS::get_singleton()->delay_usec(1000);
		}
		if (!finished.is_set()) {
			in_abort();
		}
		thread.wait_to_finish();
	}
};

TEST_CASE("[Editor][AiLink] The live link runs a call on the main thread behind a token") {
	Tools tools;
	AiMcpServer server(tools.catalog, "1");
	AiLiveLink link;
	const auto stop_link = [&link]() { link.stop(); };
	REQUIRE(link.start("secret", [&server](const String &in_message) { return server.handle(in_message); }) == OK);
	CHECK(link.is_on());
	CHECK(link.start("again", nullptr) == ERR_ALREADY_IN_USE);
	CHECK(link.get_port() > 0);

	Caller wrong(link.get_port(), "guess", CALL_ECHO);
	wrong.serve(stop_link);
	CHECK(wrong.reply.reached);
	CHECK(wrong.reply.status == 401);
	CHECK(tools.echoed == 0);

	Caller right(link.get_port(), "secret", CALL_ECHO);
	right.serve(stop_link);
	CHECK(right.reply.status == 200);
	CHECK(right.reply.body.contains("\"id\":3,"));
	CHECK(tools.echoed == 1);

	Caller notice(link.get_port(), "secret", R"json({"jsonrpc":"2.0","method":"notifications/initialized"})json");
	notice.serve(stop_link);
	CHECK(notice.reply.status == 202);

	link.stop();
	CHECK_FALSE(link.is_on());
}

TEST_CASE("[Editor][AiLink] The service keeps the choice, the record and the log") {
	Tools tools;
	AiMemoryStore memory;
	AiLinkSetup setup;
	setup.version = "1";
	setup.record_file = _fresh_file(TestUtils::get_temp_path("ai_link_service"), "link.json");
	setup.store = memory.get_store();
	setup.get_time = []() { return String("12:00:00"); };

	{
		AiLinkService service(tools.catalog, setup);
		CHECK(service.restore() == OK);
		CHECK_FALSE(service.is_on());

		REQUIRE(service.set_on(true) == OK);
		CHECK(service.is_on());
		const AiLinkRecord record = AiLinkRecord::read(setup.record_file);
		REQUIRE(record.is_open());
		CHECK(record.get_port() > 0);
		CHECK(record.get_token().length() == 64);

		Caller caller(record.get_port(), record.get_token(), CALL_ECHO);
		caller.serve([&service]() { (void)service.set_on(false); });
		REQUIRE(service.get_log().get_recent().size() == 1);
		CHECK(service.get_log().get_recent().front()->get().tool == "echo");
		CHECK(service.get_log().get_recent().front()->get().at == "12:00:00");

		REQUIRE(service.set_on(false) == OK);
		CHECK_FALSE(service.is_on());
		CHECK_FALSE(AiLinkRecord::read(setup.record_file).is_open());
		REQUIRE(service.set_on(true) == OK);
	}
	// The editor closed with the link on, so the choice stays and the record is gone.
	CHECK_FALSE(AiLinkRecord::read(setup.record_file).is_open());
	AiLinkService again(tools.catalog, setup);
	CHECK(again.restore() == OK);
	CHECK(again.is_on());
}

} // namespace TestAiLink

#endif // TOOLS_ENABLED
