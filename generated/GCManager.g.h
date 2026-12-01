// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: GCManager.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
#include "GCInterfaces.g.h"
#include "GCSet.g.h"

namespace MiniScript {
typedef void (*MarkCallback)(void* userData);

// DECLARATIONS

// Central GC coordinator.  Owns the five typed GCSets and an explicit root list.
// Mark(Value) dispatches to the right GCSet using the GCSet index baked into
// the Value bits — no switch statement, just array indexing.
class GCManager {
	public: static const Int32 BigStringSet;
	public: static const Int32 ListSet;
	public: static const Int32 MapSet;
	public: static const Int32 ErrorSet;
	public: static const Int32 FunctionSet;
	public: static const Int32 InternedStringSet;
	public: static const Int32 HandleSet;
	public: static const Int32 InternThreshold;
	public: static GCStringSet BigStrings;
	public: static GCStringSet InternedStrings;
	public: static GCListSet Lists;
	public: static GCMapSet Maps;
	public: static GCErrorSet Errors;
	public: static GCFuncRefSet Functions;
	public: static GCHandleSet Handles;
	public: static Int32 SetterGeneration;

	// GCSet indices — these constants define the encoding baked into every GC Value.

	// Length boundary for interning: heap strings with Length < InternThreshold
	// are placed in the InternedStrings set and deduplicated via _internTable.
	// Strings of Length >= InternThreshold go into the ordinary BigStrings set.

	// Typed accessors; use these to allocate new objects.

	// Version stamp for the per-map property-setter caches (GCMap._setterStatus).
	// It is bumped whenever anything could change the answer to "does this map's
	// __isa chain hold a setter?" -- a setter key stored or removed, or an __isa
	// link rewired -- which invalidates every cached "clean" stamp at once.  That
	// matters because maps have no back-pointers, so there is no way to find and
	// invalidate the descendants of a map that just gained a setter.
	// It lives here rather than on the VM because the maps it describes are
	// global; two VMs sharing this heap must share the stamp as well.
	// Starts at 1 so that it never equals the 0 that means "unknown", and skips
	// back past 0 and -1 on the (theoretical) wrap.

	public: static void NoteSetterChange();
	private: static Dictionary<String, Int32> _internTable;
	private: static Boolean _fullCollection;
	public: static Int32 GCIntervalTicks;
	public: static Int32 GCMinIntervalTicks;
	public: static Int32 GCEncouragedIntervalTicks;
	public: static Int32 GCEncouragedMinIntervalTicks;
	public: static Int32 GCHandlesForMinInterval;
	private: static Int32 _ticksSinceCollect;
	public: static Double GCAllocGrowthFactor;
	public: static Int32 GCMinAllocsBeforeCollect;
	private: static Int32 _inUseAfterCollect;
	public: static Int32 GCInternMinForFullCollect;
	public: static Double GCInternGrowthForFullCollect;
	private: static Int32 _internedAfterFullCollect;
	public: static const Int32 StringOverheadBytes; // plus one per byte (C++) or code unit (C#)
	public: static const Int32 ListOverheadBytes;
	public: static const Int32 ListItemBytes;
	public: static const Int32 MapOverheadBytes;
	public: static const Int32 MapEntryBytes;
	public: static const Int32 ErrorBytes;
	public: static const Int32 FuncRefBytes;
	public: static const Int32 HandleOverheadBytes; // plus the bytes the host declares
	public: static Int64 GCMinBytesBeforeCollect;
	private: static Int64 _bytesSinceCollect;
	private: static Int64 _liveBytes;
	private: static Int64 _collectAllowance;
	private: static Int64 _runHeadroom;
	private: static Int64 _runHeadroomBase;
	private: static Int64 _allocTrigger;
	private: static Boolean _collectRequested;
	private: static List<Value> _roots;
	private: static List<MarkCallback> _markCallbackFns;
	private: static List<object> _markCallbackData;
	private: static List<Int32> _freeMarkSlots; // unregistered slots, for reuse

	// Content-addressed intern table for short heap strings.
	// Maps string content → InternedStrings slot index.

	// When true, the current GC pass is a full collection that also marks
	// and sweeps the InternedStrings set.  Normal cycles leave it untouched.

	// ── MaybeCollect tuning ──────────────────────────────────────────────────
	// All intervals are counted in ticks, where a tick is one MaybeCollect(false)
	// call.  GCManager has no notion of a frame; the caller defines the tick by
	// how often it calls, and a host game loop calling once per frame makes the
	// defaults below read as "60 frames" etc.  Public so a host (or a future
	// intrinsic) can retune them without a rebuild.

	// No live handles, ordinary tick: collect about once per second at 60fps.

	// Floor for an ordinary tick.  However many handles are live, we never
	// collect more often than this -- a busy handle churn must not turn into a
	// mark-sweep every other frame.

	// The same two numbers for an "encouraged" call -- a moment the caller knows
	// is a good one (an explicit yield, the start of a wait), where a collection
	// is cheap in wall-clock terms because we were about to be idle anyway.

	// Live-handle count at which the interval reaches its floor.  Handles are
	// the objects with finalizers -- file descriptors, GPU resources, host
	// buffers -- and their cost is not their memory footprint, so their number
	// (not bytes allocated) is what pulls collection earlier.

	// Ticks since the last collection.  Only an ordinary (non-encouraged) call
	// advances this, so it stays an honest frame count even when a script yields
	// several times per frame.

	// ── Allocation-volume trigger ────────────────────────────────────────────
	// Independent of ticks: collect once the objects allocated since the last
	// collection reach GCAllocGrowthFactor times the number that survived it.
	// 1.0 lets the heap roughly double between collections, the usual choice
	// for a mark-sweep collector (Lua's default pause is the same).

	// Floor for that allowance, so a small heap is not collected every frame.
	// A small list or map costs on the order of 100 bytes, so this lets about
	// 10 MB of garbage build up before the allocation trigger fires.

	// Objects in use (not counting interned strings) just after the last
	// collection.

	// ── Full-collection trigger ──────────────────────────────────────────────
	// Interned strings are freed only by a full collection, so a script that
	// keeps making new short strings (a frame counter, a score label) would
	// otherwise grow without limit.  MaybeCollect does a full collection when
	// the interned set has both reached GCInternMinForFullCollect strings and
	// grown by GCInternGrowthForFullCollect times its size just after the last
	// full collection.  Both are deliberately conservative: an interned string
	// costs a couple of hundred bytes, so 50,000 of them is about 10 MB.

	// Interned strings in use just after the last full collection.

	// ── Byte accounting ──────────────────────────────────────────────────────
	// The GC estimates how many bytes objects occupy, two ways:
	//   Allocated since the last collection: every object created or grown adds
	//   its estimated size to a running counter (NoteAlloc).  This drives the
	//   byte trigger below, so a script holding a few huge strings is collected
	//   as promptly as one holding many small lists.  It is a static add, with no
	//   per-VM work.
	//   Live: each collection adds up the sizes of the objects it marks (each
	//   GCSet keeps a MarkedBytes total).  A VM reads that total before and after
	//   marking its own roots, which gives its memory use (VM.MemoryUsed) for a
	//   per-VM limit (VM.MemoryLimit).  An object reachable from two VMs counts
	//   only toward whichever VM marked it first.  Interned strings are marked
	//   only by a full collection, so their share is as of the last one.
	// The sizes are rough, platform-independent estimates of what each object
	// costs (a fixed overhead plus so much per element), not exact allocations.

	// Byte trigger: collect once the bytes allocated since the last collection
	// reach GCAllocGrowthFactor times the live bytes it found, with this floor.

	// Estimated bytes allocated since the last collection.

	// Live bytes found by the last collection (interned strings as of the last
	// full collection), and the byte allowance derived from it.

	// How much more the running VM may allocate before it should stop at a safe
	// point to have its memory limit checked, counted from _runHeadroomBase (the
	// value of _bytesSinceCollect when it was set).  Int64.MaxValue: no limit.

	// The value of _bytesSinceCollect at which NoteAlloc asks for a collection:
	// the lesser of the allowance and the running VM's headroom, or
	// Int64.MaxValue once a request is pending.

	// True from a NoteAlloc request until the next collection.

	// ── Mark callbacks ───────────────────────────────────────────────────────
	// Callback registered by a VM (or any other root provider) and invoked once
	// per CollectGarbage cycle.  The callback must call GCManager.Mark(v) on
	// every root Value it owns.

	public: static void Init();

	// ── Value factories ──────────────────────────────────────────────────────

	// Note that an object of about `bytes` bytes was just created, or an object
	// just grew by about that much.  Past the trigger, this asks for a
	// collection: the running VM (if any) stops at its next instruction so that
	// VM.Run can collect there, at a safe point.  Collection never happens here,
	// in the middle of an allocation.
	public: static void NoteAlloc(Int64 bytes);

	private: static void RequestCollection();

	// True when NoteAlloc has asked for a collection that hasn't happened yet.
	public: static Boolean CollectRequested();

	// Estimated live bytes as of the last collection (interned strings as of
	// the last full collection).
	public: static Int64 LiveBytes();

	// Estimated bytes allocated since the last collection.
	public: static Int64 BytesSinceCollect();

	// Bytes marked so far in this collection, in every set but InternedStrings.
	public: static Int64 MarkedHeapBytes();

	// True while a full collection (one that marks interned strings) runs.
	public: static Boolean IsFullCollection();

	// Let the running VM allocate about `bytes` more (from now) before NoteAlloc
	// asks for a collection, so its memory limit is checked in time.  Pass
	// Int64.MaxValue for no limit.  Returns the previous headroom, for a nested
	// run to restore.  (VM.Run calls this; hosts don't need to.)
	public: static Int64 SetRunHeadroom(Int64 bytes);

	private: static void UpdateAllocTrigger();

	public: static Value NewString(String s);

	// Look up s in the intern table; on miss, allocate a slot in the
	// semi-immortal InternedStrings set and record the mapping.
	public: static Value InternString(String s);

	public: static Value NewList(Int32 capacity = 8);

	// Create a computed list: element i is baseVal + increment * i, for `length`
	// elements.  Pass increment = Value.Null to repeat baseVal (for `[x] * n`).
	public: static Value NewComputedList(Value baseVal, Value increment, Int32 length);

	public: static Value NewMap(Int32 capacity = 8);

	// Wrap an existing dictionary as a map Value, sharing its storage rather
	// than copying entries.  The resulting map and the source dictionary refer
	// to the same underlying table, so later mutations to either are visible
	// through the other (matching MiniScript 1.x host semantics).
	public: static Value NewMapFromDict(Dictionary<Value, Value> items);

	// The `globals` map: a map whose entire storage is the given global slot
	// table.  Unlike a VarMap-backed map there is no second tier -- Items stays
	// null, and every key lives in a slot -- so there is nothing to gather,
	// rebind, or keep in sync.  See cs/Globals.cs and notes/GLOBALS.md.
	public: static Value NewGlobalsMap(Globals g);

	public: static Value NewError(Value message, Value inner, Value stack, Value isa);

	public: static Value NewFuncRef(FuncDef func, Value outerVars);

	// bytes: how much host memory userData holds, if the host wants it counted
	// toward memory use and limits (see GCHandle.Bytes); 0 if not.
	public: static Value NewHandle(object userData, HandleFinalizer callback, Int64 bytes = 0);

	// Update the bytes of host data behind `handle` (as declared to NewHandle),
	// for when the host has resized it.  Growth is charged to the byte trigger
	// like any other allocation (shrinking is not credited, just as freeing
	// isn't; the next collection finds the true total).  Live bytes, and the
	// memory use of the VM holding the handle, reflect the new size as of the
	// next collection.  Does nothing if `handle` is not a handle.
	public: static void SetHandleBytes(Value handle, Int64 bytes);

	// ── Root set ─────────────────────────────────────────────────────────────

	public: static void AddRoot(Value v);
	public: static void RemoveRoot(Value v);
	public: static void ClearRoots();

	// Register a mark callback, returning its slot, which can be passed to
	// UnregisterMarkCallbackSlot to unregister it in O(1).
	public: static Int32 RegisterMarkCallback(MarkCallback fn, object userData);

	// Unregister the mark callback in the given slot (as returned by
	// RegisterMarkCallback).  The slot is left empty, for reuse.
	public: static void UnregisterMarkCallbackSlot(Int32 slot);

	// Unregister a mark callback by function and user data.  This has to search
	// for it; UnregisterMarkCallbackSlot is faster, if you kept the slot.
	public: static void UnregisterMarkCallback(MarkCallback fn, object userData);

	// ── GC cycle ─────────────────────────────────────────────────────────────

	public: static void Mark(Value v);

	private: static void DispatchMark(Int32 setIdx, Int32 itemIdx);

	// Run a full mark-sweep cycle, including the InternedStrings set.
	// Interned strings unreachable from roots are removed
	// from the intern table and then swept.  Use this for explicit resets,
	// memory-pressure events, or VM teardown.
	public: static void FullCollectGarbage();

	// Collect, but only if enough has happened since the last time to be worth
	// it.  Safe to call often; the host is expected to call it once per frame.
	// There are two triggers, and whichever comes first wins:
	//   Allocation volume -- enough objects allocated since the last collection
	//   (see GCAllocGrowthFactor).  This bounds the garbage backlog by the size
	//   of the live set rather than by allocation rate, so a script churning out
	//   thousands of short-lived lists per frame cannot balloon memory while it
	//   waits for the clock.
	//   Ticks -- GCIntervalTicks since the last collection, pulled earlier by
	//   live handles.  This runs finalizers promptly for a script that allocates
	//   little but holds scarce host resources.
	// A third, rarer trigger makes the collection a full one, which also frees
	// unused interned strings: the interned set has grown large, and much larger
	// than it was after the last full collection (see GCInternMinForFullCollect).
	// A collection is not O(live set).  Marking is, but clearing mark bits and
	// sweeping each walk every slot, and the sweep
	// does real work for each dead object.  Collecting every frame would pay
	// for the slot walks with nothing to show for it; collecting rarely just
	// saves the sweep work up into one long pause.
	// `encouraged` says the caller is at a known-good moment -- an explicit
	// yield, or the start of a wait -- where the pause is hidden by idleness
	// that was going to happen anyway.  Such calls use the lower thresholds and
	// so get first crack at collecting; the ordinary per-frame call is the
	// fallback that guarantees collection happens even in a script that never
	// yields.
	// Every caller must be at a VM safe point.  VM.MarkRoots scans the register
	// stack (including the current frame), every call frame, globals, and
	// pending-call results, so being inside an intrinsic is fine on its own --
	// `yield` and `wait` both call here.  What is NOT safe is holding a GC Value
	// in a host/C++ local that is not also reachable from those roots, since
	// nothing will mark it.  A resumable intrinsic should also call only on its
	// fresh-call branch; a continuation runs on every VM step, and collecting
	// from there would fire far more often than the interval implies.
	public: static void MaybeCollect(Boolean encouraged = Boolean(false));

	// Slots in use across the sets an ordinary collection sweeps.  Interned
	// strings are left out; only FullCollectGarbage sweeps them.
	private: static Int32 InUseCount();

	// Run a full mark-sweep cycle.
	public: static void CollectGarbage();

	private: static void CollectGarbageInternal(Boolean includeInterned);

	private: static void SweepInternTable();

	// ── Convenience accessors ─────────────────────────────────────────────────

	// A reference to a heap string's item, in whichever set holds it.  Like
	// GCStringSet.GetRef, it is invalidated by creating any new string.
	public: static GCString& GetString(Value v);
	public: static GCList GetList(Value v);
	public: static GCMap GetMap(Value v);
	public: static GCError GetError(Value v);
	public: static GCFunction GetFuncRef(Value v);
	public: static GCHandle GetHandle(Value v);

}; // end of struct GCManager

// INLINE METHODS

inline void GCManager::NoteAlloc(Int64 bytes) {
	_bytesSinceCollect += bytes;
	if (_bytesSinceCollect >= _allocTrigger) RequestCollection();
}
inline void GCManager::Mark(Value v) {
	if (!v.IsGCObject()) return;
	DispatchMark(v.GCSetIndex(), v.ItemIndex());
}
inline GCString& GCManager::GetString(Value v) {
	if (v.GCSetIndex() == InternedStringSet) {
		return InternedStrings.GetRef(v.ItemIndex());
	}
	return BigStrings.GetRef(v.ItemIndex());
}

} // end of namespace MiniScript
