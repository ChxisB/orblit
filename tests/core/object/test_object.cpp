/**************************************************************************/
/*  test_object.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_object)

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/object.h"
#include "core/object/script_language.h"
#include "tests/signal_watcher.h"
#include "tests/test_tools.h"

namespace TestObject {

constexpr const char *PING = "pinged";

// Exposes one integer through bound accessors, so Object::set and Object::get have a registered property to reach.
class IntegerProperty : public Object {
	ORBLIT_CLASS(IntegerProperty, Object);

	int amount = 0;

protected:
	static void register_members() {
		ClassRegistry::bind_method(D_METHOD("set_amount", "amount"), &IntegerProperty::set_amount);
		ClassRegistry::bind_method(D_METHOD("get_amount"), &IntegerProperty::get_amount);
		ADD_PROPERTY(PropertyInfo(Variant::INT, "amount"), "set_amount", "get_amount");
	}

public:
	void set_amount(int in_amount) { amount = in_amount; }
	int get_amount() const { return amount; }
};

// Remembers the last property written to it and does nothing else.
class ScriptStub : public ScriptInstance {
	StringName stored_name = "NO_NAME";
	Variant stored_value;

public:
	bool set(const StringName &in_name, const Variant &in_value) override {
		stored_name = in_name;
		stored_value = in_value;
		return true;
	}

	bool get(const StringName &in_name, Variant &out_value) const override {
		if (in_name != stored_name) {
			return false;
		}
		out_value = stored_value;
		return true;
	}

	void get_property_list(List<PropertyInfo> *) const override {}
	Variant::Type get_property_type(const StringName &, bool *) const override { return Variant::NIL; }
	void validate_property(PropertyInfo &) const override {}
	bool property_can_revert(const StringName &) const override { return false; }
	bool property_get_revert(const StringName &, Variant &) const override { return false; }
	void get_method_list(List<MethodInfo> *) const override {}
	bool has_method(const StringName &) const override { return false; }

	int get_method_argument_count(const StringName &, bool *out_valid = nullptr) const override {
		if (out_valid) {
			*out_valid = false;
		}
		return 0;
	}

	Variant callp(const StringName &, const Variant **, int, Callable::CallError &) override { return Variant(); }
	void notification(int, bool = false) override {}
	Script *get_script() const override { return nullptr; }
	const Variant get_rpc_config() const override { return Variant(); }
	ScriptLanguage *get_language() override { return nullptr; }
};

// An Object with a ScriptStub attached.
struct ScriptedObject {
	Object object;
	ScriptStub *script = heap_new(ScriptStub);

	ScriptedObject() { object.set_script_instance(script); }
	// An object on the stack never runs the step that frees its script.
	~ScriptedObject() { object.set_script_instance(nullptr); }
};

int count_metadata(const Object &in_object) {
	List<StringName> names;
	in_object.get_meta_list(&names);
	return names.size();
}

int count_signals(const Object &in_object) {
	List<MethodInfo> signals;
	in_object.get_signal_list(&signals);
	return signals.size();
}

// Connections this object made through its own signals.
int count_outgoing(const Object &in_object) {
	List<Object::Connection> connections;
	in_object.get_all_signal_connections(&connections);
	return connections.size();
}

// Connections other objects made to this object's methods.
int count_incoming(const Object &in_object) {
	List<Object::Connection> connections;
	in_object.get_signals_connected_to_this(&connections);
	return connections.size();
}

TEST_CASE("[Object] A plain Object knows its own class name") {
	Object object;

	CHECK(object.is_class("Object"));
	CHECK_FALSE(object.is_class("NoSuchClass"));
	CHECK_EQ(String(object.get_class()), "Object");
	CHECK_EQ(String(object.get_class_name()), "Object");
	CHECK_EQ(String(object.get_static_class_name()), "Object");
	CHECK_EQ(String(object.get_save_class()), "Object");
}

TEST_CASE("[Object] A registered subclass reports its own name and its parent") {
	ORBLIT_REGISTER_CLASS(IntegerProperty);
	IntegerProperty holder;

	CHECK(holder.is_class("IntegerProperty"));
	CHECK(holder.is_class("Object"));
	CHECK_EQ(String(holder.get_class()), "IntegerProperty");
}

TEST_CASE("[Object] Metadata can be stored, replaced and removed") {
	Object object;
	CHECK_FALSE(object.has_meta("tint"));

	object.set_meta("tint", Color(0, 1, 0));
	CHECK(object.has_meta("tint"));
	CHECK(Color(object.get_meta("tint")).is_equal_approx(Color(0, 1, 0)));
	CHECK_EQ(count_metadata(object), 1);

	object.set_meta("tint", 5);
	CHECK_EQ(int(object.get_meta("tint")), 5);
	CHECK_EQ(count_metadata(object), 1);

	object.remove_meta("tint");
	CHECK_FALSE(object.has_meta("tint"));
	CHECK_EQ(count_metadata(object), 0);
}

TEST_CASE("[Object] Missing metadata is not an error unless it is read without a default") {
	Object object;
	ErrorDetector detector;

	object.remove_meta("never_stored");
	CHECK_EQ(int(object.get_meta("never_stored", 42)), 42);
	CHECK_FALSE(detector.has_error);

	MUTE_ERROR_PRINTING;
	CHECK_EQ(object.get_meta("never_stored"), Variant());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Object] Merging metadata copies names across and lets the source win") {
	Object destination;
	Object source;
	destination.set_meta("shared", "text");
	destination.set_meta("only_here", 123);
	source.set_meta("shared", Color(0, 1, 0));
	source.set_meta("only_there", "other");

	destination.merge_meta_from(&source);

	CHECK(Color(destination.get_meta("shared")).is_equal_approx(Color(0, 1, 0)));
	CHECK_EQ(int(destination.get_meta("only_here")), 123);
	CHECK_EQ(String(destination.get_meta("only_there")), "other");
	CHECK_EQ(count_metadata(destination), 3);
	CHECK_EQ(count_metadata(source), 2);
}

TEST_CASE("[Object] Instance ids resolve through the registry until the object is deleted") {
	Object *first = heap_new(Object);
	Object *second = heap_new(Object);
	const ObjectID first_id = first->get_instance_id();

	CHECK_FALSE(first->is_ref_counted());
	CHECK_NE(first_id, second->get_instance_id());
	CHECK_EQ(ObjectRegistry::get_instance(first_id), first);
	CHECK_EQ(ObjectRegistry::get_instance(second->get_instance_id()), second);

	heap_delete(first);
	CHECK_EQ(ObjectRegistry::get_instance(first_id), nullptr);
	heap_delete(second);

	Ref<RefCounted> counted;
	counted.instantiate();
	CHECK(counted->is_ref_counted());
}

TEST_CASE("[Object] Writing a property reaches the attached script instance") {
	ScriptedObject scripted;
	const Variant values[] = { 100, "text", Color(1, 0, 0) };

	for (const Variant &value : values) {
		bool valid = false;
		scripted.object.set("some_name", value, &valid);
		CHECK(valid);

		Variant stored;
		CHECK(scripted.script->get("some_name", stored));
		CHECK_EQ(stored, value);
	}
}

TEST_CASE("[Object] Reading a property asks the attached script instance first") {
	ScriptedObject scripted;
	scripted.script->set("some_name", 100);

	bool valid = false;
	CHECK_EQ(scripted.object.get("some_name", &valid), Variant(100));
	CHECK(valid);

	valid = true;
	scripted.object.get("another_name", &valid);
	CHECK_FALSE(valid);
}

TEST_CASE("[Object] Registered properties go through their bound accessors") {
	ORBLIT_REGISTER_CLASS(IntegerProperty);
	IntegerProperty holder;

	for (const int amount : { 100, -3, 0 }) {
		bool written = false;
		holder.set("amount", amount, &written);
		CHECK(written);
		CHECK_EQ(holder.get_amount(), amount);

		holder.set_amount(amount + 1);
		bool read = false;
		CHECK_EQ(holder.get("amount", &read), Variant(amount + 1));
		CHECK(read);
	}
}

TEST_CASE("[Object] The script property is stored as a plain value") {
	Object object;
	CHECK_EQ(object.get_script(), Variant());

	bool valid = false;
	object.set(CoreStringName(script), Variant(), &valid);
	CHECK(valid);
	CHECK_EQ(object.get_script(), Variant());

	valid = false;
	CHECK_EQ(object.get(CoreStringName(script), &valid), Variant());
	CHECK(valid);
}

TEST_CASE("[Object] Unknown property names are reported as invalid") {
	Object object;
	const StringName unknown = "no_such_property";

	bool write_valid = true;
	object.set(unknown, 7, &write_valid);
	CHECK_FALSE(write_valid);

	bool read_valid = true;
	CHECK_EQ(object.get(unknown, &read_valid), Variant());
	CHECK_FALSE(read_valid);
}

TEST_CASE("[Object] A user signal shows up in the signal list") {
	Object object;
	const int before = count_signals(object);
	CHECK_FALSE(object.has_signal(PING));

	object.add_user_signal(MethodInfo(PING));

	CHECK(object.has_signal(PING));
	CHECK_EQ(count_signals(object), before + 1);
}

TEST_CASE("[Object] Rejected user signals leave the signal list alone") {
	Object object;
	object.add_user_signal(MethodInfo(PING));
	const int expected = count_signals(object);

	// In turn: already added, built in, and nameless.
	for (const char *name : { PING, "script_changed", "" }) {
		const bool existed = object.has_signal(name);

		MUTE_ERROR_PRINTING;
		object.add_user_signal(MethodInfo(name));
		UNMUTE_ERROR_PRINTING;

		CHECK_EQ(object.has_signal(name), existed);
		CHECK_EQ(count_signals(object), expected);
	}
}

TEST_CASE("[Object] Connections are dropped when the other end is destroyed") {
	Object survivor;
	survivor.add_user_signal(MethodInfo(PING));
	const Callable survivor_method = member_callable(&survivor, &Object::notify_property_list_changed);

	{
		Object visitor;
		visitor.add_user_signal(MethodInfo(PING));
		const Callable visitor_method = member_callable(&visitor, &Object::notify_property_list_changed);

		// Only the signal that exists gets connected.
		MUTE_ERROR_PRINTING;
		visitor.connect("no_such_signal", survivor_method);
		UNMUTE_ERROR_PRINTING;
		visitor.connect(PING, survivor_method);
		CHECK_EQ(count_outgoing(survivor), 0);
		CHECK_EQ(count_incoming(survivor), 1);

		MUTE_ERROR_PRINTING;
		survivor.connect("no_such_signal", visitor_method);
		UNMUTE_ERROR_PRINTING;
		survivor.connect(PING, visitor_method);
		CHECK_EQ(count_outgoing(survivor), 1);
		CHECK_EQ(count_incoming(survivor), 1);
	}

	CHECK_EQ(count_outgoing(survivor), 0);
	CHECK_EQ(count_incoming(survivor), 0);
}

TEST_CASE("[Object] Connecting twice is refused and disconnecting removes the connection") {
	Object emitter;
	Object listener;
	emitter.add_user_signal(MethodInfo(PING));
	const Callable method = member_callable(&listener, &Object::notify_property_list_changed);

	CHECK_FALSE(emitter.is_connected(PING, method));
	CHECK_EQ(emitter.connect(PING, method), OK);
	CHECK(emitter.is_connected(PING, method));

	MUTE_ERROR_PRINTING;
	CHECK_NE(emitter.connect(PING, method), OK);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(count_outgoing(emitter), 1);

	emitter.disconnect(PING, method);
	CHECK_FALSE(emitter.is_connected(PING, method));
	CHECK_EQ(count_outgoing(emitter), 0);
}

TEST_CASE("[Object] Many connections can be made, refused as duplicates, and removed") {
	constexpr int LISTENER_COUNT = 100;
	Object emitter;
	emitter.add_user_signal(MethodInfo(PING));
	Object listeners[LISTENER_COUNT];

	// Only the first round adds anything. The later rounds are all duplicates.
	for (int round = 0; round < 4; round++) {
		MUTE_ERROR_PRINTING;
		for (Object &listener : listeners) {
			emitter.connect(PING, member_callable(&listener, &Object::notify_property_list_changed));
		}
		UNMUTE_ERROR_PRINTING;
		CHECK_EQ(count_outgoing(emitter), LISTENER_COUNT);
	}

	for (Object &listener : listeners) {
		emitter.disconnect(PING, member_callable(&listener, &Object::notify_property_list_changed));
	}
	CHECK_EQ(count_outgoing(emitter), 0);
}

TEST_CASE("[Object] Emitting a signal that was never declared is unavailable") {
	Object object;
	CHECK_EQ(object.emit_signal("never_declared"), ERR_UNAVAILABLE);
}

// The watcher keeps one argument list for each emission it saw.
Array watcher_record(std::initializer_list<Array> in_emissions) {
	Array record;
	for (const Array &arguments : in_emissions) {
		record.push_back(arguments);
	}
	return record;
}

TEST_CASE("[Object] A watcher sees each emission of a signal without arguments") {
	Object object;
	object.add_user_signal(MethodInfo(PING));

	SIGNAL_WATCH(&object, PING);
	SIGNAL_CHECK_FALSE(PING);

	CHECK_EQ(object.emit_signal(PING), OK);
	SIGNAL_CHECK(PING, watcher_record({ Array() }));

	CHECK_EQ(object.emit_signal(PING), OK);
	CHECK_EQ(object.emit_signal(PING), OK);
	SIGNAL_CHECK(PING, watcher_record({ Array(), Array() }));

	SIGNAL_UNWATCH(&object, PING);
}

// Receives signals with a fixed number of arguments and keeps what it was given.
class ArgumentRecorder : public Object {
	ORBLIT_CLASS(ArgumentRecorder, Object);

public:
	Vector<Variant> received;

	void take_one(Variant in_first) { received = { in_first }; }
	void take_two(Variant in_first, Variant in_second) { received = { in_first, in_second }; }
	void take_three(Variant in_first, Variant in_second, Variant in_third) { received = { in_first, in_second, in_third }; }
};

TEST_CASE("[Object] Emitted arguments reach the connected callable in order") {
	Object source;
	source.add_user_signal(MethodInfo(PING));
	ArgumentRecorder recorder;
	CHECK_EQ(source.connect(PING, member_callable(&recorder, &ArgumentRecorder::take_two)), OK);

	source.emit_signal(PING, 1, "two");
	CHECK_EQ(recorder.received, Vector<Variant>({ 1, "two" }));

	source.emit_signal(PING, "again", 3.5);
	CHECK_EQ(recorder.received, Vector<Variant>({ "again", 3.5 }));
}

TEST_CASE("[Object] The source object is appended after emitted and bound arguments") {
	Object source;
	source.add_user_signal(MethodInfo(PING));
	ArgumentRecorder recorder;

	struct Row {
		const char *label;
		Callable callable;
		Variant emitted;
		Vector<Variant> expected;
	};

	const Variant no_emit;
	const Row rows[] = {
		{ "one parameter, nothing emitted", member_callable(&recorder, &ArgumentRecorder::take_one), no_emit, { &source } },
		{ "two parameters, one emitted", member_callable(&recorder, &ArgumentRecorder::take_two), "emitted", { "emitted", &source } },
		{ "two parameters, one bound", member_callable(&recorder, &ArgumentRecorder::take_two).bind("bound"), no_emit, { &source, "bound" } },
		{ "three parameters, emitted then bound", member_callable(&recorder, &ArgumentRecorder::take_three).bind("bound"), "emitted", { "emitted", &source, "bound" } },
		{ "the source is also the argument and the binding", member_callable(&recorder, &ArgumentRecorder::take_three).bind(&source), &source, { &source, &source, &source } },
		{ "unbinding does not drop the source", member_callable(&recorder, &ArgumentRecorder::take_one).unbind(1), "dropped", { &source } },
		{ "bind then unbind", member_callable(&recorder, &ArgumentRecorder::take_two).bind("bound").unbind(1), "dropped", { &source, "bound" } },
		{ "unbind then bind", member_callable(&recorder, &ArgumentRecorder::take_two).unbind(1).bind("bound"), "dropped", { "dropped", &source } },
	};

	for (const Row &row : rows) {
		INFO(row.label);
		recorder.received.clear();
		CHECK_EQ(source.connect(PING, row.callable, Object::CONNECT_APPEND_SOURCE_OBJECT), OK);

		if (row.emitted.get_type() == Variant::NIL) {
			source.emit_signal(PING);
		} else {
			source.emit_signal(PING, row.emitted);
		}
		CHECK_EQ(recorder.received, row.expected);

		source.disconnect(PING, row.callable);
		CHECK_EQ(count_outgoing(source), 0);
	}
}

// Appends a label to a shared trail each time it sees the probe notification.
class TrailRecorder {
public:
	static constexpr int PROBE = 12345;
	static inline Vector<String> trail;
};

class NotifiedBase : public Object {
	ORBLIT_CLASS(NotifiedBase, Object);

protected:
	void _notification(int in_what) {
		if (in_what == TrailRecorder::PROBE) {
			TrailRecorder::trail.push_back("base");
		}
	}
};

class NotifiedDerived : public NotifiedBase {
	ORBLIT_CLASS(NotifiedDerived, NotifiedBase);

protected:
	void _notification(int in_what) {
		if (in_what == TrailRecorder::PROBE) {
			TrailRecorder::trail.push_back("derived");
		}
	}
};

class NotifiedScript : public ScriptStub {
	void notification(int in_what, bool) override {
		if (in_what == TrailRecorder::PROBE) {
			TrailRecorder::trail.push_back("script");
		}
	}
};

TEST_CASE("[Object] Notifications run base class first and the script last, or the reverse") {
	NotifiedDerived *object = heap_new(NotifiedDerived);
	object->set_script_instance(heap_new(NotifiedScript));

	TrailRecorder::trail.clear();
	object->notification(TrailRecorder::PROBE, false);
	CHECK_EQ(TrailRecorder::trail, Vector<String>({ "base", "derived", "script" }));

	TrailRecorder::trail.clear();
	object->notification(TrailRecorder::PROBE, true);
	CHECK_EQ(TrailRecorder::trail, Vector<String>({ "script", "derived", "base" }));

	heap_delete(object);
}

// Its script instance deletes the owning object in the middle of a call, which the object has to survive.
class SelfDeletingScript : public ScriptStub {
	Object *owner = nullptr;

	// Static, because deleting the owner also deletes this script instance.
	static void delete_owner(Object *in_owner) {
#if defined(ASAN_ENABLED) || defined(TSAN_ENABLED)
		// The sanitizers already catch any later use of the freed object.
		heap_delete(in_owner);
#else
		// Scribble over the freed object so that a later use is likely to crash. The memory is released afterwards
		// and never touched again, since poisoning memory we no longer own can crash some allocators.
		in_owner->~Object();
		memset((void *)in_owner, 0, sizeof(Object));
		Memory::free_static(in_owner, false);
#endif
	}

public:
	explicit SelfDeletingScript(Object *in_owner) :
			owner(in_owner) {}

	Variant callp(const StringName &, const Variant **, int, Callable::CallError &) override {
		delete_owner(owner);
		return Variant();
	}

	Variant call_const(const StringName &, const Variant **, int, Callable::CallError &) override {
		delete_owner(owner);
		return Variant();
	}

	bool has_method(const StringName &in_method) const override { return in_method == "doomed_method"; }
};

TEST_CASE("[Object] An object may be deleted by the last call in its own call chain") {
	struct Trigger {
		const char *label;
		void (*fire)(Object *);
	};

	const Trigger triggers[] = {
		{ "call", [](Object *in_object) { in_object->call("doomed_method"); } },
		{ "callv", [](Object *in_object) { in_object->callv("doomed_method", Array()); } },
		{ "call_const", [](Object *in_object) {
			 Callable::CallError error;
			 in_object->call_const("doomed_method", nullptr, 0, error);
		 } },
		{ "a signal handler", [](Object *in_object) {
			 Object emitter;
			 emitter.add_user_signal(MethodInfo("doomed_signal"));
			 emitter.connect("doomed_signal", Callable(in_object, "doomed_method"));
			 emitter.emit_signal("doomed_signal");
		 } },
	};

	for (const Trigger &trigger : triggers) {
		INFO(trigger.label);
		Object *object = heap_new(Object);
		const ObjectID id = object->get_instance_id();
		object->set_script_instance(heap_new(SelfDeletingScript(object)));

		trigger.fire(object);

		CHECK_EQ(ObjectRegistry::get_instance(id), nullptr);
	}
}

// Both reference counts are read through the two views of one object, so they have to agree.
int reference_count_seen_by_param(const Ref<RefCounted> &in_ref, const RequiredParam<RefCounted> &in_required) {
	EXTRACT_PARAM_OR_FAIL_V(required, in_required, -2);
	if (in_ref->get_reference_count() != required->get_reference_count()) {
		return -1;
	}
	return required->get_reference_count();
}

TEST_CASE("[Object] RequiredParam hands back the reference it was built from") {
	Ref<RefCounted> ref;
	ref.instantiate();
	const Ref<RefCounted> &ref_view = ref;

	RequiredParam<RefCounted> required = ref;
	EXTRACT_PARAM_OR_FAIL(extracted, required);

	static_assert(std::is_same_v<decltype(ref_view), decltype(extracted)>);
	CHECK_EQ(extracted.ptr(), ref.ptr());
	CHECK_EQ(extracted->get_reference_count(), ref->get_reference_count());

	const int seen = reference_count_seen_by_param(ref, ref);
	CHECK_NE(seen, -1);
	CHECK_EQ(seen, ref->get_reference_count());
}

TEST_CASE("[Object] RequiredParam built from an empty reference fails extraction") {
	Ref<RefCounted> live;
	live.instantiate();
	const Ref<RefCounted> empty;

	MUTE_ERROR_PRINTING;
	CHECK_EQ(reference_count_seen_by_param(live, empty), -2);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Object] RequiredResult converts back to a reference and to a Variant") {
	Ref<RefCounted> ref;
	ref.instantiate();
	RequiredResult<RefCounted> result = ref;

	const Ref<RefCounted> unpacked = result;
	const Variant as_variant = Ref<RefCounted>(result);

	CHECK_EQ(unpacked, ref);
	CHECK_EQ(as_variant, ref);
}

} // namespace TestObject
