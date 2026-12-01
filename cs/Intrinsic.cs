// Intrinsic.cs - The Intrinsic class: a built-in function registered as a callable FuncRef.
// Each intrinsic is defined with a builder-style API:
//   f = Intrinsic.Create("name");
//   f.AddParam("paramName", defaultValue);
//   f.AddParam("other", defaultValue, true);   // this one accepts an error argument
//   f.AffectsState = true;                      // if it changes state or returns nothing
//   f.Code = (Context ctx, IntrinsicResult partialResult) => { ... };
// An error argument to any parameter not declared to accept one never reaches
// Code: the call evaluates to that error, or terminates if AffectsState.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "FuncDef.g.h"
// CPP: #include "CoreIntrinsics.g.h"

namespace MiniScript {

public class Intrinsic {
	public String Name;

	public NativeCallbackDelegate Code;

	private List<String> _paramNames;
	private List<Value> _paramDefaults;
	private UInt32 _acceptsErrorMask = 0;

	// Set for an intrinsic that changes state (or returns nothing), so that an
	// error argument it did not ask for terminates rather than being returned.
	public Boolean AffectsState = false;
	private String _note = "";  // brief documentation, shown by `info`
	private FuncDef _funcDef = null;
	private Value _funcRef = Value.Null;
	private Value _nameValue = Value.Null;  // Name as a Value, for the VM's lookup table

	private static List<Intrinsic> _all = new List<Intrinsic>();
	private static List<Intrinsic> _unregistered = new List<Intrinsic>();
	private static Dictionary<String, Intrinsic> _byName = new Dictionary<String, Intrinsic>();
	private static Boolean _initialized = false;
	private static Boolean _creatingCore = false;  // true while CoreIntrinsics.Init runs
	private static Int32 _version = 0;  // bumped whenever an intrinsic is registered
	private Boolean _isCore = false;
	private static Boolean _markCallbackRegistered = false;

	// Short-name registry: maps known Values (e.g. type maps) to display names.
	private static List<Value> _shortNameKeys = new List<Value>();
	private static List<String> _shortNameVals = new List<String>();

	// Mark the Values this class owns.  Parameter defaults are created when an
	// intrinsic is *defined*, which is long before the first VM exists; without
	// this they are unreachable until EnsureBuilt copies them into a FuncDef and
	// roots the funcref, and any collection in that window frees them out from
	// under us.  Registered on first use (see EnsureMarkCallback).
	public static void MarkRoots(object user_data) {
		for (Int32 i = 0; i < _all.Count; i++) {
			List<Value> defaults = _all[i]._paramDefaults;
			for (Int32 j = 0; j < defaults.Count; j++) GCManager.Mark(defaults[j]);
		}
		for (Int32 i = 0; i < _unregistered.Count; i++) {
			List<Value> defaults = _unregistered[i]._paramDefaults;
			for (Int32 j = 0; j < defaults.Count; j++) GCManager.Mark(defaults[j]);
		}
		for (Int32 i = 0; i < _shortNameKeys.Count; i++) GCManager.Mark(_shortNameKeys[i]);
	}

	private static void EnsureMarkCallback() {
		if (_markCallbackRegistered) return;
		_markCallbackRegistered = true;
		GCManager.RegisterMarkCallback(MarkRoots, null); // CPP: GCManager::RegisterMarkCallback(Intrinsic::MarkRoots, nullptr);
	}

	public static void AddShortName(Value v, String name) {
		EnsureMarkCallback();
		_shortNameKeys.Add(v);
		_shortNameVals.Add(name);
	}

	public static void ClearShortNames() {
		_shortNameKeys.Clear();
		_shortNameVals.Clear();
	}

	public static String GetShortName(Value v) {
		for (Int32 i = 0; i < _shortNameKeys.Count; i++) {
			if (_shortNameKeys[i].RefEquals(v)) return _shortNameVals[i];
		}
		return null;
	}

	public Intrinsic() {}

	// Register the core intrinsics, if that hasn't been done yet.
	public static void EnsureInitialized() {
		if (_initialized) return;
		_initialized = true;
		_creatingCore = true;
		CoreIntrinsics.Init();
		_creatingCore = false;
	}

	// Return the number of intrinsics (initializing them if needed).
	public static Int32 Count() {
		EnsureInitialized();
		return _all.Count;
	}

	// A number that changes whenever an intrinsic is registered (so that
	// IntrinsicSet.Default knows when to rebuild).
	public static Int32 Version() {
		return _version;
	}

	// Create an intrinsic and register it: every VM has it, unless its host
	// gives the VM an IntrinsicSet without it.  Creating one with the name of
	// an existing intrinsic replaces that one, in VMs reset from now on.
	public static Intrinsic Create(String name) {
		Intrinsic result = NewIntrinsic(name);
		result._isCore = _creatingCore;
		_all.Add(result);
		_byName[name] = result;
		_version++;
		return result;
	}

	// Create an intrinsic without registering it: no VM has it unless its host
	// adds it to an IntrinsicSet (IntrinsicSet.Add(Intrinsic)).  Use this for
	// an intrinsic only some VMs should have, or a different version of a
	// registered one for some VMs.  Like every intrinsic, it lives for the
	// rest of the process, so create it once, not per VM.
	public static Intrinsic CreateUnregistered(String name) {
		Intrinsic result = NewIntrinsic(name);
		_unregistered.Add(result);
		return result;
	}

	private static Intrinsic NewIntrinsic(String name) {
		EnsureMarkCallback();
		Intrinsic result = new Intrinsic();
		result.Name = name;
		result._paramNames = new List<String>();
		result._paramDefaults = new List<Value>();
		return result;
	}

	// True if this intrinsic was registered by CoreIntrinsics (rather than
	// by ShellIntrinsics or the host).
	public Boolean IsCore() {
		return _isCore;
	}

	public void AddParam(String name) {
		_paramNames.Add(name);
		_paramDefaults.Add(Value.Null);
	}

	public void AddParam(String name, Value defaultValue) {
		// One default Value is shared by every call, so a list or map default
		// must be frozen, just as script-defined defaults are.
		defaultValue.Freeze();
		_paramNames.Add(name);
		_paramDefaults.Add(defaultValue);
	}

	// Declare a parameter that accepts an error argument.  By default an error
	// never reaches an intrinsic (see FuncDef.AcceptsErrorMask).  Accept one only
	// where the intrinsic has a real use for it -- showing it, storing it, or
	// searching for it -- and never lets it vanish silently.
	public void AddParam(String name, Value defaultValue, Boolean acceptsError) {
		if (acceptsError && _paramNames.Count < 32) _acceptsErrorMask |= (1u << _paramNames.Count);
		AddParam(name, defaultValue);
	}

	// Set this intrinsic's note: brief documentation, which `info` reports
	// just as it reports a MiniScript function's leading string.  It may be
	// called at any point, before or after Code is set or the funcref is made.
	public void SetNote(String note) {
		_note = note;
		if (_funcDef != null) _funcDef.Note = note;
	}

	public String GetNote() {
		return _note;
	}

	// Set this intrinsic's note, and return its funcref -- handy where the
	// funcref is stored in a map, e.g.:
	//   module.MapSet("clamp", f.WithNote("Clamp x to the range [min, max]."));
	// Like GetFunc, call it only after Code and every AddParam are set.
	public Value WithNote(String note) {
		SetNote(note);
		return GetFunc();
	}

	public static Intrinsic GetByName(String name) {
		Intrinsic result;
		if (_byName.TryGetValue(name, out result)) return result;
		return null;
	}

	public static Intrinsic GetByIndex(Int32 i) {
		return _all[i];
	}

	// Build (once) this intrinsic's FuncDef and a stable funcref Value, plus
	// its name as a Value.  Both are added as permanent GC roots: intrinsics
	// live for the lifetime of the process and are shared across VMs and
	// resets, and the name is a key in every VM's intrinsics table (an
	// interned string would otherwise be swept by a full collection).
	private void EnsureBuilt() {
		if (_funcDef == null) {
			_funcDef = BuildFuncDef();
			_funcRef = Value.make_funcref(_funcDef, Value.Null);
			GCManager.AddRoot(_funcRef);
			_nameValue = Value.make_string(Name);
			GCManager.AddRoot(_nameValue);
		}
	}

	public Value GetFunc() {
		EnsureBuilt();
		return _funcRef;
	}

	// This intrinsic's name, as a (permanently rooted) Value.
	public Value NameValue() {
		EnsureBuilt();
		return _nameValue;
	}

	// Build a FuncDef from this intrinsic's definition.
	public FuncDef BuildFuncDef() {
		FuncDef def = new FuncDef();
		def.Name = Name;
		for (Int32 i = 0; i < _paramNames.Count; i++) {
			def.ParamNames.Add(Value.make_string(_paramNames[i]));
			def.ParamDefaults.Add(_paramDefaults[i]);
		}
		def.MaxRegs = (UInt16)(_paramNames.Count + 1); // r0 + params
		def.NativeCallback = Code;
		def.AcceptsErrorMask = _acceptsErrorMask;
		def.AffectsState = AffectsState;
		def.Note = _note;
		return def;
	}

	// (Which intrinsics a VM has is up to its IntrinsicSet; see IntrinsicSet.cs.
	// Note that a VM never rebuilds the built-in type maps: they are GC roots
	// (CoreIntrinsics.MarkRoots), built lazily, and a host may have added
	// methods to them during its own setup.  Each program's own type maps live
	// on its Globals; see Globals.ListType.)
}

}
