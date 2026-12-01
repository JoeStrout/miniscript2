// IntrinsicSet.cs
//
// A set of intrinsics, given to a VM to say which intrinsics it has.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "Intrinsic.g.h"

namespace MiniScript {

//
// IntrinsicSet: the intrinsics a VM has -- the ones its code can reach by
// name, and that its `intrinsics` map lists.  By default, a VM has every
// registered intrinsic (IntrinsicSet.Default).  A host that runs different
// kinds of scripts with different privileges can instead give each VM its
// own set, with Interpreter.Intrinsics or VM.SetIntrinsics:
//
//     IntrinsicSet dataOnly = IntrinsicSet.Core();
//     dataOnly.Remove("wait");
//     dataOnly.Add(myLookupIntrinsic);   // e.g. from Intrinsic.CreateUnregistered
//     interp.Intrinsics = dataOnly;
//
// An intrinsic a VM doesn't have can't be reached by name at all, so there is
// no need for the intrinsic itself to check whether it's allowed.  (Methods
// on the built-in types, such as "abc".upper, belong to the type maps, not to
// the set.)
//
// Make a set once and share it among any number of VMs: a VM does not copy
// it, so giving one to a VM costs nothing.  Giving it to a VM also freezes it;
// after that, Add and Remove do nothing and return false.  To change a frozen
// set, Copy it.
//
public class IntrinsicSet {
	private Dictionary<Value, Value> _table;  // name -> funcref
	private List<Intrinsic> _order;           // in the order first added
	private Boolean _frozen = false;

	private static IntrinsicSet _default = null;
	private static Int32 _defaultVersion = -1;

	// Make an empty set.
	public IntrinsicSet() {
		_table = new Dictionary<Value, Value>();
		_order = new List<Intrinsic>();
	}

	// Make a set of every intrinsic registered so far (with Intrinsic.Create):
	// the core ones, plus any from ShellIntrinsics or the host.
	public static IntrinsicSet All() {
		Intrinsic.EnsureInitialized();
		IntrinsicSet result = new IntrinsicSet();
		Int32 count = Intrinsic.Count();
		for (Int32 i = 0; i < count; i++) result.Add(Intrinsic.GetByIndex(i));
		return result;
	}

	// Make a set of just the core intrinsics (those of CoreIntrinsics): the
	// language's own, with no file, shell or host intrinsics.  Where the host
	// has replaced a core intrinsic, this has the replacement.
	public static IntrinsicSet Core() {
		Intrinsic.EnsureInitialized();
		IntrinsicSet result = new IntrinsicSet();
		Int32 count = Intrinsic.Count();
		for (Int32 i = 0; i < count; i++) {
			Intrinsic intr = Intrinsic.GetByIndex(i);
			if (intr.IsCore()) result.Add(Intrinsic.GetByName(intr.Name));
		}
		return result;
	}

	// The set a VM has unless its host says otherwise: every registered
	// intrinsic, as of the VM's Reset.  Shared and frozen; Copy it to change it.
	public static IntrinsicSet Default() {
		Intrinsic.EnsureInitialized();
		if (_default == null || _defaultVersion != Intrinsic.Version()) {
			_default = All();
			_default.Freeze();
			_defaultVersion = Intrinsic.Version();
		}
		return _default;
	}

	// Make an unfrozen copy of this set.
	public IntrinsicSet Copy() {
		IntrinsicSet result = new IntrinsicSet();
		for (Int32 i = 0; i < _order.Count; i++) result.Add(_order[i]);
		return result;
	}

	// Add an intrinsic, replacing any of the same name.  Returns false (and
	// does nothing) if the set is frozen, or the intrinsic has no name.
	public Boolean Add(Intrinsic intr) {
		if (_frozen || intr == null || intr.Name == null || intr.Name.Length == 0) return false;
		Value name = intr.NameValue();
		Value func = intr.GetFunc();
		if (_table.ContainsKey(name)) {
			for (Int32 i = 0; i < _order.Count; i++) {
				if (_order[i].Name == intr.Name) {
					_order[i] = intr;
					_table[name] = func;
					return true;
				}
			}
		}
		_order.Add(intr);
		_table[name] = func;
		return true;
	}

	// Add the registered intrinsic of the given name.  Returns false (and does
	// nothing) if there is none, or the set is frozen.
	public Boolean Add(String name) {
		Intrinsic.EnsureInitialized();
		Intrinsic intr = Intrinsic.GetByName(name);
		if (intr == null) return false;
		return Add(intr);
	}

	// Remove the intrinsic of the given name.  Returns false (and does nothing)
	// if the set has none, or is frozen.
	public Boolean Remove(String name) {
		if (_frozen) return false;
		for (Int32 i = 0; i < _order.Count; i++) {
			if (_order[i].Name == name) {
				_table.Remove(_order[i].NameValue());
				_order.RemoveAt(i);
				return true;
			}
		}
		return false;
	}

	// Whether the set has an intrinsic of the given name.
	public Boolean Contains(String name) {
		for (Int32 i = 0; i < _order.Count; i++) {
			if (_order[i].Name == name) return true;
		}
		return false;
	}

	public Int32 Count() {
		return _order.Count;
	}

	// The intrinsic at the given index, in the order added.
	public Intrinsic GetByIndex(Int32 i) {
		return _order[i];
	}

	// Freeze the set, so it can no longer change.  (A VM does this when given it.)
	public void Freeze() {
		_frozen = true;
	}

	public Boolean IsFrozen() {
		return _frozen;
	}

	// The name -> funcref table, for the VM's lookups.  Do not modify.
	public Dictionary<Value, Value> Table() {
		return _table;
	}

	// Make a new, frozen `intrinsics` map of this set: name -> funcref, in
	// the order added.
	public Value MakeMap() {
		Value map = Value.make_map(_order.Count);
		for (Int32 i = 0; i < _order.Count; i++) {
			Intrinsic intr = _order[i];
			map.MapSet(intr.NameValue(), intr.GetFunc());
		}
		map.Freeze();
		return map;
	}
}

}
