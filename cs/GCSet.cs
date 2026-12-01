using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using static System.Runtime.CompilerServices.MethodImplOptions;
// H: #include "GCInterfaces.g.h"
// H: #include "GCItems.g.h"

namespace MiniScript {

//
// Non-generic abstract base for all GC item pools.
// Manages bookkeeping metadata (InUse, Marked, free-list).
// Subclasses supply the typed item list and the three abstract item operations.
// Satisfies the IGCSet conceptual interface (see GCInterfaces.cs).
//
public abstract class GCSetBase {
	protected List<Boolean> _inUse = new List<Boolean>();
	protected List<Boolean> _marked = new List<Boolean>();
	protected List<Int32> _free = new List<Int32>();

	// Slots currently in use.  Maintained incrementally rather than counted on
	// demand: LiveCount() is called on every MaybeCollect tick, and scanning
	// _inUse there would be O(slots ever allocated) once per frame.  _inUse is
	// written in exactly three places, all in this class (both AllocItem
	// branches, and Sweep), so the tally cannot drift.
	protected Int32 _liveCount = 0;

	// Estimated bytes of the items marked since the last PrepareForGC (see
	// GCManager's byte accounting).  Mark adds each item's size as it marks it,
	// so a caller can measure what one set of roots reaches by reading this
	// before and after marking them.  For the InternedStrings set, which only a
	// full collection prepares and marks, it keeps its value in between.
	protected Int64 _markedBytes = 0;

	// Subclass calls item[idx].MarkChildren() and returns item[idx].EstimateSize().
	protected abstract Int64 CallMarkChildren(Int32 idx);

	// Subclass calls item[idx].OnSweep().
	protected abstract void CallOnSweep(Int32 idx);

	// Subclass appends a default-constructed item to its items list.
	protected abstract void AppendItem();

	// Subclass drops its items from newCount on, and releases their spare
	// capacity if trimCapacity.
	protected abstract void TruncateItems(Int32 newCount, Boolean trimCapacity);

	// Sweep releases spare capacity only when at least this many slots came off
	// the end, so small tables are not reallocated over a handful of slots.
	private const Int32 TrimCapacityMinSlots = 1024;

	// ── Allocation ───────────────────────────────────────────────────────────

	public Int32 AllocItem() {
		Int32 idx;
		_liveCount++;
		if (_free.Count > 0) {
			idx = _free[_free.Count - 1];
			_free.RemoveAt(_free.Count - 1);
			_inUse[idx]  = true;
			_marked[idx] = false;
		} else {
			idx = _inUse.Count;
			_inUse.Add(true);
			_marked.Add(false);
			AppendItem();
		}
		return idx;
	}

	// ── IGCSet implementation ─────────────────────────────────────────────────

	public void PrepareForGC() {
		for (Int32 i = 0; i < _marked.Count; i++) _marked[i] = false;
		_markedBytes = 0;
	}

	public void Mark(Int32 idx) {
		if (_marked[idx]) return;
		_marked[idx] = true;
		// (Two statements, not one +=: marking the children may add to
		// _markedBytes too, and C++11 leaves `x += f()` unsequenced.)
		Int64 size = CallMarkChildren(idx);
		_markedBytes += size;
	}

	public Int64 MarkedBytes() {
		return _markedBytes;
	}

	// Free every in-use slot that is not marked, then give
	// back the free slots at the end of the table.
	//
	// Slots cannot be moved -- every Value that refers to one bakes in its
	// index -- so only the tail can be trimmed.  To keep the tail trimmable, the
	// free list is rebuilt so that AllocItem hands out the lowest free index
	// first; live objects then settle toward the front of the table instead of
	// staying scattered up to its high-water mark.  The rebuild is one more
	// pass over a table that Sweep is already walking.
	public void Sweep() {
		Int32 count = _inUse.Count;
		Int32 lastInUse = -1;
		for (Int32 i = 0; i < count; i++) {
			if (!_inUse[i]) continue;
			if (!_marked[i]) {
				CallOnSweep(i);
				_inUse[i] = false;
				_liveCount--;
			} else {
				lastInUse = i;
			}
		}

		// Truncating is cheap, since the removed slots are already empty.
		// Returning their memory means reallocating, so do that only when the
		// table has shrunk a lot; otherwise a heap that swings around a steady
		// size would reallocate on every cycle.
		Int32 newCount = lastInUse + 1;
		Boolean trimCapacity = false;
		if (newCount < count) {
			Int32 removed = count - newCount;
			trimCapacity = (removed >= TrimCapacityMinSlots && newCount < count / 4);
			_inUse.RemoveRange(newCount, removed);
			_marked.RemoveRange(newCount, removed);
			TruncateItems(newCount, trimCapacity);
			if (trimCapacity) {
				_inUse.TrimExcess();
				_marked.TrimExcess();
			}
		}

		// Rebuild the free list highest index first, so that AllocItem (which
		// pops from the end) reuses the lowest free slot.
		_free.Clear();
		for (Int32 i = newCount - 1; i >= 0; i--) {
			if (!_inUse[i]) _free.Add(i);
		}
		if (trimCapacity) _free.TrimExcess();
	}

	// True if slot idx is currently in use and will survive the next Sweep
	// (it was marked this cycle).
	public Boolean IsLiveSlot(Int32 idx) {
		return _inUse[idx] && _marked[idx];
	}

	public Int32 LiveCount() {
		return _liveCount;
	}

	// Length of the slot table, live or free.  Sweep trims free slots off the
	// end, so this is the high-water mark only since the last collection.
	public Int32 SlotCount() {
		return _inUse.Count;
	}
}

// ── GCStringSet ───────────────────────────────────────────────────────────────

public class GCStringSet : GCSetBase {
	private List<GCString> _items;

	public GCStringSet(Int32 initialCapacity = 64) {
		_items = new List<GCString>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCString item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCString());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCString Get(Int32 idx) {
		return _items[idx];
	}

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct.  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new string -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	[MethodImpl(AggressiveInlining)]
	public ref GCString GetRef(Int32 idx) {
		return ref CollectionsMarshal.AsSpan(_items)[idx]; // CPP: return _items[idx];
	}

	[MethodImpl(AggressiveInlining)]
	public void SetData(Int32 idx, String s) {
		GCString item = _items[idx];
		item.Data = s;
		//*** BEGIN CS_ONLY ***
		item.CpLen = -1;      // not yet measured; see GCString
		item.CursorChar = 0;
		item.CursorUnit = 0;
		//*** END CS_ONLY ***
		_items[idx] = item;
	}

	//*** BEGIN CS_ONLY ***
	// Character-index cache, for cs/Value.cs; see GCString for what it holds.
	// These live here because GCString is a struct, so a caller holding one
	// fetched with Get() would be updating a copy of it.

	[MethodImpl(AggressiveInlining)]
	public Int32 GetCpLen(Int32 idx) {
		return _items[idx].CpLen;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetCpLen(Int32 idx, Int32 cpLen) {
		GCString item = _items[idx];
		item.CpLen = cpLen;
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void GetCursor(Int32 idx, out Int32 cursorChar, out Int32 cursorUnit) {
		GCString item = _items[idx];
		cursorChar = item.CursorChar;
		cursorUnit = item.CursorUnit;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetCursor(Int32 idx, Int32 cursorChar, Int32 cursorUnit) {
		GCString item = _items[idx];
		item.CursorChar = cursorChar;
		item.CursorUnit = cursorUnit;
		_items[idx] = item;
	}
	//*** END CS_ONLY ***
}

// ── GCListSet ─────────────────────────────────────────────────────────────────

public class GCListSet : GCSetBase {
	private List<GCList> _items;

	public GCListSet(Int32 initialCapacity = 64) {
		_items = new List<GCList>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCList item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCList());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCList Get(Int32 idx) {
		return _items[idx];
	}

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new list -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	[MethodImpl(AggressiveInlining)]
	public ref GCList GetRef(Int32 idx) {
		return ref CollectionsMarshal.AsSpan(_items)[idx]; // CPP: return _items[idx];
	}

	public void Init(Int32 idx, Int32 capacity) {
		GCList item = _items[idx];
		item.Init(capacity);
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetFrozen(Int32 idx, Boolean frozen) {
		GCList item = _items[idx];
		item.Frozen = frozen;
		_items[idx] = item;
	}

	// Write back a (possibly mutated/materialized) GCList value.  Mutating
	// operations must call this so a materialized list's new Items reference and
	// cleared Computed flag are not lost to struct-copy semantics.
	[MethodImpl(AggressiveInlining)]
	public void Set(Int32 idx, GCList item) {
		_items[idx] = item;
	}
}

// ── GCMapSet ──────────────────────────────────────────────────────────────────

public class GCMapSet : GCSetBase {
	private List<GCMap> _items;

	public GCMapSet(Int32 initialCapacity = 64) {
		_items = new List<GCMap>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCMap item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCMap());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCMap Get(Int32 idx) {
		return _items[idx];
	}

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new map -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	[MethodImpl(AggressiveInlining)]
	public ref GCMap GetRef(Int32 idx) {
		return ref CollectionsMarshal.AsSpan(_items)[idx]; // CPP: return _items[idx];
	}

	public void Init(Int32 idx, Int32 capacity) {
		GCMap item = _items[idx];
		item.Init(capacity);
		_items[idx] = item;
	}

	// Remove a key, writing the struct back afterwards: GCMap.Remove may build
	// the map's position index on its first removal, and that assignment would
	// otherwise land in the copy Get() returned.
	public Boolean Remove(Int32 idx, Value key) {
		GCMap item = _items[idx];
		Boolean removed = item.Remove(key);
		_items[idx] = item;
		return removed;
	}

	// Initialize a slot as the `globals` map view; see GCManager.NewGlobalsMap.
	public void InitAsGlobals(Int32 idx, Globals g) {
		GCMap item = _items[idx];
		item.InitAsGlobals(g);
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetFrozen(Int32 idx, Boolean frozen) {
		GCMap item = _items[idx];
		item.Frozen = frozen;
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetSetterStatus(Int32 idx, Int32 status) {
		GCMap item = _items[idx];
		item._setterStatus = status;
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetVmb(Int32 idx, VarMapBacking vmb) {
		GCMap item = _items[idx];
		item._vmb = vmb;
		_items[idx] = item;
	}

	// Attach an existing dictionary as this slot's contents, sharing its
	// storage rather than copying entries (Dictionary assignment shares the
	// underlying table).  Leaves Frozen and _vmb untouched, so this is meant
	// for a freshly allocated slot.  See GCManager.NewMapFromDict.
	[MethodImpl(AggressiveInlining)]
	public void SetItems(Int32 idx, Dictionary<Value, Value> items) {
		GCMap item = _items[idx];
		item.Items = items;
		// Seed the iteration order from what the dictionary already holds.  The
		// host owns that dictionary and may add to it afterwards, which GCMap
		// cannot see; GCMap.EnsureOrder notices the drift and rebuilds.
		item.SeedOrder();
		_items[idx] = item;
	}
}

// ── GCErrorSet ────────────────────────────────────────────────────────────────

public class GCErrorSet : GCSetBase {
	private List<GCError> _items;

	public GCErrorSet(Int32 initialCapacity = 64) {
		_items = new List<GCError>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCError item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCError());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCError Get(Int32 idx) {
		return _items[idx];
	}

	[MethodImpl(AggressiveInlining)]
	public void SetFields(Int32 idx, Value message, Value inner, Value stack, Value isa) {
		GCError item = _items[idx];
		item.Message = message;
		item.Inner   = inner;
		item.Stack   = stack;
		item.Isa     = isa;
		_items[idx] = item;
	}
}

// ── GCHandleSet ───────────────────────────────────────────────────────────────

public class GCHandleSet : GCSetBase {
	private List<GCHandle> _items;

	public GCHandleSet(Int32 initialCapacity = 16) {
		_items = new List<GCHandle>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCHandle item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCHandle());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCHandle Get(Int32 idx) {
		return _items[idx];
	}

	[MethodImpl(AggressiveInlining)]
	public void SetFields(Int32 idx, object userData, HandleFinalizer callback, Int64 bytes) {
		GCHandle item = _items[idx];
		item.UserData = userData;
		item.Callback = callback;
		item.Bytes = bytes;
		_items[idx] = item;
	}

	[MethodImpl(AggressiveInlining)]
	public void SetBytes(Int32 idx, Int64 bytes) {
		GCHandle item = _items[idx];
		item.Bytes = bytes;
		_items[idx] = item;
	}
}

// ── GCFuncRefSet ──────────────────────────────────────────────────────────────

public class GCFuncRefSet : GCSetBase {
	private List<GCFunction> _items;

	public GCFuncRefSet(Int32 initialCapacity = 64) {
		_items = new List<GCFunction>(initialCapacity);
	}

	protected override Int64 CallMarkChildren(Int32 idx) {
		_items[idx].MarkChildren();
		return _items[idx].EstimateSize();
	}
	protected override void CallOnSweep(Int32 idx) {
		GCFunction item = _items[idx];
		item.OnSweep();
		_items[idx] = item;
	}
	protected override void AppendItem() {
		_items.Add(new GCFunction());
	}
	protected override void TruncateItems(Int32 newCount, Boolean trimCapacity) {
		_items.RemoveRange(newCount, _items.Count - newCount);
		if (trimCapacity) _items.TrimExcess();
	}

	[MethodImpl(AggressiveInlining)]
	public GCFunction Get(Int32 idx) {
		return _items[idx];
	}

	[MethodImpl(AggressiveInlining)]
	public void SetFields(Int32 idx, FuncDef func, Value outerVars) {
		GCFunction item = _items[idx];
		item.Func = func;
		item.OuterVars = outerVars;
		_items[idx] = item;
	}
}

}
