using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using static System.Runtime.CompilerServices.MethodImplOptions;
// H: #include "GCInterfaces.g.h"
// H: #include "GCSet.g.h"
// CPP: #include "value.h"
// CPP: #include "VM.g.h"

namespace MiniScript {

// H: typedef void (*MarkCallback)(void* userData);

//
// Central GC coordinator.  Owns the five typed GCSets and an explicit root list.
// Mark(Value) dispatches to the right GCSet using the GCSet index baked into
// the Value bits — no switch statement, just array indexing.
//
public static class GCManager {

	// GCSet indices — these constants define the encoding baked into every GC Value.
	public const Int32 BigStringSet = 0;
	public const Int32 ListSet = 1;
	public const Int32 MapSet = 2;
	public const Int32 ErrorSet = 3;
	public const Int32 FunctionSet = 4;
	public const Int32 InternedStringSet = 5;
	public const Int32 HandleSet = 6;

	// Length boundary for interning: heap strings with Length < InternThreshold
	// are placed in the InternedStrings set and deduplicated via _internTable.
	// Strings of Length >= InternThreshold go into the ordinary BigStrings set.
	public const Int32 InternThreshold = 128;

	// Typed accessors; use these to allocate new objects.
	public static GCStringSet BigStrings = null;
	public static GCStringSet InternedStrings = null;
	public static GCListSet Lists = null;
	public static GCMapSet Maps = null;
	public static GCErrorSet Errors = null;
	public static GCFuncRefSet Functions = null;
	public static GCHandleSet Handles = null;

	// Version stamp for the per-map property-setter caches (GCMap._setterStatus).
	// It is bumped whenever anything could change the answer to "does this map's
	// __isa chain hold a setter?" -- a setter key stored or removed, or an __isa
	// link rewired -- which invalidates every cached "clean" stamp at once.  That
	// matters because maps have no back-pointers, so there is no way to find and
	// invalidate the descendants of a map that just gained a setter.
	//
	// It lives here rather than on the VM because the maps it describes are
	// global; two VMs sharing this heap must share the stamp as well.
	//
	// Starts at 1 so that it never equals the 0 that means "unknown", and skips
	// back past 0 and -1 on the (theoretical) wrap.
	public static Int32 SetterGeneration = 1;

	public static void NoteSetterChange() {
		SetterGeneration++;
		if (SetterGeneration <= 0) SetterGeneration = 1;
	}

	// Content-addressed intern table for short heap strings.
	// Maps string content → InternedStrings slot index.
	private static Dictionary<String, Int32> _internTable = null;


	// When true, the current GC pass is a full collection that also marks
	// and sweeps the InternedStrings set.  Normal cycles leave it untouched.
	private static Boolean _fullCollection = false;

	// ── MaybeCollect tuning ──────────────────────────────────────────────────
	// All intervals are counted in ticks, where a tick is one MaybeCollect(false)
	// call.  GCManager has no notion of a frame; the caller defines the tick by
	// how often it calls, and a host game loop calling once per frame makes the
	// defaults below read as "60 frames" etc.  Public so a host (or a future
	// intrinsic) can retune them without a rebuild.

	// No live handles, ordinary tick: collect about once per second at 60fps.
	public static Int32 GCIntervalTicks = 60;

	// Floor for an ordinary tick.  However many handles are live, we never
	// collect more often than this -- a busy handle churn must not turn into a
	// mark-sweep every other frame.
	public static Int32 GCMinIntervalTicks = 30;

	// The same two numbers for an "encouraged" call -- a moment the caller knows
	// is a good one (an explicit yield, the start of a wait), where a collection
	// is cheap in wall-clock terms because we were about to be idle anyway.
	public static Int32 GCEncouragedIntervalTicks = 20;
	public static Int32 GCEncouragedMinIntervalTicks = 5;

	// Live-handle count at which the interval reaches its floor.  Handles are
	// the objects with finalizers -- file descriptors, GPU resources, host
	// buffers -- and their cost is not their memory footprint, so their number
	// (not bytes allocated) is what pulls collection earlier.
	public static Int32 GCHandlesForMinInterval = 64;

	// Ticks since the last collection.  Only an ordinary (non-encouraged) call
	// advances this, so it stays an honest frame count even when a script yields
	// several times per frame.
	private static Int32 _ticksSinceCollect = 0;

	// ── Allocation-volume trigger ────────────────────────────────────────────
	// Independent of ticks: collect once the objects allocated since the last
	// collection reach GCAllocGrowthFactor times the number that survived it.
	// 1.0 lets the heap roughly double between collections, the usual choice
	// for a mark-sweep collector (Lua's default pause is the same).
	public static Double GCAllocGrowthFactor = 1.0;

	// Floor for that allowance, so a small heap is not collected every frame.
	// A small list or map costs on the order of 100 bytes, so this lets about
	// 10 MB of garbage build up before the allocation trigger fires.
	public static Int32 GCMinAllocsBeforeCollect = 100000;

	// Objects in use (not counting interned strings) just after the last
	// collection.
	private static Int32 _inUseAfterCollect = 0;

	// ── Full-collection trigger ──────────────────────────────────────────────
	// Interned strings are freed only by a full collection, so a script that
	// keeps making new short strings (a frame counter, a score label) would
	// otherwise grow without limit.  MaybeCollect does a full collection when
	// the interned set has both reached GCInternMinForFullCollect strings and
	// grown by GCInternGrowthForFullCollect times its size just after the last
	// full collection.  Both are deliberately conservative: an interned string
	// costs a couple of hundred bytes, so 50,000 of them is about 10 MB.
	public static Int32 GCInternMinForFullCollect = 50000;
	public static Double GCInternGrowthForFullCollect = 2.0;

	// Interned strings in use just after the last full collection.
	private static Int32 _internedAfterFullCollect = 0;

	// ── Byte accounting ──────────────────────────────────────────────────────
	// The GC estimates how many bytes objects occupy, two ways:
	//
	//   Allocated since the last collection: every object created or grown adds
	//   its estimated size to a running counter (NoteAlloc).  This drives the
	//   byte trigger below, so a script holding a few huge strings is collected
	//   as promptly as one holding many small lists.  It is a static add, with no
	//   per-VM work.
	//
	//   Live: each collection adds up the sizes of the objects it marks (each
	//   GCSet keeps a MarkedBytes total).  A VM reads that total before and after
	//   marking its own roots, which gives its memory use (VM.MemoryUsed) for a
	//   per-VM limit (VM.MemoryLimit).  An object reachable from two VMs counts
	//   only toward whichever VM marked it first.  Interned strings are marked
	//   only by a full collection, so their share is as of the last one.
	//
	// The sizes are rough, platform-independent estimates of what each object
	// costs (a fixed overhead plus so much per element), not exact allocations.
	public const Int32 StringOverheadBytes = 32;    // plus one per byte (C++) or code unit (C#)
	public const Int32 ListOverheadBytes = 32;
	public const Int32 ListItemBytes = 8;
	public const Int32 MapOverheadBytes = 48;
	public const Int32 MapEntryBytes = 32;
	public const Int32 ErrorBytes = 48;
	public const Int32 FuncRefBytes = 32;
	public const Int32 HandleOverheadBytes = 32;    // plus the bytes the host declares

	// Byte trigger: collect once the bytes allocated since the last collection
	// reach GCAllocGrowthFactor times the live bytes it found, with this floor.
	public static Int64 GCMinBytesBeforeCollect = 32 * 1024 * 1024;

	// Estimated bytes allocated since the last collection.
	private static Int64 _bytesSinceCollect = 0;

	// Live bytes found by the last collection (interned strings as of the last
	// full collection), and the byte allowance derived from it.
	private static Int64 _liveBytes = 0;
	private static Int64 _collectAllowance = 32 * 1024 * 1024;

	// How much more the running VM may allocate before it should stop at a safe
	// point to have its memory limit checked, counted from _runHeadroomBase (the
	// value of _bytesSinceCollect when it was set).  Int64.MaxValue: no limit.
	private static Int64 _runHeadroom = Int64.MaxValue;
	private static Int64 _runHeadroomBase = 0;

	// The value of _bytesSinceCollect at which NoteAlloc asks for a collection:
	// the lesser of the allowance and the running VM's headroom, or
	// Int64.MaxValue once a request is pending.
	private static Int64 _allocTrigger = 32 * 1024 * 1024;

	// True from a NoteAlloc request until the next collection.
	private static Boolean _collectRequested = false;

	private static List<Value> _roots = null;

	// ── Mark callbacks ───────────────────────────────────────────────────────
	// Callback registered by a VM (or any other root provider) and invoked once
	// per CollectGarbage cycle.  The callback must call GCManager.Mark(v) on
	// every root Value it owns.
	public delegate void MarkCallback(object userData);

	private static List<MarkCallback> _markCallbackFns = null;
	private static List<object> _markCallbackData = null;
	private static List<Int32> _freeMarkSlots = null;  // unregistered slots, for reuse

	public static void Init() {
		if (_roots != null) return;	// already initialized
		BigStrings      = new GCStringSet();
		InternedStrings = new GCStringSet();
		Lists           = new GCListSet();
		Maps            = new GCMapSet();
		Errors          = new GCErrorSet();
		Functions       = new GCFuncRefSet();
		Handles         = new GCHandleSet();
		_internTable    = new Dictionary<String, Int32>(StringComparer.Ordinal); // CPP: _internTable    = Dictionary<String, Int32>();
		_roots          = new List<Value>();
		_markCallbackFns  = new List<MarkCallback>();
		_markCallbackData = new List<object>();
		_freeMarkSlots    = new List<Int32>();

		// Install the unassigned-location sentinel.  The Value itself belongs to
		// the value layer (Value.Unassigned, see cs/Value.cs) so that
		// IsUnassigned() has no dependency on this class; we are only the ones
		// who can allocate a funcref and root it.  A bare FuncDef is all we can
		// build without reaching into the VM layer -- Globals installs the
		// reporting callback on it.
		FuncDef unassignedFunc = new FuncDef();
		unassignedFunc.Name = "<unassigned>";
		Value.Unassigned = NewFuncRef(unassignedFunc, Value.Null);
		AddRoot(Value.Unassigned);
	}

	// ── Value factories ──────────────────────────────────────────────────────

	// Note that an object of about `bytes` bytes was just created, or an object
	// just grew by about that much.  Past the trigger, this asks for a
	// collection: the running VM (if any) stops at its next instruction so that
	// VM.Run can collect there, at a safe point.  Collection never happens here,
	// in the middle of an allocation.
	[MethodImpl(AggressiveInlining)]
	public static void NoteAlloc(Int64 bytes) {
		_bytesSinceCollect += bytes;
		if (_bytesSinceCollect >= _allocTrigger) RequestCollection();
	}

	private static void RequestCollection() {
		_collectRequested = true;
		_allocTrigger = Int64.MaxValue;		// one request per collection
		VM.RequestSafePoint();
	}

	// True when NoteAlloc has asked for a collection that hasn't happened yet.
	public static Boolean CollectRequested() {
		return _collectRequested;
	}

	// Estimated live bytes as of the last collection (interned strings as of
	// the last full collection).
	public static Int64 LiveBytes() {
		return _liveBytes;
	}

	// Estimated bytes allocated since the last collection.
	public static Int64 BytesSinceCollect() {
		return _bytesSinceCollect;
	}

	// Bytes marked so far in this collection, in every set but InternedStrings.
	public static Int64 MarkedHeapBytes() {
		Int64 n = BigStrings.MarkedBytes() + Lists.MarkedBytes() + Maps.MarkedBytes();
		n += Errors.MarkedBytes() + Functions.MarkedBytes() + Handles.MarkedBytes();
		return n;
	}

	// True while a full collection (one that marks interned strings) runs.
	public static Boolean IsFullCollection() {
		return _fullCollection;
	}

	// Let the running VM allocate about `bytes` more (from now) before NoteAlloc
	// asks for a collection, so its memory limit is checked in time.  Pass
	// Int64.MaxValue for no limit.  Returns the previous headroom, for a nested
	// run to restore.  (VM.Run calls this; hosts don't need to.)
	public static Int64 SetRunHeadroom(Int64 bytes) {
		Int64 prev = _runHeadroom;
		_runHeadroom = bytes;
		_runHeadroomBase = _bytesSinceCollect;
		UpdateAllocTrigger();
		return prev;
	}

	private static void UpdateAllocTrigger() {
		if (_collectRequested) {
			_allocTrigger = Int64.MaxValue;
			return;
		}
		Int64 trigger = _collectAllowance;
		if (_runHeadroom < Int64.MaxValue - _runHeadroomBase) {
			Int64 runTrigger = _runHeadroomBase + _runHeadroom;
			if (runTrigger < trigger) trigger = runTrigger;
		}
		_allocTrigger = trigger;
	}

	public static Value NewString(String s) {
		NoteAlloc(StringOverheadBytes + s.Length); // CPP: NoteAlloc(StringOverheadBytes + s.LengthB());
		Int32 idx = BigStrings.AllocItem();
		BigStrings.SetData(idx, s);
		return Value.make_gc(BigStringSet, idx);
	}

	// Look up s in the intern table; on miss, allocate a slot in the
	// semi-immortal InternedStrings set and record the mapping.
	public static Value InternString(String s) {
		Int32 idx;
		if (_internTable.TryGetValue(s, out idx)) {
			return Value.make_gc(InternedStringSet, idx);
		}
		NoteAlloc(StringOverheadBytes + s.Length); // CPP: NoteAlloc(StringOverheadBytes + s.LengthB());
		idx = InternedStrings.AllocItem();
		InternedStrings.SetData(idx, s);
		_internTable[s] = idx;
		return Value.make_gc(InternedStringSet, idx);
	}

	public static Value NewList(Int32 capacity = 8) {
		NoteAlloc(ListOverheadBytes);		// (elements are charged as they're added)
		Int32 idx = Lists.AllocItem();
		Lists.Init(idx, capacity);
		return Value.make_gc(ListSet, idx);
	}

	// Create a computed list: element i is baseVal + increment * i, for `length`
	// elements.  Pass increment = Value.Null to repeat baseVal (for `[x] * n`).
	public static Value NewComputedList(Value baseVal, Value increment, Int32 length) {
		NoteAlloc(ListOverheadBytes + 3 * ListItemBytes);
		Int32 idx = Lists.AllocItem();
		GCList item = Lists.Get(idx);
		item.InitComputed(baseVal, increment, length);
		Lists.Set(idx, item);
		return Value.make_gc(ListSet, idx);
	}

	public static Value NewMap(Int32 capacity = 8) {
		NoteAlloc(MapOverheadBytes);		// (entries are charged as they're added)
		Int32 idx = Maps.AllocItem();
		Maps.Init(idx, capacity);
		return Value.make_gc(MapSet, idx);
	}

	// Wrap an existing dictionary as a map Value, sharing its storage rather
	// than copying entries.  The resulting map and the source dictionary refer
	// to the same underlying table, so later mutations to either are visible
	// through the other (matching MiniScript 1.x host semantics).
	public static Value NewMapFromDict(Dictionary<Value, Value> items) {
		NoteAlloc(MapOverheadBytes + MapEntryBytes * items.Count);
		Int32 idx = Maps.AllocItem();
		Maps.SetItems(idx, items);
		return Value.make_gc(MapSet, idx);
	}

	// The `globals` map: a map whose entire storage is the given global slot
	// table.  Unlike a VarMap-backed map there is no second tier -- Items stays
	// null, and every key lives in a slot -- so there is nothing to gather,
	// rebind, or keep in sync.  See cs/Globals.cs and notes/GLOBALS.md.
	public static Value NewGlobalsMap(Globals g) {
		NoteAlloc(MapOverheadBytes);
		Int32 idx = Maps.AllocItem();
		Maps.InitAsGlobals(idx, g);
		return Value.make_gc(MapSet, idx);
	}

	public static Value NewError(Value message, Value inner, Value stack, Value isa) {
		NoteAlloc(ErrorBytes);
		Int32 idx = Errors.AllocItem();
		Errors.SetFields(idx, message, inner, stack, isa);
		return Value.make_gc(ErrorSet, idx);
	}

	public static Value NewFuncRef(FuncDef func, Value outerVars) {
		NoteAlloc(FuncRefBytes);
		Int32 idx = Functions.AllocItem();
		Functions.SetFields(idx, func, outerVars);
		return Value.make_gc(FunctionSet, idx);
	}

	// bytes: how much host memory userData holds, if the host wants it counted
	// toward memory use and limits (see GCHandle.Bytes); 0 if not.
	public static Value NewHandle(object userData, HandleFinalizer callback, Int64 bytes = 0) {
		NoteAlloc(HandleOverheadBytes + bytes);
		Int32 idx = Handles.AllocItem();
		Handles.SetFields(idx, userData, callback, bytes);
		return Value.make_gc(HandleSet, idx);
	}

	// Update the bytes of host data behind `handle` (as declared to NewHandle),
	// for when the host has resized it.  Growth is charged to the byte trigger
	// like any other allocation (shrinking is not credited, just as freeing
	// isn't; the next collection finds the true total).  Live bytes, and the
	// memory use of the VM holding the handle, reflect the new size as of the
	// next collection.  Does nothing if `handle` is not a handle.
	public static void SetHandleBytes(Value handle, Int64 bytes) {
		if (!handle.IsHandle()) return;
		if (bytes < 0) bytes = 0;
		Int32 idx = handle.ItemIndex();
		Int64 growth = bytes - Handles.Get(idx).Bytes;
		Handles.SetBytes(idx, bytes);
		if (growth > 0) NoteAlloc(growth);
	}

	// ── Root set ─────────────────────────────────────────────────────────────

	public static void AddRoot(Value v) {
		_roots.Add(v);
	}
	public static void RemoveRoot(Value v) {
		_roots.Remove(v);
	}
	public static void ClearRoots() {
		_roots.Clear();
	}

	// Register a mark callback, returning its slot, which can be passed to
	// UnregisterMarkCallbackSlot to unregister it in O(1).
	public static Int32 RegisterMarkCallback(MarkCallback fn, object userData) {
		Int32 n = _freeMarkSlots.Count;
		if (n > 0) {
			Int32 slot = _freeMarkSlots[n - 1];
			_freeMarkSlots.RemoveAt(n - 1);
			_markCallbackFns[slot] = fn;
			_markCallbackData[slot] = userData;
			return slot;
		}
		_markCallbackFns.Add(fn);
		_markCallbackData.Add(userData);
		return _markCallbackFns.Count - 1;
	}

	// Unregister the mark callback in the given slot (as returned by
	// RegisterMarkCallback).  The slot is left empty, for reuse.
	public static void UnregisterMarkCallbackSlot(Int32 slot) {
		if (slot < 0 || slot >= _markCallbackFns.Count || _markCallbackFns[slot] == null) return;
		_markCallbackFns[slot] = null;
		_markCallbackData[slot] = null;
		_freeMarkSlots.Add(slot);
	}

	// Unregister a mark callback by function and user data.  This has to search
	// for it; UnregisterMarkCallbackSlot is faster, if you kept the slot.
	public static void UnregisterMarkCallback(MarkCallback fn, object userData) {
		for (Int32 i = 0; i < _markCallbackFns.Count; i++) {
			if (_markCallbackFns[i] == fn && _markCallbackData[i] == userData) {
				UnregisterMarkCallbackSlot(i);
				return;
			}
		}
	}

	// ── GC cycle ─────────────────────────────────────────────────────────────

	[MethodImpl(AggressiveInlining)]
	public static void Mark(Value v) {
		if (!v.IsGCObject()) return;
		DispatchMark(v.GCSetIndex(), v.ItemIndex());
	}

	private static void DispatchMark(Int32 setIdx, Int32 itemIdx) {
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

	// Run a full mark-sweep cycle, including the InternedStrings set.
	// Interned strings unreachable from roots are removed
	// from the intern table and then swept.  Use this for explicit resets,
	// memory-pressure events, or VM teardown.
	public static void FullCollectGarbage() {
		CollectGarbageInternal(true);
	}

	// Collect, but only if enough has happened since the last time to be worth
	// it.  Safe to call often; the host is expected to call it once per frame.
	//
	// There are two triggers, and whichever comes first wins:
	//
	//   Allocation volume -- enough objects allocated since the last collection
	//   (see GCAllocGrowthFactor).  This bounds the garbage backlog by the size
	//   of the live set rather than by allocation rate, so a script churning out
	//   thousands of short-lived lists per frame cannot balloon memory while it
	//   waits for the clock.
	//
	//   Ticks -- GCIntervalTicks since the last collection, pulled earlier by
	//   live handles.  This runs finalizers promptly for a script that allocates
	//   little but holds scarce host resources.
	//
	// A third, rarer trigger makes the collection a full one, which also frees
	// unused interned strings: the interned set has grown large, and much larger
	// than it was after the last full collection (see GCInternMinForFullCollect).
	//
	// A collection is not O(live set).  Marking is, but clearing mark bits and
	// sweeping each walk every slot, and the sweep
	// does real work for each dead object.  Collecting every frame would pay
	// for the slot walks with nothing to show for it; collecting rarely just
	// saves the sweep work up into one long pause.
	//
	// `encouraged` says the caller is at a known-good moment -- an explicit
	// yield, or the start of a wait -- where the pause is hidden by idleness
	// that was going to happen anyway.  Such calls use the lower thresholds and
	// so get first crack at collecting; the ordinary per-frame call is the
	// fallback that guarantees collection happens even in a script that never
	// yields.
	//
	// Every caller must be at a VM safe point.  VM.MarkRoots scans the register
	// stack (including the current frame), every call frame, globals, and
	// pending-call results, so being inside an intrinsic is fine on its own --
	// `yield` and `wait` both call here.  What is NOT safe is holding a GC Value
	// in a host/C++ local that is not also reachable from those roots, since
	// nothing will mark it.  A resumable intrinsic should also call only on its
	// fresh-call branch; a continuation runs on every VM step, and collecting
	// from there would fire far more often than the interval implies.
	public static void MaybeCollect(Boolean encouraged = false) {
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

	// Slots in use across the sets an ordinary collection sweeps.  Interned
	// strings are left out; only FullCollectGarbage sweeps them.
	private static Int32 InUseCount() {
		Int32 n = BigStrings.LiveCount() + Lists.LiveCount() + Maps.LiveCount();
		n += Errors.LiveCount() + Functions.LiveCount() + Handles.LiveCount();
		return n;
	}

	// Run a full mark-sweep cycle.
	public static void CollectGarbage() {
		CollectGarbageInternal(false);
	}

	private static void CollectGarbageInternal(Boolean includeInterned) {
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
		for (Int32 i = 0; i < _markCallbackFns.Count; i++) {
			if (_markCallbackFns[i] != null) _markCallbackFns[i](_markCallbackData[i]);
		}

		// 2b. Mark from explicit roots.
		for (Int32 i = 0; i < _roots.Count; i++) Mark(_roots[i]);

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
		_collectRequested = false;
		_collectAllowance = (Int64)(_liveBytes * GCAllocGrowthFactor);
		if (_collectAllowance < GCMinBytesBeforeCollect) _collectAllowance = GCMinBytesBeforeCollect;
		_runHeadroomBase = 0;
		UpdateAllocTrigger();
	}

	private static void SweepInternTable() {
		List<String> dead = new List<String>();
		foreach (KeyValuePair<String, Int32> kvp in _internTable) { // CPP: for (String key : _internTable.Keys()) {
			String key = kvp.Key;		// CPP:
			Int32 slot = kvp.Value;		// CPP: Int32 slot = _internTable[key];
			if (!InternedStrings.IsLiveSlot(slot)) dead.Add(key);
		}
		for (Int32 i = 0; i < dead.Count; i++) _internTable.Remove(dead[i]);
		InternedStrings.Sweep();
	}

	// ── Convenience accessors ─────────────────────────────────────────────────

	// A reference to a heap string's item, in whichever set holds it.  Like
	// GCStringSet.GetRef, it is invalidated by creating any new string.
	[MethodImpl(AggressiveInlining)]
	public static ref GCString GetString(Value v) {
		if (v.GCSetIndex() == InternedStringSet) {
			return ref InternedStrings.GetRef(v.ItemIndex()); // CPP: return InternedStrings.GetRef(v.ItemIndex());
		}
		return ref BigStrings.GetRef(v.ItemIndex()); // CPP: return BigStrings.GetRef(v.ItemIndex());
	}
	public static GCList GetList(Value v) {
		return Lists.Get(v.ItemIndex());
	}
	public static GCMap GetMap(Value v) {
		return Maps.Get(v.ItemIndex());
	}
	public static GCError GetError(Value v) {
		return Errors.Get(v.ItemIndex());
	}
	public static GCFunction GetFuncRef(Value v) {
		return Functions.Get(v.ItemIndex());
	}
	public static GCHandle GetHandle(Value v) {
		return Handles.Get(v.ItemIndex());
	}

	//*** BEGIN CS_ONLY ***
	// ── Static helper for content-based string access ─────────────────────────
	// Used by GCMap for content-based key hashing and equality.
	// (Or is it?  ToDo: see if this is still needed.)
	
	[MethodImpl(AggressiveInlining)]
	public static String GetStringContent(Value v) {
		if (v.IsTinyString()) {
			Int32 len = v.TinyLen();
			char[] chars = new Char[len];
			for (Int32 i = 0; i < len; i++) chars[i] = (char)((v.Bits() >> (8 * (i + 1))) & 0xFF);
			return new String(chars);
		}
		if (v.IsHeapString()) {
			GCStringSet set;
			set = (v.GCSetIndex() == InternedStringSet) ? InternedStrings : BigStrings;
			String data = set.Get(v.ItemIndex()).Data;
			return data != null ? data : "";
		}
		return "";
	}
	//*** END CS_ONLY ***
}

}
