// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Intrinsic.cs

#include "Intrinsic.g.h"
#include "CoreIntrinsics.g.h"

namespace MiniScript {

List<Intrinsic> IntrinsicStorage::_all =  List<Intrinsic>::New();
List<Intrinsic> IntrinsicStorage::_unregistered =  List<Intrinsic>::New();
Dictionary<String, Intrinsic> IntrinsicStorage::_byName =  Dictionary<String, Intrinsic>::New();
Boolean IntrinsicStorage::_initialized = Boolean(false);
Boolean IntrinsicStorage::_creatingCore = Boolean(false); // true while CoreIntrinsics.Init runs
Int32 IntrinsicStorage::_version = 0; // bumped whenever an intrinsic is registered
Boolean IntrinsicStorage::_markCallbackRegistered = Boolean(false);
List<Value> IntrinsicStorage::_shortNameKeys =  List<Value>::New();
List<String> IntrinsicStorage::_shortNameVals =  List<String>::New();
void IntrinsicStorage::MarkRoots(object user_data) {
	for (Int32 i = 0; i < _all.Count(); i++) {
		List<Value> defaults = _all[i]._paramDefaults();
		for (Int32 j = 0; j < defaults.Count(); j++) GCManager::Mark(defaults[j]);
	}
	for (Int32 i = 0; i < _unregistered.Count(); i++) {
		List<Value> defaults = _unregistered[i]._paramDefaults();
		for (Int32 j = 0; j < defaults.Count(); j++) GCManager::Mark(defaults[j]);
	}
	for (Int32 i = 0; i < _shortNameKeys.Count(); i++) GCManager::Mark(_shortNameKeys[i]);
}
void IntrinsicStorage::EnsureMarkCallback() {
	if (_markCallbackRegistered) return;
	_markCallbackRegistered = Boolean(true);
	GCManager::RegisterMarkCallback(Intrinsic::MarkRoots, nullptr);
}
void IntrinsicStorage::AddShortName(Value v,String name) {
	EnsureMarkCallback();
	_shortNameKeys.Add(v);
	_shortNameVals.Add(name);
}
void IntrinsicStorage::ClearShortNames() {
	_shortNameKeys.Clear();
	_shortNameVals.Clear();
}
String IntrinsicStorage::GetShortName(Value v) {
	for (Int32 i = 0; i < _shortNameKeys.Count(); i++) {
		if (_shortNameKeys[i].RefEquals(v)) return _shortNameVals[i];
	}
	return nullptr;
}
void IntrinsicStorage::EnsureInitialized() {
	if (_initialized) return;
	_initialized = Boolean(true);
	_creatingCore = Boolean(true);
	CoreIntrinsics::Init();
	_creatingCore = Boolean(false);
}
Int32 IntrinsicStorage::Count() {
	EnsureInitialized();
	return _all.Count();
}
Int32 IntrinsicStorage::Version() {
	return _version;
}
Intrinsic IntrinsicStorage::Create(String name) {
	Intrinsic result = NewIntrinsic(name);
	result.set__isCore(_creatingCore);
	_all.Add(result);
	_byName[name] = result;
	_version++;
	return result;
}
Intrinsic IntrinsicStorage::CreateUnregistered(String name) {
	Intrinsic result = NewIntrinsic(name);
	_unregistered.Add(result);
	return result;
}
Intrinsic IntrinsicStorage::NewIntrinsic(String name) {
	EnsureMarkCallback();
	Intrinsic result =  Intrinsic::New();
	result.set_Name(name);
	result.set__paramNames( List<String>::New());
	result.set__paramDefaults( List<Value>::New());
	return result;
}
Boolean IntrinsicStorage::IsCore() {
	return _isCore;
}
void IntrinsicStorage::AddParam(String name) {
	_paramNames.Add(name);
	_paramDefaults.Add(Value::Null);
}
void IntrinsicStorage::AddParam(String name,Value defaultValue) {
	// One default Value is shared by every call, so a list or map default
	// must be frozen, just as script-defined defaults are.
	defaultValue.Freeze();
	_paramNames.Add(name);
	_paramDefaults.Add(defaultValue);
}
void IntrinsicStorage::AddParam(String name,Value defaultValue,Boolean acceptsError) {
	if (acceptsError && _paramNames.Count() < 32) _acceptsErrorMask |= (1u << _paramNames.Count());
	AddParam(name, defaultValue);
}
void IntrinsicStorage::SetNote(String note) {
	_note = note;
	if (!IsNull(_funcDef)) _funcDef.set_Note(note);
}
String IntrinsicStorage::GetNote() {
	return _note;
}
Value IntrinsicStorage::WithNote(String note) {
	SetNote(note);
	return GetFunc();
}
Intrinsic IntrinsicStorage::GetByName(String name) {
	Intrinsic result;
	if (_byName.TryGetValue(name, &result)) return result;
	return nullptr;
}
Intrinsic IntrinsicStorage::GetByIndex(Int32 i) {
	return _all[i];
}
void IntrinsicStorage::EnsureBuilt() {
	if (IsNull(_funcDef)) {
		_funcDef = BuildFuncDef();
		_funcRef = Value::make_funcref(_funcDef, Value::Null);
		GCManager::AddRoot(_funcRef);
		_nameValue = Value::make_string(Name);
		GCManager::AddRoot(_nameValue);
	}
}
Value IntrinsicStorage::GetFunc() {
	EnsureBuilt();
	return _funcRef;
}
Value IntrinsicStorage::NameValue() {
	EnsureBuilt();
	return _nameValue;
}
FuncDef IntrinsicStorage::BuildFuncDef() {
	FuncDef def =  FuncDef::New();
	def.set_Name(Name);
	for (Int32 i = 0; i < _paramNames.Count(); i++) {
		def.ParamNames().Add(Value::make_string(_paramNames[i]));
		def.ParamDefaults().Add(_paramDefaults[i]);
	}
	def.set_MaxRegs((UInt16)(_paramNames.Count() + 1)); // r0 + params
	def.set_NativeCallback(Code);
	def.set_AcceptsErrorMask(_acceptsErrorMask);
	def.set_AffectsState(AffectsState);
	def.set_Note(_note);
	return def;
}

} // end of namespace MiniScript
