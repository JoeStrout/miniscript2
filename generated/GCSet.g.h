// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: GCSet.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
#include "GCInterfaces.g.h"
#include "GCItems.g.h"

namespace MiniScript {

// DECLARATIONS

// Non-generic abstract base for all GC item pools.
// Manages bookkeeping metadata (InUse, Marked, free-list).
// Subclasses supply the typed item list and the three abstract item operations.
// Satisfies the IGCSet conceptual interface (see GCInterfaces.cs).
struct GCSetBase {
	friend class GCSetBaseStorage;
	protected: std::shared_ptr<GCSetBaseStorage> storage;
  public:
	GCSetBase(std::shared_ptr<GCSetBaseStorage> stor) : storage(stor) {}
	GCSetBase() : storage(nullptr) {}
	GCSetBase(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const GCSetBase& inst) { return inst.storage == nullptr; }
	private: GCSetBaseStorage* get() const;
	template<typename WrapperType, typename StorageType>
	friend WrapperType As(GCSetBase inst) {
		auto stor = std::dynamic_pointer_cast<StorageType>(inst.storage);
		if (stor == nullptr) return WrapperType(nullptr);
		return WrapperType(stor); 
	}

	protected: List<Boolean>& _inUse() const;
	protected: void set__inUse(List<Boolean> _v) const;
	protected: List<Boolean>& _marked() const;
	protected: void set__marked(List<Boolean> _v) const;
	protected: List<Int32>& _free() const;
	protected: void set__free(List<Int32> _v) const;
	protected: Int32 _liveCount() const;
	protected: void set__liveCount(Int32 _v) const;
	protected: Int64 _markedBytes() const;
	protected: void set__markedBytes(Int64 _v) const;
	protected: Int64 CallMarkChildren(Int32 idx) const;
	protected: void CallOnSweep(Int32 idx) const;
	protected: void AppendItem() const;
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const;
	private: Int32 TrimCapacityMinSlots() const;

	// Slots currently in use.  Maintained incrementally rather than counted on
	// demand: LiveCount() is called on every MaybeCollect tick, and scanning
	// _inUse there would be O(slots ever allocated) once per frame.  _inUse is
	// written in exactly three places, all in this class (both AllocItem
	// branches, and Sweep), so the tally cannot drift.

	// Estimated bytes of the items marked since the last PrepareForGC (see
	// GCManager's byte accounting).  Mark adds each item's size as it marks it,
	// so a caller can measure what one set of roots reaches by reading this
	// before and after marking them.  For the InternedStrings set, which only a
	// full collection prepares and marks, it keeps its value in between.

	// Subclass calls item[idx].MarkChildren() and returns item[idx].EstimateSize().

	// Subclass calls item[idx].OnSweep().

	// Subclass appends a default-constructed item to its items list.

	// Subclass drops its items from newCount on, and releases their spare
	// capacity if trimCapacity.

	// Sweep releases spare capacity only when at least this many slots came off
	// the end, so small tables are not reallocated over a handful of slots.

	// ── Allocation ───────────────────────────────────────────────────────────

	public: inline Int32 AllocItem() const;

	// ── IGCSet implementation ─────────────────────────────────────────────────

	public: inline void PrepareForGC() const;

	public: inline void Mark(Int32 idx) const;

	public: inline Int64 MarkedBytes() const;

	// Free every in-use slot that is not marked, then give
	// back the free slots at the end of the table.
	// Slots cannot be moved -- every Value that refers to one bakes in its
	// index -- so only the tail can be trimmed.  To keep the tail trimmable, the
	// free list is rebuilt so that AllocItem hands out the lowest free index
	// first; live objects then settle toward the front of the table instead of
	// staying scattered up to its high-water mark.  The rebuild is one more
	// pass over a table that Sweep is already walking.
	public: inline void Sweep() const;

	// True if slot idx is currently in use and will survive the next Sweep
	// (it was marked this cycle).
	public: inline Boolean IsLiveSlot(Int32 idx) const;

	public: inline Int32 LiveCount() const;

	// Length of the slot table, live or free.  Sweep trims free slots off the
	// end, so this is the high-water mark only since the last collection.
	public: inline Int32 SlotCount() const;
}; // end of struct GCSetBase

template<typename WrapperType, typename StorageType> WrapperType As(GCSetBase inst);

class GCSetBaseStorage : public std::enable_shared_from_this<GCSetBaseStorage> {
	friend struct GCSetBase;
	public: virtual ~GCSetBaseStorage() {}
	protected: List<Boolean> _inUse = List<Boolean>::New();
	protected: List<Boolean> _marked = List<Boolean>::New();
	protected: List<Int32> _free = List<Int32>::New();
	protected: Int32 _liveCount = 0;
	protected: Int64 _markedBytes = 0;
	protected: virtual Int64 CallMarkChildren(Int32 idx) = 0;
	protected: virtual void CallOnSweep(Int32 idx) = 0;
	protected: virtual void AppendItem() = 0;
	protected: virtual void TruncateItems(Int32 newCount, Boolean trimCapacity) = 0;
	private: static const Int32 TrimCapacityMinSlots;

	// Slots currently in use.  Maintained incrementally rather than counted on
	// demand: LiveCount() is called on every MaybeCollect tick, and scanning
	// _inUse there would be O(slots ever allocated) once per frame.  _inUse is
	// written in exactly three places, all in this class (both AllocItem
	// branches, and Sweep), so the tally cannot drift.

	// Estimated bytes of the items marked since the last PrepareForGC (see
	// GCManager's byte accounting).  Mark adds each item's size as it marks it,
	// so a caller can measure what one set of roots reaches by reading this
	// before and after marking them.  For the InternedStrings set, which only a
	// full collection prepares and marks, it keeps its value in between.

	// Subclass calls item[idx].MarkChildren() and returns item[idx].EstimateSize().

	// Subclass calls item[idx].OnSweep().

	// Subclass appends a default-constructed item to its items list.

	// Subclass drops its items from newCount on, and releases their spare
	// capacity if trimCapacity.

	// Sweep releases spare capacity only when at least this many slots came off
	// the end, so small tables are not reallocated over a handful of slots.

	// ── Allocation ───────────────────────────────────────────────────────────

	public: Int32 AllocItem();

	// ── IGCSet implementation ─────────────────────────────────────────────────

	public: void PrepareForGC();

	public: void Mark(Int32 idx);

	public: Int64 MarkedBytes();

	// Free every in-use slot that is not marked, then give
	// back the free slots at the end of the table.
	// Slots cannot be moved -- every Value that refers to one bakes in its
	// index -- so only the tail can be trimmed.  To keep the tail trimmable, the
	// free list is rebuilt so that AllocItem hands out the lowest free index
	// first; live objects then settle toward the front of the table instead of
	// staying scattered up to its high-water mark.  The rebuild is one more
	// pass over a table that Sweep is already walking.
	public: void Sweep();

	// True if slot idx is currently in use and will survive the next Sweep
	// (it was marked this cycle).
	public: Boolean IsLiveSlot(Int32 idx);

	public: Int32 LiveCount();

	// Length of the slot table, live or free.  Sweep trims free slots off the
	// end, so this is the high-water mark only since the last collection.
	public: Int32 SlotCount();
}; // end of class GCSetBaseStorage

class GCStringSetStorage : public GCSetBaseStorage {
	friend struct GCStringSet;
	private: List<GCString> _items;

	public: GCStringSetStorage(Int32 initialCapacity = 64);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCString Get(Int32 idx);

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct.  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new string -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: GCString& GetRef(Int32 idx);

	public: void SetData(Int32 idx, String s);

}; // end of class GCStringSetStorage

class GCListSetStorage : public GCSetBaseStorage {
	friend struct GCListSet;
	private: List<GCList> _items;

	public: GCListSetStorage(Int32 initialCapacity = 64);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCList Get(Int32 idx);

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new list -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: GCList& GetRef(Int32 idx);

	public: void Init(Int32 idx, Int32 capacity);

	public: void SetFrozen(Int32 idx, Boolean frozen);

	// Write back a (possibly mutated/materialized) GCList value.  Mutating
	// operations must call this so a materialized list's new Items reference and
	// cleared Computed flag are not lost to struct-copy semantics.
	public: void Set(Int32 idx, GCList item);
}; // end of class GCListSetStorage

class GCMapSetStorage : public GCSetBaseStorage {
	friend struct GCMapSet;
	private: List<GCMap> _items;

	public: GCMapSetStorage(Int32 initialCapacity = 64);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCMap Get(Int32 idx);

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new map -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: GCMap& GetRef(Int32 idx);

	public: void Init(Int32 idx, Int32 capacity);

	// Remove a key, writing the struct back afterwards: GCMap.Remove may build
	// the map's position index on its first removal, and that assignment would
	// otherwise land in the copy Get() returned.
	public: Boolean Remove(Int32 idx, Value key);

	// Initialize a slot as the `globals` map view; see GCManager.NewGlobalsMap.
	public: void InitAsGlobals(Int32 idx, Globals g);

	public: void SetFrozen(Int32 idx, Boolean frozen);

	public: void SetSetterStatus(Int32 idx, Int32 status);

	public: void SetVmb(Int32 idx, VarMapBacking vmb);

	// Attach an existing dictionary as this slot's contents, sharing its
	// storage rather than copying entries (Dictionary assignment shares the
	// underlying table).  Leaves Frozen and _vmb untouched, so this is meant
	// for a freshly allocated slot.  See GCManager.NewMapFromDict.
	public: void SetItems(Int32 idx, Dictionary<Value, Value> items);
}; // end of class GCMapSetStorage

class GCErrorSetStorage : public GCSetBaseStorage {
	friend struct GCErrorSet;
	private: List<GCError> _items;

	public: GCErrorSetStorage(Int32 initialCapacity = 64);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCError Get(Int32 idx);

	public: void SetFields(Int32 idx, Value message, Value inner, Value stack, Value isa);
}; // end of class GCErrorSetStorage

class GCHandleSetStorage : public GCSetBaseStorage {
	friend struct GCHandleSet;
	private: List<GCHandle> _items;

	public: GCHandleSetStorage(Int32 initialCapacity = 16);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCHandle Get(Int32 idx);

	public: void SetFields(Int32 idx, object userData, HandleFinalizer callback, Int64 bytes);

	public: void SetBytes(Int32 idx, Int64 bytes);
}; // end of class GCHandleSetStorage

class GCFuncRefSetStorage : public GCSetBaseStorage {
	friend struct GCFuncRefSet;
	private: List<GCFunction> _items;

	public: GCFuncRefSetStorage(Int32 initialCapacity = 64);

	protected: Int64 CallMarkChildren(Int32 idx);
	protected: void CallOnSweep(Int32 idx);
	protected: void AppendItem();
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity);

	public: GCFunction Get(Int32 idx);

	public: void SetFields(Int32 idx, FuncDef func, Value outerVars);
}; // end of class GCFuncRefSetStorage

// ── GCStringSet ───────────────────────────────────────────────────────────────

struct GCStringSet : public GCSetBase {
	friend class GCStringSetStorage;
	GCStringSet(std::shared_ptr<GCStringSetStorage> stor);
	GCStringSet() : GCSetBase() {}
	GCStringSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCStringSetStorage* get() const;

	private: List<GCString>& _items() const;
	private: void set__items(List<GCString> _v) const;

	public: static GCStringSet New(Int32 initialCapacity = 64) {
		return GCStringSet(std::make_shared<GCStringSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCString Get(Int32 idx) const;

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct.  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new string -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: inline GCString& GetRef(Int32 idx) const;

	public: inline void SetData(Int32 idx, String s) const;
}; // end of struct GCStringSet

// ── GCListSet ─────────────────────────────────────────────────────────────────

struct GCListSet : public GCSetBase {
	friend class GCListSetStorage;
	GCListSet(std::shared_ptr<GCListSetStorage> stor);
	GCListSet() : GCSetBase() {}
	GCListSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCListSetStorage* get() const;

	private: List<GCList>& _items() const;
	private: void set__items(List<GCList> _v) const;

	public: static GCListSet New(Int32 initialCapacity = 64) {
		return GCListSet(std::make_shared<GCListSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCList Get(Int32 idx) const;

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new list -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: inline GCList& GetRef(Int32 idx) const;

	public: inline void Init(Int32 idx, Int32 capacity) const;

	public: inline void SetFrozen(Int32 idx, Boolean frozen) const;

	// Write back a (possibly mutated/materialized) GCList value.  Mutating
	// operations must call this so a materialized list's new Items reference and
	// cleared Computed flag are not lost to struct-copy semantics.
	public: inline void Set(Int32 idx, GCList item) const;
}; // end of struct GCListSet

// ── GCMapSet ──────────────────────────────────────────────────────────────────

struct GCMapSet : public GCSetBase {
	friend class GCMapSetStorage;
	GCMapSet(std::shared_ptr<GCMapSetStorage> stor);
	GCMapSet() : GCSetBase() {}
	GCMapSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCMapSetStorage* get() const;

	private: List<GCMap>& _items() const;
	private: void set__items(List<GCMap> _v) const;

	public: static GCMapSet New(Int32 initialCapacity = 64) {
		return GCMapSet(std::make_shared<GCMapSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCMap Get(Int32 idx) const;

	// Return a reference to the item at idx, to read it in place rather than
	// copying the struct (which in C++ copies, and refcounts, each of its
	// class-typed fields).  The reference is invalidated by anything that may
	// grow this set -- that is, by creating any new map -- so use it only
	// on a path that allocates nothing, and never keep it past that.
	public: inline GCMap& GetRef(Int32 idx) const;

	public: inline void Init(Int32 idx, Int32 capacity) const;

	// Remove a key, writing the struct back afterwards: GCMap.Remove may build
	// the map's position index on its first removal, and that assignment would
	// otherwise land in the copy Get() returned.
	public: inline Boolean Remove(Int32 idx, Value key) const;

	// Initialize a slot as the `globals` map view; see GCManager.NewGlobalsMap.
	public: inline void InitAsGlobals(Int32 idx, Globals g) const;

	public: inline void SetFrozen(Int32 idx, Boolean frozen) const;

	public: inline void SetSetterStatus(Int32 idx, Int32 status) const;

	public: inline void SetVmb(Int32 idx, VarMapBacking vmb) const;

	// Attach an existing dictionary as this slot's contents, sharing its
	// storage rather than copying entries (Dictionary assignment shares the
	// underlying table).  Leaves Frozen and _vmb untouched, so this is meant
	// for a freshly allocated slot.  See GCManager.NewMapFromDict.
	public: inline void SetItems(Int32 idx, Dictionary<Value, Value> items) const;
}; // end of struct GCMapSet

// ── GCErrorSet ────────────────────────────────────────────────────────────────

struct GCErrorSet : public GCSetBase {
	friend class GCErrorSetStorage;
	GCErrorSet(std::shared_ptr<GCErrorSetStorage> stor);
	GCErrorSet() : GCSetBase() {}
	GCErrorSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCErrorSetStorage* get() const;

	private: List<GCError>& _items() const;
	private: void set__items(List<GCError> _v) const;

	public: static GCErrorSet New(Int32 initialCapacity = 64) {
		return GCErrorSet(std::make_shared<GCErrorSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCError Get(Int32 idx) const;

	public: inline void SetFields(Int32 idx, Value message, Value inner, Value stack, Value isa) const;
}; // end of struct GCErrorSet

// ── GCHandleSet ───────────────────────────────────────────────────────────────

struct GCHandleSet : public GCSetBase {
	friend class GCHandleSetStorage;
	GCHandleSet(std::shared_ptr<GCHandleSetStorage> stor);
	GCHandleSet() : GCSetBase() {}
	GCHandleSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCHandleSetStorage* get() const;

	private: List<GCHandle>& _items() const;
	private: void set__items(List<GCHandle> _v) const;

	public: static GCHandleSet New(Int32 initialCapacity = 16) {
		return GCHandleSet(std::make_shared<GCHandleSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCHandle Get(Int32 idx) const;

	public: inline void SetFields(Int32 idx, object userData, HandleFinalizer callback, Int64 bytes) const;

	public: inline void SetBytes(Int32 idx, Int64 bytes) const;
}; // end of struct GCHandleSet

// ── GCFuncRefSet ──────────────────────────────────────────────────────────────

struct GCFuncRefSet : public GCSetBase {
	friend class GCFuncRefSetStorage;
	GCFuncRefSet(std::shared_ptr<GCFuncRefSetStorage> stor);
	GCFuncRefSet() : GCSetBase() {}
	GCFuncRefSet(std::nullptr_t) : GCSetBase(nullptr) {}
	private: GCFuncRefSetStorage* get() const;

	private: List<GCFunction>& _items() const;
	private: void set__items(List<GCFunction> _v) const;

	public: static GCFuncRefSet New(Int32 initialCapacity = 64) {
		return GCFuncRefSet(std::make_shared<GCFuncRefSetStorage>(initialCapacity));
	}

	protected: Int64 CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
	protected: void CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
	protected: void AppendItem() const { return get()->AppendItem(); }
	protected: void TruncateItems(Int32 newCount, Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }

	public: inline GCFunction Get(Int32 idx) const;

	public: inline void SetFields(Int32 idx, FuncDef func, Value outerVars) const;
}; // end of struct GCFuncRefSet

// INLINE METHODS

inline GCSetBaseStorage* GCSetBase::get() const { return static_cast<GCSetBaseStorage*>(storage.get()); }
inline List<Boolean>& GCSetBase::_inUse() const { return get()->_inUse; }
inline void GCSetBase::set__inUse(List<Boolean> _v) const { get()->_inUse = _v; }
inline List<Boolean>& GCSetBase::_marked() const { return get()->_marked; }
inline void GCSetBase::set__marked(List<Boolean> _v) const { get()->_marked = _v; }
inline List<Int32>& GCSetBase::_free() const { return get()->_free; }
inline void GCSetBase::set__free(List<Int32> _v) const { get()->_free = _v; }
inline Int32 GCSetBase::_liveCount() const { return get()->_liveCount; }
inline void GCSetBase::set__liveCount(Int32 _v) const { get()->_liveCount = _v; }
inline Int64 GCSetBase::_markedBytes() const { return get()->_markedBytes; }
inline void GCSetBase::set__markedBytes(Int64 _v) const { get()->_markedBytes = _v; }
inline Int64 GCSetBase::CallMarkChildren(Int32 idx) const { return get()->CallMarkChildren(idx); }
inline void GCSetBase::CallOnSweep(Int32 idx) const { return get()->CallOnSweep(idx); }
inline void GCSetBase::AppendItem() const { return get()->AppendItem(); }
inline void GCSetBase::TruncateItems(Int32 newCount,Boolean trimCapacity) const { return get()->TruncateItems(newCount, trimCapacity); }
inline Int32 GCSetBase::TrimCapacityMinSlots() const { return get()->TrimCapacityMinSlots; }
inline Int32 GCSetBase::AllocItem() const { return get()->AllocItem(); }
inline void GCSetBase::PrepareForGC() const { return get()->PrepareForGC(); }
inline void GCSetBase::Mark(Int32 idx) const { return get()->Mark(idx); }
inline Int64 GCSetBase::MarkedBytes() const { return get()->MarkedBytes(); }
inline void GCSetBase::Sweep() const { return get()->Sweep(); }
inline Boolean GCSetBase::IsLiveSlot(Int32 idx) const { return get()->IsLiveSlot(idx); }
inline Int32 GCSetBase::LiveCount() const { return get()->LiveCount(); }
inline Int32 GCSetBase::SlotCount() const { return get()->SlotCount(); }

inline GCStringSet::GCStringSet(std::shared_ptr<GCStringSetStorage> stor) : GCSetBase(stor) {}
inline GCStringSetStorage* GCStringSet::get() const { return static_cast<GCStringSetStorage*>(storage.get()); }
inline List<GCString>& GCStringSet::_items() const { return get()->_items; }
inline void GCStringSet::set__items(List<GCString> _v) const { get()->_items = _v; }
inline GCString GCStringSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCString GCStringSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline GCString& GCStringSet::GetRef(Int32 idx) const { return get()->GetRef(idx); }
inline GCString& GCStringSetStorage::GetRef(Int32 idx) {
	return _items[idx];
}
inline void GCStringSet::SetData(Int32 idx,String s) const { return get()->SetData(idx, s); }
inline void GCStringSetStorage::SetData(Int32 idx,String s) {
	GCString item = _items[idx];
	item.Data = s;
	_items[idx] = item;
}

inline GCListSet::GCListSet(std::shared_ptr<GCListSetStorage> stor) : GCSetBase(stor) {}
inline GCListSetStorage* GCListSet::get() const { return static_cast<GCListSetStorage*>(storage.get()); }
inline List<GCList>& GCListSet::_items() const { return get()->_items; }
inline void GCListSet::set__items(List<GCList> _v) const { get()->_items = _v; }
inline GCList GCListSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCList GCListSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline GCList& GCListSet::GetRef(Int32 idx) const { return get()->GetRef(idx); }
inline GCList& GCListSetStorage::GetRef(Int32 idx) {
	return _items[idx];
}
inline void GCListSet::Init(Int32 idx,Int32 capacity) const { return get()->Init(idx, capacity); }
inline void GCListSet::SetFrozen(Int32 idx,Boolean frozen) const { return get()->SetFrozen(idx, frozen); }
inline void GCListSetStorage::SetFrozen(Int32 idx,Boolean frozen) {
	GCList item = _items[idx];
	item.Frozen = frozen;
	_items[idx] = item;
}
inline void GCListSet::Set(Int32 idx,GCList item) const { return get()->Set(idx, item); }
inline void GCListSetStorage::Set(Int32 idx,GCList item) {
	_items[idx] = item;
}

inline GCMapSet::GCMapSet(std::shared_ptr<GCMapSetStorage> stor) : GCSetBase(stor) {}
inline GCMapSetStorage* GCMapSet::get() const { return static_cast<GCMapSetStorage*>(storage.get()); }
inline List<GCMap>& GCMapSet::_items() const { return get()->_items; }
inline void GCMapSet::set__items(List<GCMap> _v) const { get()->_items = _v; }
inline GCMap GCMapSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCMap GCMapSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline GCMap& GCMapSet::GetRef(Int32 idx) const { return get()->GetRef(idx); }
inline GCMap& GCMapSetStorage::GetRef(Int32 idx) {
	return _items[idx];
}
inline void GCMapSet::Init(Int32 idx,Int32 capacity) const { return get()->Init(idx, capacity); }
inline Boolean GCMapSet::Remove(Int32 idx,Value key) const { return get()->Remove(idx, key); }
inline void GCMapSet::InitAsGlobals(Int32 idx,Globals g) const { return get()->InitAsGlobals(idx, g); }
inline void GCMapSet::SetFrozen(Int32 idx,Boolean frozen) const { return get()->SetFrozen(idx, frozen); }
inline void GCMapSetStorage::SetFrozen(Int32 idx,Boolean frozen) {
	GCMap item = _items[idx];
	item.Frozen = frozen;
	_items[idx] = item;
}
inline void GCMapSet::SetSetterStatus(Int32 idx,Int32 status) const { return get()->SetSetterStatus(idx, status); }
inline void GCMapSetStorage::SetSetterStatus(Int32 idx,Int32 status) {
	GCMap item = _items[idx];
	item._setterStatus = status;
	_items[idx] = item;
}
inline void GCMapSet::SetVmb(Int32 idx,VarMapBacking vmb) const { return get()->SetVmb(idx, vmb); }
inline void GCMapSetStorage::SetVmb(Int32 idx,VarMapBacking vmb) {
	GCMap item = _items[idx];
	item._vmb = vmb;
	_items[idx] = item;
}
inline void GCMapSet::SetItems(Int32 idx,Dictionary<Value, Value> items) const { return get()->SetItems(idx, items); }
inline void GCMapSetStorage::SetItems(Int32 idx,Dictionary<Value, Value> items) {
	GCMap item = _items[idx];
	item.Items = items;
	// Seed the iteration order from what the dictionary already holds.  The
	// host owns that dictionary and may add to it afterwards, which GCMap
	// cannot see; GCMap.EnsureOrder notices the drift and rebuilds.
	item.SeedOrder();
	_items[idx] = item;
}

inline GCErrorSet::GCErrorSet(std::shared_ptr<GCErrorSetStorage> stor) : GCSetBase(stor) {}
inline GCErrorSetStorage* GCErrorSet::get() const { return static_cast<GCErrorSetStorage*>(storage.get()); }
inline List<GCError>& GCErrorSet::_items() const { return get()->_items; }
inline void GCErrorSet::set__items(List<GCError> _v) const { get()->_items = _v; }
inline GCError GCErrorSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCError GCErrorSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline void GCErrorSet::SetFields(Int32 idx,Value message,Value inner,Value stack,Value isa) const { return get()->SetFields(idx, message, inner, stack, isa); }
inline void GCErrorSetStorage::SetFields(Int32 idx,Value message,Value inner,Value stack,Value isa) {
	GCError item = _items[idx];
	item.Message = message;
	item.Inner   = inner;
	item.Stack   = stack;
	item.Isa     = isa;
	_items[idx] = item;
}

inline GCHandleSet::GCHandleSet(std::shared_ptr<GCHandleSetStorage> stor) : GCSetBase(stor) {}
inline GCHandleSetStorage* GCHandleSet::get() const { return static_cast<GCHandleSetStorage*>(storage.get()); }
inline List<GCHandle>& GCHandleSet::_items() const { return get()->_items; }
inline void GCHandleSet::set__items(List<GCHandle> _v) const { get()->_items = _v; }
inline GCHandle GCHandleSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCHandle GCHandleSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline void GCHandleSet::SetFields(Int32 idx,object userData,HandleFinalizer callback,Int64 bytes) const { return get()->SetFields(idx, userData, callback, bytes); }
inline void GCHandleSetStorage::SetFields(Int32 idx,object userData,HandleFinalizer callback,Int64 bytes) {
	GCHandle item = _items[idx];
	item.UserData = userData;
	item.Callback = callback;
	item.Bytes = bytes;
	_items[idx] = item;
}
inline void GCHandleSet::SetBytes(Int32 idx,Int64 bytes) const { return get()->SetBytes(idx, bytes); }
inline void GCHandleSetStorage::SetBytes(Int32 idx,Int64 bytes) {
	GCHandle item = _items[idx];
	item.Bytes = bytes;
	_items[idx] = item;
}

inline GCFuncRefSet::GCFuncRefSet(std::shared_ptr<GCFuncRefSetStorage> stor) : GCSetBase(stor) {}
inline GCFuncRefSetStorage* GCFuncRefSet::get() const { return static_cast<GCFuncRefSetStorage*>(storage.get()); }
inline List<GCFunction>& GCFuncRefSet::_items() const { return get()->_items; }
inline void GCFuncRefSet::set__items(List<GCFunction> _v) const { get()->_items = _v; }
inline GCFunction GCFuncRefSet::Get(Int32 idx) const { return get()->Get(idx); }
inline GCFunction GCFuncRefSetStorage::Get(Int32 idx) {
	return _items[idx];
}
inline void GCFuncRefSet::SetFields(Int32 idx,FuncDef func,Value outerVars) const { return get()->SetFields(idx, func, outerVars); }
inline void GCFuncRefSetStorage::SetFields(Int32 idx,FuncDef func,Value outerVars) {
	GCFunction item = _items[idx];
	item.Func = func;
	item.OuterVars = outerVars;
	_items[idx] = item;
}

} // end of namespace MiniScript
