// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: IntrinsicSet.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// IntrinsicSet.cs
// A set of intrinsics, given to a VM to say which intrinsics it has.

#include "value.h"
#include "Intrinsic.g.h"

namespace MiniScript {

// DECLARATIONS

class IntrinsicSetStorage : public std::enable_shared_from_this<IntrinsicSetStorage> {
	friend struct IntrinsicSet;
	private: Dictionary<Value, Value> _table; // name -> funcref
	private: List<Intrinsic> _order; // in the order first added
	private: Boolean _frozen = Boolean(false);
	private: static IntrinsicSet _default;
	private: static Int32 _defaultVersion;

	// Make an empty set.
	public: IntrinsicSetStorage();

	// Make a set of every intrinsic registered so far (with Intrinsic.Create):
	// the core ones, plus any from ShellIntrinsics or the host.
	public: static IntrinsicSet All();

	// Make a set of just the core intrinsics (those of CoreIntrinsics): the
	// language's own, with no file, shell or host intrinsics.  Where the host
	// has replaced a core intrinsic, this has the replacement.
	public: static IntrinsicSet Core();

	// The set a VM has unless its host says otherwise: every registered
	// intrinsic, as of the VM's Reset.  Shared and frozen; Copy it to change it.
	public: static IntrinsicSet Default();

	// Make an unfrozen copy of this set.
	public: IntrinsicSet Copy();

	// Add an intrinsic, replacing any of the same name.  Returns false (and
	// does nothing) if the set is frozen, or the intrinsic has no name.
	public: Boolean Add(Intrinsic intr);

	// Add the registered intrinsic of the given name.  Returns false (and does
	// nothing) if there is none, or the set is frozen.
	public: Boolean Add(String name);

	// Remove the intrinsic of the given name.  Returns false (and does nothing)
	// if the set has none, or is frozen.
	public: Boolean Remove(String name);

	// Whether the set has an intrinsic of the given name.
	public: Boolean Contains(String name);

	public: Int32 Count();

	// The intrinsic at the given index, in the order added.
	public: Intrinsic GetByIndex(Int32 i);

	// Freeze the set, so it can no longer change.  (A VM does this when given it.)
	public: void Freeze();

	public: Boolean IsFrozen();

	// The name -> funcref table, for the VM's lookups.  Do not modify.
	public: Dictionary<Value, Value> Table();

	// Make a new, frozen `intrinsics` map of this set: name -> funcref, in
	// the order added.
	public: Value MakeMap();
}; // end of class IntrinsicSetStorage

// IntrinsicSet: the intrinsics a VM has -- the ones its code can reach by
// name, and that its `intrinsics` map lists.  By default, a VM has every
// registered intrinsic (IntrinsicSet.Default).  A host that runs different
// kinds of scripts with different privileges can instead give each VM its
// own set, with Interpreter.Intrinsics or VM.SetIntrinsics:
//     IntrinsicSet dataOnly = IntrinsicSet.Core();
//     dataOnly.Remove("wait");
//     dataOnly.Add(myLookupIntrinsic);   // e.g. from Intrinsic.CreateUnregistered
//     interp.Intrinsics = dataOnly;
// An intrinsic a VM doesn't have can't be reached by name at all, so there is
// no need for the intrinsic itself to check whether it's allowed.  (Methods
// on the built-in types, such as "abc".upper, belong to the type maps, not to
// the set.)
// Make a set once and share it among any number of VMs: a VM does not copy
// it, so giving one to a VM costs nothing.  Giving it to a VM also freezes it;
// after that, Add and Remove do nothing and return false.  To change a frozen
// set, Copy it.
struct IntrinsicSet {
	friend class IntrinsicSetStorage;
	protected: std::shared_ptr<IntrinsicSetStorage> storage;
  public:
	IntrinsicSet(std::shared_ptr<IntrinsicSetStorage> stor) : storage(stor) {}
	IntrinsicSet() : storage(nullptr) {}
	IntrinsicSet(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const IntrinsicSet& inst) { return inst.storage == nullptr; }
	private: IntrinsicSetStorage* get() const;

	private: Dictionary<Value, Value>& _table() const; // name -> funcref
	private: void set__table(Dictionary<Value, Value> _v) const; // name -> funcref
	private: List<Intrinsic>& _order() const; // in the order first added
	private: void set__order(List<Intrinsic> _v) const; // in the order first added
	private: Boolean _frozen() const;
	private: void set__frozen(Boolean _v) const;
	private: IntrinsicSet& _default() const;
	private: void set__default(IntrinsicSet _v) const;
	private: Int32 _defaultVersion() const;
	private: void set__defaultVersion(Int32 _v) const;

	// Make an empty set.
	public: static IntrinsicSet New() {
		return IntrinsicSet(std::make_shared<IntrinsicSetStorage>());
	}

	// Make a set of every intrinsic registered so far (with Intrinsic.Create):
	// the core ones, plus any from ShellIntrinsics or the host.
	public: static IntrinsicSet All() { return IntrinsicSetStorage::All(); }

	// Make a set of just the core intrinsics (those of CoreIntrinsics): the
	// language's own, with no file, shell or host intrinsics.  Where the host
	// has replaced a core intrinsic, this has the replacement.
	public: static IntrinsicSet Core() { return IntrinsicSetStorage::Core(); }

	// The set a VM has unless its host says otherwise: every registered
	// intrinsic, as of the VM's Reset.  Shared and frozen; Copy it to change it.
	public: static IntrinsicSet Default() { return IntrinsicSetStorage::Default(); }

	// Make an unfrozen copy of this set.
	public: inline IntrinsicSet Copy() const;

	// Add an intrinsic, replacing any of the same name.  Returns false (and
	// does nothing) if the set is frozen, or the intrinsic has no name.
	public: inline Boolean Add(Intrinsic intr) const;

	// Add the registered intrinsic of the given name.  Returns false (and does
	// nothing) if there is none, or the set is frozen.
	public: inline Boolean Add(String name) const;

	// Remove the intrinsic of the given name.  Returns false (and does nothing)
	// if the set has none, or is frozen.
	public: inline Boolean Remove(String name) const;

	// Whether the set has an intrinsic of the given name.
	public: inline Boolean Contains(String name) const;

	public: inline Int32 Count() const;

	// The intrinsic at the given index, in the order added.
	public: inline Intrinsic GetByIndex(Int32 i) const;

	// Freeze the set, so it can no longer change.  (A VM does this when given it.)
	public: inline void Freeze() const;

	public: inline Boolean IsFrozen() const;

	// The name -> funcref table, for the VM's lookups.  Do not modify.
	public: inline Dictionary<Value, Value> Table() const;

	// Make a new, frozen `intrinsics` map of this set: name -> funcref, in
	// the order added.
	public: inline Value MakeMap() const;
}; // end of struct IntrinsicSet

// INLINE METHODS

inline IntrinsicSetStorage* IntrinsicSet::get() const { return static_cast<IntrinsicSetStorage*>(storage.get()); }
inline Dictionary<Value, Value>& IntrinsicSet::_table() const { return get()->_table; } // name -> funcref
inline void IntrinsicSet::set__table(Dictionary<Value, Value> _v) const { get()->_table = _v; } // name -> funcref
inline List<Intrinsic>& IntrinsicSet::_order() const { return get()->_order; } // in the order first added
inline void IntrinsicSet::set__order(List<Intrinsic> _v) const { get()->_order = _v; } // in the order first added
inline Boolean IntrinsicSet::_frozen() const { return get()->_frozen; }
inline void IntrinsicSet::set__frozen(Boolean _v) const { get()->_frozen = _v; }
inline IntrinsicSet& IntrinsicSet::_default() const { return get()->_default; }
inline void IntrinsicSet::set__default(IntrinsicSet _v) const { get()->_default = _v; }
inline Int32 IntrinsicSet::_defaultVersion() const { return get()->_defaultVersion; }
inline void IntrinsicSet::set__defaultVersion(Int32 _v) const { get()->_defaultVersion = _v; }
inline IntrinsicSet IntrinsicSet::Copy() const { return get()->Copy(); }
inline Boolean IntrinsicSet::Add(Intrinsic intr) const { return get()->Add(intr); }
inline Boolean IntrinsicSet::Add(String name) const { return get()->Add(name); }
inline Boolean IntrinsicSet::Remove(String name) const { return get()->Remove(name); }
inline Boolean IntrinsicSet::Contains(String name) const { return get()->Contains(name); }
inline Int32 IntrinsicSet::Count() const { return get()->Count(); }
inline Intrinsic IntrinsicSet::GetByIndex(Int32 i) const { return get()->GetByIndex(i); }
inline void IntrinsicSet::Freeze() const { return get()->Freeze(); }
inline Boolean IntrinsicSet::IsFrozen() const { return get()->IsFrozen(); }
inline Dictionary<Value, Value> IntrinsicSet::Table() const { return get()->Table(); }
inline Value IntrinsicSet::MakeMap() const { return get()->MakeMap(); }

} // end of namespace MiniScript
