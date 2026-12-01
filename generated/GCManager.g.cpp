// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: GCManager.cs

#include "GCManager.g.h"
#include "value.h"
#include "VM.g.h"

namespace MiniScript {

const Int32 GCManager::BigStringSet = 0;
const Int32 GCManager::ListSet = 1;
const Int32 GCManager::MapSet = 2;
const Int32 GCManager::ErrorSet = 3;
const Int32 GCManager::FunctionSet = 4;
const Int32 GCManager::InternedStringSet = 5;
const Int32 GCManager::HandleSet = 6;
const Int32 GCManager::InternThreshold = 128;
GCStringSet GCManager::BigStrings = nullptr;
GCStringSet GCManager::InternedStrings = nullptr;
GCListSet GCManager::Lists = nullptr;
GCMapSet GCManager::Maps = nullptr;
GCErrorSet GCManager::Errors = nullptr;
GCFuncRefSet GCManager::Functions = nullptr;
GCHandleSet GCManager::Handles = nullptr;
Int32 GCManager::SetterGeneration = 1;
void GCManager::NoteSetterChange() {
	SetterGeneration++;
	if (SetterGeneration <= 0) SetterGeneration = 1;
}
Dictionary<String, Int32> GCManager::_internTable = nullptr;
Boolean GCManager::_fullCollection = Boolean(false);
Int32 GCManager::GCIntervalTicks = 60;
Int32 GCManager::GCMinIntervalTicks = 30;
Int32 GCManager::GCEncouragedIntervalTicks = 20;
Int32 GCManager::GCEncouragedMinIntervalTicks = 5;
Int32 GCManager::GCHandlesForMinInterval = 64;
Int32 GCManager::_ticksSinceCollect = 0;
Double GCManager::GCAllocGrowthFactor = 1.0;
Int32 GCManager::GCMinAllocsBeforeCollect = 100000;
Int32 GCManager::_inUseAfterCollect = 0;
Int32 GCManager::GCInternMinForFullCollect = 50000;
Double GCManager::GCInternGrowthForFullCollect = 2.0;
Int32 GCManager::_internedAfterFullCollect = 0;
const Int32 GCManager::StringOverheadBytes = 32; // plus one per byte (C++) or code unit (C#)
const Int32 GCManager::ListOverheadBytes = 32;
const Int32 GCManager::ListItemBytes = 8;
const Int32 GCManager::MapOverheadBytes = 48;
const Int32 GCManager::MapEntryBytes = 32;
const Int32 GCManager::ErrorBytes = 48;
const Int32 GCManager::FuncRefBytes = 32;
const Int32 GCManager::HandleOverheadBytes = 32; // plus the bytes the host declares
Int64 GCManager::GCMinBytesBeforeCollect = 32 * 1024 * 1024;
Int64 GCManager::_bytesSinceCollect = 0;
Int64 GCManager::_liveBytes = 0;
Int64 GCManager::_collectAllowance = 32 * 1024 * 1024;
Int64 GCManager::_runHeadroom = Int64MaxValue;
Int64 GCManager::_runHeadroomBase = 0;
Int64 GCManager::_allocTrigger = 32 * 1024 * 1024;
Boolean GCManager::_collectRequested = Boolean(false);
List<Value> GCManager::_roots = nullptr;
List<MarkCallback> GCManager::_markCallbackFns = nullptr;
List<object> GCManager::_markCallbackData = nullptr;
List<Int32> GCManager::_freeMarkSlots = nullptr; // unregistered slots, for reuse
void GCManager::Init() {
	if (!IsNull(_roots)) return;	// already initialized
	BigStrings      =  GCStringSet::New();
	InternedStrings =  GCStringSet::New();
	Lists           =  GCListSet::New();
	Maps            =  GCMapSet::New();
	Errors          =  GCErrorSet::New();
	Functions       =  GCFuncRefSet::New();
	Handles         =  GCHandleSet::New();
	_internTable    = Dictionary<String, Int32>();
	_roots          =  List<Value>::New();
	_markCallbackFns  =  List<MarkCallback>::New();
	_markCallbackData =  List<object>::New();
	_freeMarkSlots    =  List<Int32>::New();

	// Install the unassigned-location sentinel.  The Value itself belongs to
	// the value layer (Value.Unassigned, see cs/Value.cs) so that
	// IsUnassigned() has no dependency on this class; we are only the ones
	// who can allocate a funcref and root it.  A bare FuncDef is all we can
	// build without reaching into the VM layer -- Globals installs the
	// reporting callback on it.
	FuncDef unassignedFunc =  FuncDef::New();
	unassignedFunc.set_Name("<unassigned>");
	Value::Unassigned = NewFuncRef(unassignedFunc, Value::Null);
	AddRoot(Value::Unassigned);
}
void GCManager::RequestCollection() {
	_collectRequested = Boolean(true);
	_allocTrigger = Int64MaxValue;		// one request per collection
	VM::RequestSafePoint();
}
Boolean GCManager::CollectRequested() {
	return _collectRequested;
}
Int64 GCManager::LiveBytes() {
	return _liveBytes;
}
Int64 GCManager::BytesSinceCollect() {
	return _bytesSinceCollect;
}
Int64 GCManager::MarkedHeapBytes() {
	Int64 n = BigStrings.MarkedBytes() + Lists.MarkedBytes() + Maps.MarkedBytes();
	n += Errors.MarkedBytes() + Functions.MarkedBytes() + Handles.MarkedBytes();
	return n;
}
Boolean GCManager::IsFullCollection() {
	return _fullCollection;
}
Int64 GCManager::SetRunHeadroom(Int64 bytes) {
	Int64 prev = _runHeadroom;
	_runHeadroom = bytes;
	_runHeadroomBase = _bytesSinceCollect;
	UpdateAllocTrigger();
	return prev;
}
void GCManager::UpdateAllocTrigger() {
	if (_collectRequested) {
		_allocTrigger = Int64MaxValue;
		return;
	}
	Int64 trigger = _collectAllowance;
	if (_runHeadroom < Int64MaxValue - _runHeadroomBase) {
		Int64 runTrigger = _runHeadroomBase + _runHeadroom;
		if (runTrigger < trigger) trigger = runTrigger;
	}
	_allocTrigger = trigger;
}
Value GCManager::NewString(String s) {
	NoteAlloc(StringOverheadBytes + s.LengthB());
	Int32 idx = BigStrings.AllocItem();
	BigStrings.SetData(idx, s);
	return Value::make_gc(BigStringSet, idx);
}
Value GCManager::InternString(String s) {
	Int32 idx;
	if (_internTable.TryGetValue(s, &idx)) {
		return Value::make_gc(InternedStringSet, idx);
	}
	NoteAlloc(StringOverheadBytes + s.LengthB());
	idx = InternedStrings.AllocItem();
	InternedStrings.SetData(idx, s);
	_internTable[s] = idx;
	return Value::make_gc(InternedStringSet, idx);
}
Value GCManager::NewList(Int32 capacity ) {
	NoteAlloc(ListOverheadBytes);		// (elements are charged as they're added)
	Int32 idx = Lists.AllocItem();
	Lists.Init(idx, capacity);
	return Value::make_gc(ListSet, idx);
}
Value GCManager::NewComputedList(Value baseVal,Value increment,Int32 length) {
	NoteAlloc(ListOverheadBytes + 3 * ListItemBytes);
	Int32 idx = Lists.AllocItem();
	GCList item = Lists.Get(idx);
	item.InitComputed(baseVal, increment, length);
	Lists.Set(idx, item);
	return Value::make_gc(ListSet, idx);
}
Value GCManager::NewMap(Int32 capacity ) {
	NoteAlloc(MapOverheadBytes);		// (entries are charged as they're added)
	Int32 idx = Maps.AllocItem();
	Maps.Init(idx, capacity);
	return Value::make_gc(MapSet, idx);
}
Value GCManager::NewMapFromDict(Dictionary<Value, Value> items) {
	NoteAlloc(MapOverheadBytes + MapEntryBytes * items.Count());
	Int32 idx = Maps.AllocItem();
	Maps.SetItems(idx, items);
	return Value::make_gc(MapSet, idx);
}
Value GCManager::NewGlobalsMap(Globals g) {
	NoteAlloc(MapOverheadBytes);
	Int32 idx = Maps.AllocItem();
	Maps.InitAsGlobals(idx, g);
	return Value::make_gc(MapSet, idx);
}
Value GCManager::NewError(Value message,Value inner,Value stack,Value isa) {
	NoteAlloc(ErrorBytes);
	Int32 idx = Errors.AllocItem();
	Errors.SetFields(idx, message, inner, stack, isa);
	return Value::make_gc(ErrorSet, idx);
}
Value GCManager::NewFuncRef(FuncDef func,Value outerVars) {
	NoteAlloc(FuncRefBytes);
	Int32 idx = Functions.AllocItem();
	Functions.SetFields(idx, func, outerVars);
	return Value::make_gc(FunctionSet, idx);
}
Value GCManager::NewHandle(object userData,HandleFinalizer callback,Int64 bytes ) {
	NoteAlloc(HandleOverheadBytes + bytes);
	Int32 idx = Handles.AllocItem();
	Handles.SetFields(idx, userData, callback, bytes);
	return Value::make_gc(HandleSet, idx);
}
void GCManager::SetHandleBytes(Value handle,Int64 bytes) {
	if (!handle.IsHandle()) return;
	if (bytes < 0) bytes = 0;
	Int32 idx = handle.ItemIndex();
	Int64 growth = bytes - Handles.Get(idx).Bytes;
	Handles.SetBytes(idx, bytes);
	if (growth > 0) NoteAlloc(growth);
}
void GCManager::AddRoot(Value v) {
	_roots.Add(v);
}
void GCManager::RemoveRoot(Value v) {
	_roots.Remove(v);
}
void GCManager::ClearRoots() {
	_roots.Clear();
}
Int32 GCManager::RegisterMarkCallback(MarkCallback fn,object userData) {
	Int32 n = _freeMarkSlots.Count();
	if (n > 0) {
		Int32 slot = _freeMarkSlots[n - 1];
		_freeMarkSlots.RemoveAt(n - 1);
		_markCallbackFns[slot] = fn;
		_markCallbackData[slot] = userData;
		return slot;
	}
	_markCallbackFns.Add(fn);
	_markCallbackData.Add(userData);
	return _markCallbackFns.Count() - 1;
}
void GCManager::UnregisterMarkCallbackSlot(Int32 slot) {
	if (slot < 0 || slot >= _markCallbackFns.Count() || _markCallbackFns[slot] == nullptr) return;
	_markCallbackFns[slot] = nullptr;
	_markCallbackData[slot] = nullptr;
	_freeMarkSlots.Add(slot);
}
void GCManager::UnregisterMarkCallback(MarkCallback fn,object userData) {
	for (Int32 i = 0; i < _markCallbackFns.Count(); i++) {
		if (_markCallbackFns[i] == fn && _markCallbackData[i] == userData) {
			UnregisterMarkCallbackSlot(i);
			return;
		}
	}
}
void GCManager::DispatchMark(Int32 setIdx,Int32 itemIdx) {
	switch (setIdx) {
		case BigStringSet:  BigStrings.Mark(itemIdx);  break;
		case ListSet:    Lists.Mark(itemIdx);    break;
		case MapSet:     Maps.Mark(itemIdx);     break;
		case ErrorSet:   Errors.Mark(itemIdx);   break;
		case FunctionSet: Functions.Mark(itemIdx); break;
		case HandleSet:   Handles.Mark(itemIdx);   break;
		case InternedStringSet:
			// Skip during normal GC; interned strings are semi-immortal.
			if (_fullCollection) InternedStrings.Mark(itemIdx);
			break;
	}
}
void GCManager::FullCollectGarbage() {
	CollectGarbageInternal(Boolean(true));
}
void GCManager::MaybeCollect(Boolean encouraged ) {
	if (!encouraged) _ticksSinceCollect++;

	// Interned strings: a full collection, rarely (see GCInternMinForFullCollect).
	Int32 interned = InternedStrings.LiveCount();
	if (interned >= GCInternMinForFullCollect
			&& interned >= _internedAfterFullCollect * GCInternGrowthForFullCollect) {
		FullCollectGarbage();
		return;
	}

	// Bytes allocated (see NoteAlloc), or a pending request from NoteAlloc
	// that no VM.Run has been in a position to act on.
	if (_collectRequested || _bytesSinceCollect >= _collectAllowance) {
		CollectGarbage();
		return;
	}

	// Allocation volume.  Only Sweep frees slots, so the growth in slots in
	// use since the last collection is exactly what has been allocated since.
	Int32 allowance = (Int32)(_inUseAfterCollect * GCAllocGrowthFactor);
	if (allowance < GCMinAllocsBeforeCollect) allowance = GCMinAllocsBeforeCollect;
	if (InUseCount() - _inUseAfterCollect >= allowance) {
		CollectGarbage();
		return;
	}

	Int32 interval    = encouraged ? GCEncouragedIntervalTicks : GCIntervalTicks;
	Int32 minInterval = encouraged ? GCEncouragedMinIntervalTicks : GCMinIntervalTicks;

	// Live handles scale the interval down from `interval` to `minInterval`,
	// reaching the floor at GCHandlesForMinInterval.  LiveCount() is an O(1)
	// running tally (see GCSetBase), so this costs nothing per tick.
	Int32 handles = Handles.LiveCount();
	if (handles > 0 && interval > minInterval) {
		if (handles >= GCHandlesForMinInterval) {
			interval = minInterval;
		} else {
			interval = interval - ((interval - minInterval) * handles) / GCHandlesForMinInterval;
		}
	}

	if (_ticksSinceCollect < interval) return;
	CollectGarbage();		// resets _ticksSinceCollect
}
Int32 GCManager::InUseCount() {
	Int32 n = BigStrings.LiveCount() + Lists.LiveCount() + Maps.LiveCount();
	n += Errors.LiveCount() + Functions.LiveCount() + Handles.LiveCount();
	return n;
}
void GCManager::CollectGarbage() {
	CollectGarbageInternal(Boolean(false));
}
void GCManager::CollectGarbageInternal(Boolean includeInterned) {
	_fullCollection = includeInterned;

	// Any collection restarts MaybeCollect's clock, so an explicit
	// gc.collect is not immediately followed by an automatic one.
	_ticksSinceCollect = 0;

	// 1. Clear all mark bits.
	BigStrings.PrepareForGC();
	Lists.PrepareForGC();
	Maps.PrepareForGC();
	Errors.PrepareForGC();
	Functions.PrepareForGC();
	Handles.PrepareForGC();
	if (includeInterned) InternedStrings.PrepareForGC();

	// 2. Run mark callbacks so VMs (and other providers) can mark their
	// current roots without having to add/remove them on every change.
	// These come before the explicit roots because a VM measures its memory
	// use by what its own callback marks first (see Byte accounting above),
	// and some of a VM's data is also an explicit root -- notably its
	// globals map, which the Interpreter roots.  Marking order does not
	// otherwise matter.
	for (Int32 i = 0; i < _markCallbackFns.Count(); i++) {
		if (_markCallbackFns[i] != nullptr) _markCallbackFns[i](_markCallbackData[i]);
	}

	// 2b. Mark from explicit roots.
	for (Int32 i = 0; i < _roots.Count(); i++) Mark(_roots[i]);

	// 3. Sweep: free everything still unmarked.
	BigStrings.Sweep();
	Lists.Sweep();
	Maps.Sweep();
	Errors.Sweep();
	Functions.Sweep();
	Handles.Sweep();

	// 4. Full-GC only: remove dead intern-table entries, then sweep.
	// The table is keyed by string content, so we must purge its
	// entries before InternedStrings.Sweep() clears the .Data fields.
	if (includeInterned) SweepInternTable();

	_inUseAfterCollect = InUseCount();
	if (includeInterned) _internedAfterFullCollect = InternedStrings.LiveCount();

	// Byte accounting: what survived (everything marked), and the allowance
	// before the byte trigger fires again.
	_liveBytes = MarkedHeapBytes() + InternedStrings.MarkedBytes();
	_bytesSinceCollect = 0;
	_collectRequested = Boolean(false);
	_collectAllowance = (Int64)(_liveBytes * GCAllocGrowthFactor);
	if (_collectAllowance < GCMinBytesBeforeCollect) _collectAllowance = GCMinBytesBeforeCollect;
	_runHeadroomBase = 0;
	UpdateAllocTrigger();
}
void GCManager::SweepInternTable() {
	List<String> dead =  List<String>::New();
	for (String key : _internTable.Keys()) {
		Int32 slot = _internTable[key];
		if (!InternedStrings.IsLiveSlot(slot)) dead.Add(key);
	}
	for (Int32 i = 0; i < dead.Count(); i++) _internTable.Remove(dead[i]);
	InternedStrings.Sweep();
}
GCList GCManager::GetList(Value v) {
	return Lists.Get(v.ItemIndex());
}
GCMap GCManager::GetMap(Value v) {
	return Maps.Get(v.ItemIndex());
}
GCError GCManager::GetError(Value v) {
	return Errors.Get(v.ItemIndex());
}
GCFunction GCManager::GetFuncRef(Value v) {
	return Functions.Get(v.ItemIndex());
}
GCHandle GCManager::GetHandle(Value v) {
	return Handles.Get(v.ItemIndex());
}

} // end of namespace MiniScript
