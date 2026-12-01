// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: IntrinsicSet.cs

#include "IntrinsicSet.g.h"

namespace MiniScript {

IntrinsicSet IntrinsicSetStorage::_default = nullptr;
Int32 IntrinsicSetStorage::_defaultVersion = -1;
IntrinsicSetStorage::IntrinsicSetStorage() {
	_table =  Dictionary<Value, Value>::New();
	_order =  List<Intrinsic>::New();
}
IntrinsicSet IntrinsicSetStorage::All() {
	Intrinsic::EnsureInitialized();
	IntrinsicSet result =  IntrinsicSet::New();
	Int32 count = Intrinsic::Count();
	for (Int32 i = 0; i < count; i++) result.Add(Intrinsic::GetByIndex(i));
	return result;
}
IntrinsicSet IntrinsicSetStorage::Core() {
	Intrinsic::EnsureInitialized();
	IntrinsicSet result =  IntrinsicSet::New();
	Int32 count = Intrinsic::Count();
	for (Int32 i = 0; i < count; i++) {
		Intrinsic intr = Intrinsic::GetByIndex(i);
		if (intr.IsCore()) result.Add(Intrinsic::GetByName(intr.Name()));
	}
	return result;
}
IntrinsicSet IntrinsicSetStorage::Default() {
	Intrinsic::EnsureInitialized();
	if (IsNull(_default) || _defaultVersion != Intrinsic::Version()) {
		_default = All();
		_default.Freeze();
		_defaultVersion = Intrinsic::Version();
	}
	return _default;
}
IntrinsicSet IntrinsicSetStorage::Copy() {
	IntrinsicSet result =  IntrinsicSet::New();
	for (Int32 i = 0; i < _order.Count(); i++) result.Add(_order[i]);
	return result;
}
Boolean IntrinsicSetStorage::Add(Intrinsic intr) {
	if (_frozen || IsNull(intr) || IsNull(intr.Name()) || intr.Name().Length() == 0) return Boolean(false);
	Value name = intr.NameValue();
	Value func = intr.GetFunc();
	if (_table.ContainsKey(name)) {
		for (Int32 i = 0; i < _order.Count(); i++) {
			if (_order[i].Name() == intr.Name()) {
				_order[i] = intr;
				_table[name] = func;
				return Boolean(true);
			}
		}
	}
	_order.Add(intr);
	_table[name] = func;
	return Boolean(true);
}
Boolean IntrinsicSetStorage::Add(String name) {
	Intrinsic::EnsureInitialized();
	Intrinsic intr = Intrinsic::GetByName(name);
	if (IsNull(intr)) return Boolean(false);
	return Add(intr);
}
Boolean IntrinsicSetStorage::Remove(String name) {
	if (_frozen) return Boolean(false);
	for (Int32 i = 0; i < _order.Count(); i++) {
		if (_order[i].Name() == name) {
			_table.Remove(_order[i].NameValue());
			_order.RemoveAt(i);
			return Boolean(true);
		}
	}
	return Boolean(false);
}
Boolean IntrinsicSetStorage::Contains(String name) {
	for (Int32 i = 0; i < _order.Count(); i++) {
		if (_order[i].Name() == name) return Boolean(true);
	}
	return Boolean(false);
}
Int32 IntrinsicSetStorage::Count() {
	return _order.Count();
}
Intrinsic IntrinsicSetStorage::GetByIndex(Int32 i) {
	return _order[i];
}
void IntrinsicSetStorage::Freeze() {
	_frozen = Boolean(true);
}
Boolean IntrinsicSetStorage::IsFrozen() {
	return _frozen;
}
Dictionary<Value, Value> IntrinsicSetStorage::Table() {
	return _table;
}
Value IntrinsicSetStorage::MakeMap() {
	Value map = Value::make_map(_order.Count());
	for (Int32 i = 0; i < _order.Count(); i++) {
		Intrinsic intr = _order[i];
		map.MapSet(intr.NameValue(), intr.GetFunc());
	}
	map.Freeze();
	return map;
}

} // end of namespace MiniScript
