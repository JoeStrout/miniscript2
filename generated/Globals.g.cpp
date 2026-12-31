// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Globals.cs

#include "Globals.g.h"
#include "GCManager.g.h"
#include "IntrinsicAPI.g.h"
#include "VM.g.h"
#include "PerProgram.g.h"

namespace MiniScript {

Int64 GlobalsStorage::_lastId = 0;
Globals GlobalsStorage::Create() {
	Globals g =  Globals::New();
	g.AttachMap(GCManager::NewGlobalsMap(g));
	return g;
}
GlobalsStorage::GlobalsStorage() {
	EnsureUnassignedSentinel();
	_names         =  List<Value>::New();
	_values        =  List<Value>::New();
	_index         =  Dictionary<Value, Int32>::New();
	_assignedCount = 0;
	_mapValue      = Value::Null;
	_perProgram    =  List<Value>::New();
	_lastId++;
	_id            = _lastId;
}
void GlobalsStorage::AttachMap(Value mapValue) {
	_mapValue = mapValue;
	GCManager::AddRoot(_mapValue);
}
void GlobalsStorage::Release() {
	if (!_mapValue.IsNull()) {
		GCManager::RemoveRoot(_mapValue);
		_mapValue = Value::Null;
	}
}
Int32 GlobalsStorage::Resolve(Value name) {
	Int32 slot;
	if (_index.TryGetValue(name, &slot)) return slot;
	slot = _names.Count();
	_names.Add(name);
	_values.Add(Value::Unassigned);
	_index[name] = slot;
	return slot;
}
void GlobalsStorage::ResolveRefs(FuncDef func) {
	List<Value> names = func.GlobalNames();
	List<Int32> slots = func.GlobalSlots();
	for (Int32 i = 0; i < names.Count(); i++) slots[i] = Resolve(names[i]);
	func.set_GlobalCacheId(_id);
}
Boolean GlobalsStorage::TryGet(Value key,Value* value) {
	Int32 slot = Find(key);
	if (slot >= 0) {
		Value v = _values[slot];
		if (!v.IsUnassigned()) {
			*value = v;
			return Boolean(true);
		}
	}
	*value = Value::Null;
	return Boolean(false);
}
void GlobalsStorage::Set(Value key,Value value) {
	SetSlot(Resolve(key), value);
}
Boolean GlobalsStorage::Remove(Value key) {
	Int32 slot = Find(key);
	if (slot < 0) return Boolean(false);
	if (_values[slot].IsUnassigned()) return Boolean(false);
	SetSlot(slot, Value::Unassigned);
	return Boolean(true);
}
Boolean GlobalsStorage::HasKey(Value key) {
	return SlotIsAssigned(Find(key));
}
void GlobalsStorage::Clear() {
	for (Int32 i = 0; i < _values.Count(); i++) _values[i] = Value::Unassigned;
	_assignedCount = 0;
}
Value GlobalsStorage::PerProgramValue(Int32 index) {
	if (index < 0 || index >= _perProgram.Count()) return Value::Null;
	return _perProgram[index];
}
void GlobalsStorage::SetPerProgramValue(Int32 index,Value value) {
	while (_perProgram.Count() <= index) _perProgram.Add(Value::Null);
	_perProgram[index] = value;
}
void GlobalsStorage::ResetPerProgramValues() {
	for (Int32 i = 0; i < _perProgram.Count(); i++) _perProgram[i] = Value::Null;
}
String GlobalsStorage::PerProgramName(Value v) {
	if (v.IsNull()) return nullptr;
	for (Int32 i = 0; i < _perProgram.Count(); i++) {
		if (!_perProgram[i].RefEquals(v)) continue;
		String name = PerProgram::DisplayName(i);
		if (name.Length() > 0) return name;
	}
	return nullptr;
}
Int32 GlobalsStorage::NextAssignedSlot(Int32 startSlot) {
	Int32 i = startSlot;
	if (i < 0) i = 0;
	while (i < _values.Count()) {
		if (!_values[i].IsUnassigned()) return i;
		i++;
	}
	return -1;
}
Int32 GlobalsStorage::LastAssignedSlot() {
	for (Int32 i = _values.Count() - 1; i >= 0; i--) {
		if (!_values[i].IsUnassigned()) return i;
	}
	return -1;
}
void GlobalsStorage::MarkChildren() {
	for (Int32 i = 0; i < _names.Count(); i++) {
		GCManager::Mark(_names[i]);
		GCManager::Mark(_values[i]);
	}
	for (Int32 i = 0; i < _perProgram.Count(); i++) GCManager::Mark(_perProgram[i]);
}
void GlobalsStorage::EnsureUnassignedSentinel() {
	FuncDef f = Value::Unassigned.FunctionDef();
	if (IsNull(f)) return;
	if (!IsNull(f.NativeCallback())) return;   // already installed
	f.set_NativeCallback([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		ctx.vm.RaiseRuntimeError(
			"internal error: the unassigned-global sentinel escaped into user code");
		return IntrinsicResult::Null;
	});
}

} // end of namespace MiniScript
