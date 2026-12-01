// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Intrinsic.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// Intrinsic.cs - The Intrinsic class: a built-in function registered as a callable FuncRef.
// Each intrinsic is defined with a builder-style API:
//   f = Intrinsic.Create("name");
//   f.AddParam("paramName", defaultValue);
//   f.AddParam("other", defaultValue, true);   // this one accepts an error argument
//   f.AffectsState = true;                      // if it changes state or returns nothing
//   f.Code = (Context ctx, IntrinsicResult partialResult) => { ... };
// An error argument to any parameter not declared to accept one never reaches
// Code: the call evaluates to that error, or terminates if AffectsState.

#include "value.h"
#include "FuncDef.g.h"

namespace MiniScript {

// DECLARATIONS

class IntrinsicStorage : public std::enable_shared_from_this<IntrinsicStorage> {
	friend struct Intrinsic;
	public: String Name;
	public: NativeCallbackDelegate Code;
	private: List<String> _paramNames;
	private: List<Value> _paramDefaults;
	private: UInt32 _acceptsErrorMask = 0;
	public: Boolean AffectsState = Boolean(false);
	private: String _note = ""; // brief documentation, shown by `info`
	private: FuncDef _funcDef = nullptr;
	private: Value _funcRef = Value::Null;
	private: Value _nameValue = Value::Null; // Name as a Value, for the VM's lookup table
	private: static List<Intrinsic> _all;
	private: static List<Intrinsic> _unregistered;
	private: static Dictionary<String, Intrinsic> _byName;
	private: static Boolean _initialized;
	private: static Boolean _creatingCore; // true while CoreIntrinsics.Init runs
	private: static Int32 _version; // bumped whenever an intrinsic is registered
	private: Boolean _isCore = Boolean(false);
	private: static Boolean _markCallbackRegistered;
	private: static List<Value> _shortNameKeys;
	private: static List<String> _shortNameVals;

	// Set for an intrinsic that changes state (or returns nothing), so that an
	// error argument it did not ask for terminates rather than being returned.

	// Short-name registry: maps known Values (e.g. type maps) to display names.

	// Mark the Values this class owns.  Parameter defaults are created when an
	// intrinsic is *defined*, which is long before the first VM exists; without
	// this they are unreachable until EnsureBuilt copies them into a FuncDef and
	// roots the funcref, and any collection in that window frees them out from
	// under us.  Registered on first use (see EnsureMarkCallback).
	public: static void MarkRoots(object user_data);

	private: static void EnsureMarkCallback();

	public: static void AddShortName(Value v, String name);

	public: static void ClearShortNames();

	public: static String GetShortName(Value v);
	public: IntrinsicStorage() {}

	// Register the core intrinsics, if that hasn't been done yet.
	public: static void EnsureInitialized();

	// Return the number of intrinsics (initializing them if needed).
	public: static Int32 Count();

	// A number that changes whenever an intrinsic is registered (so that
	// IntrinsicSet.Default knows when to rebuild).
	public: static Int32 Version();

	// Create an intrinsic and register it: every VM has it, unless its host
	// gives the VM an IntrinsicSet without it.  Creating one with the name of
	// an existing intrinsic replaces that one, in VMs reset from now on.
	public: static Intrinsic Create(String name);

	// Create an intrinsic without registering it: no VM has it unless its host
	// adds it to an IntrinsicSet (IntrinsicSet.Add(Intrinsic)).  Use this for
	// an intrinsic only some VMs should have, or a different version of a
	// registered one for some VMs.  Like every intrinsic, it lives for the
	// rest of the process, so create it once, not per VM.
	public: static Intrinsic CreateUnregistered(String name);

	private: static Intrinsic NewIntrinsic(String name);

	// True if this intrinsic was registered by CoreIntrinsics (rather than
	// by ShellIntrinsics or the host).
	public: Boolean IsCore();

	public: void AddParam(String name);

	public: void AddParam(String name, Value defaultValue);

	// Declare a parameter that accepts an error argument.  By default an error
	// never reaches an intrinsic (see FuncDef.AcceptsErrorMask).  Accept one only
	// where the intrinsic has a real use for it -- showing it, storing it, or
	// searching for it -- and never lets it vanish silently.
	public: void AddParam(String name, Value defaultValue, Boolean acceptsError);

	// Set this intrinsic's note: brief documentation, which `info` reports
	// just as it reports a MiniScript function's leading string.  It may be
	// called at any point, before or after Code is set or the funcref is made.
	public: void SetNote(String note);

	public: String GetNote();

	// Set this intrinsic's note, and return its funcref -- handy where the
	// funcref is stored in a map, e.g.:
	//   module.MapSet("clamp", f.WithNote("Clamp x to the range [min, max]."));
	// Like GetFunc, call it only after Code and every AddParam are set.
	public: Value WithNote(String note);

	public: static Intrinsic GetByName(String name);

	public: static Intrinsic GetByIndex(Int32 i);

	// Build (once) this intrinsic's FuncDef and a stable funcref Value, plus
	// its name as a Value.  Both are added as permanent GC roots: intrinsics
	// live for the lifetime of the process and are shared across VMs and
	// resets, and the name is a key in every VM's intrinsics table (an
	// interned string would otherwise be swept by a full collection).
	private: void EnsureBuilt();

	public: Value GetFunc();

	// This intrinsic's name, as a (permanently rooted) Value.
	public: Value NameValue();

	// Build a FuncDef from this intrinsic's definition.
	public: FuncDef BuildFuncDef();

	// (Which intrinsics a VM has is up to its IntrinsicSet; see IntrinsicSet.cs.
	// Note that a VM never rebuilds the built-in type maps: they are GC roots
	// (CoreIntrinsics.MarkRoots), built lazily, and a host may have added
	// methods to them during its own setup.  Each program's own type maps live
	// on its Globals; see Globals.ListType.)
}; // end of class IntrinsicStorage

struct Intrinsic {
	friend class IntrinsicStorage;
	protected: std::shared_ptr<IntrinsicStorage> storage;
  public:
	Intrinsic(std::shared_ptr<IntrinsicStorage> stor) : storage(stor) {}
	Intrinsic() : storage(nullptr) {}
	Intrinsic(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const Intrinsic& inst) { return inst.storage == nullptr; }
	private: IntrinsicStorage* get() const;

	public: String& Name() const;
	public: void set_Name(String _v) const;
	public: NativeCallbackDelegate& Code() const;
	public: void set_Code(NativeCallbackDelegate _v) const;
	private: List<String>& _paramNames() const;
	private: void set__paramNames(List<String> _v) const;
	private: List<Value>& _paramDefaults() const;
	private: void set__paramDefaults(List<Value> _v) const;
	private: UInt32 _acceptsErrorMask() const;
	private: void set__acceptsErrorMask(UInt32 _v) const;
	public: Boolean AffectsState() const;
	public: void set_AffectsState(Boolean _v) const;
	private: String& _note() const; // brief documentation, shown by `info`
	private: void set__note(String _v) const; // brief documentation, shown by `info`
	private: FuncDef& _funcDef() const;
	private: void set__funcDef(FuncDef _v) const;
	private: Value _funcRef() const;
	private: void set__funcRef(Value _v) const;
	private: Value _nameValue() const; // Name as a Value, for the VM's lookup table
	private: void set__nameValue(Value _v) const; // Name as a Value, for the VM's lookup table
	private: List<Intrinsic>& _all() const;
	private: void set__all(List<Intrinsic> _v) const;
	private: List<Intrinsic>& _unregistered() const;
	private: void set__unregistered(List<Intrinsic> _v) const;
	private: Dictionary<String, Intrinsic>& _byName() const;
	private: void set__byName(Dictionary<String, Intrinsic> _v) const;
	private: Boolean _initialized() const;
	private: void set__initialized(Boolean _v) const;
	private: Boolean _creatingCore() const; // true while CoreIntrinsics.Init runs
	private: void set__creatingCore(Boolean _v) const; // true while CoreIntrinsics.Init runs
	private: Int32 _version() const; // bumped whenever an intrinsic is registered
	private: void set__version(Int32 _v) const; // bumped whenever an intrinsic is registered
	private: Boolean _isCore() const;
	private: void set__isCore(Boolean _v) const;
	private: Boolean _markCallbackRegistered() const;
	private: void set__markCallbackRegistered(Boolean _v) const;
	private: List<Value>& _shortNameKeys() const;
	private: void set__shortNameKeys(List<Value> _v) const;
	private: List<String>& _shortNameVals() const;
	private: void set__shortNameVals(List<String> _v) const;

	// Set for an intrinsic that changes state (or returns nothing), so that an
	// error argument it did not ask for terminates rather than being returned.

	// Short-name registry: maps known Values (e.g. type maps) to display names.

	// Mark the Values this class owns.  Parameter defaults are created when an
	// intrinsic is *defined*, which is long before the first VM exists; without
	// this they are unreachable until EnsureBuilt copies them into a FuncDef and
	// roots the funcref, and any collection in that window frees them out from
	// under us.  Registered on first use (see EnsureMarkCallback).
	public: static void MarkRoots(object user_data) { return IntrinsicStorage::MarkRoots(user_data); }

	private: static void EnsureMarkCallback() { return IntrinsicStorage::EnsureMarkCallback(); }

	public: static void AddShortName(Value v, String name) { return IntrinsicStorage::AddShortName(v, name); }

	public: static void ClearShortNames() { return IntrinsicStorage::ClearShortNames(); }

	public: static String GetShortName(Value v) { return IntrinsicStorage::GetShortName(v); }
	public: static Intrinsic New() {
		return Intrinsic(std::make_shared<IntrinsicStorage>());
	}

	// Register the core intrinsics, if that hasn't been done yet.
	public: static void EnsureInitialized() { return IntrinsicStorage::EnsureInitialized(); }

	// Return the number of intrinsics (initializing them if needed).
	public: static Int32 Count() { return IntrinsicStorage::Count(); }

	// A number that changes whenever an intrinsic is registered (so that
	// IntrinsicSet.Default knows when to rebuild).
	public: static Int32 Version() { return IntrinsicStorage::Version(); }

	// Create an intrinsic and register it: every VM has it, unless its host
	// gives the VM an IntrinsicSet without it.  Creating one with the name of
	// an existing intrinsic replaces that one, in VMs reset from now on.
	public: static Intrinsic Create(String name) { return IntrinsicStorage::Create(name); }

	// Create an intrinsic without registering it: no VM has it unless its host
	// adds it to an IntrinsicSet (IntrinsicSet.Add(Intrinsic)).  Use this for
	// an intrinsic only some VMs should have, or a different version of a
	// registered one for some VMs.  Like every intrinsic, it lives for the
	// rest of the process, so create it once, not per VM.
	public: static Intrinsic CreateUnregistered(String name) { return IntrinsicStorage::CreateUnregistered(name); }

	private: static Intrinsic NewIntrinsic(String name) { return IntrinsicStorage::NewIntrinsic(name); }

	// True if this intrinsic was registered by CoreIntrinsics (rather than
	// by ShellIntrinsics or the host).
	public: inline Boolean IsCore() const;

	public: inline void AddParam(String name) const;

	public: inline void AddParam(String name, Value defaultValue) const;

	// Declare a parameter that accepts an error argument.  By default an error
	// never reaches an intrinsic (see FuncDef.AcceptsErrorMask).  Accept one only
	// where the intrinsic has a real use for it -- showing it, storing it, or
	// searching for it -- and never lets it vanish silently.
	public: inline void AddParam(String name, Value defaultValue, Boolean acceptsError) const;

	// Set this intrinsic's note: brief documentation, which `info` reports
	// just as it reports a MiniScript function's leading string.  It may be
	// called at any point, before or after Code is set or the funcref is made.
	public: inline void SetNote(String note) const;

	public: inline String GetNote() const;

	// Set this intrinsic's note, and return its funcref -- handy where the
	// funcref is stored in a map, e.g.:
	//   module.MapSet("clamp", f.WithNote("Clamp x to the range [min, max]."));
	// Like GetFunc, call it only after Code and every AddParam are set.
	public: inline Value WithNote(String note) const;

	public: static Intrinsic GetByName(String name) { return IntrinsicStorage::GetByName(name); }

	public: static Intrinsic GetByIndex(Int32 i) { return IntrinsicStorage::GetByIndex(i); }

	// Build (once) this intrinsic's FuncDef and a stable funcref Value, plus
	// its name as a Value.  Both are added as permanent GC roots: intrinsics
	// live for the lifetime of the process and are shared across VMs and
	// resets, and the name is a key in every VM's intrinsics table (an
	// interned string would otherwise be swept by a full collection).
	private: inline void EnsureBuilt() const;

	public: inline Value GetFunc() const;

	// This intrinsic's name, as a (permanently rooted) Value.
	public: inline Value NameValue() const;

	// Build a FuncDef from this intrinsic's definition.
	public: inline FuncDef BuildFuncDef() const;
}; // end of struct Intrinsic

// INLINE METHODS

inline IntrinsicStorage* Intrinsic::get() const { return static_cast<IntrinsicStorage*>(storage.get()); }
inline String& Intrinsic::Name() const { return get()->Name; }
inline void Intrinsic::set_Name(String _v) const { get()->Name = _v; }
inline NativeCallbackDelegate& Intrinsic::Code() const { return get()->Code; }
inline void Intrinsic::set_Code(NativeCallbackDelegate _v) const { get()->Code = _v; }
inline List<String>& Intrinsic::_paramNames() const { return get()->_paramNames; }
inline void Intrinsic::set__paramNames(List<String> _v) const { get()->_paramNames = _v; }
inline List<Value>& Intrinsic::_paramDefaults() const { return get()->_paramDefaults; }
inline void Intrinsic::set__paramDefaults(List<Value> _v) const { get()->_paramDefaults = _v; }
inline UInt32 Intrinsic::_acceptsErrorMask() const { return get()->_acceptsErrorMask; }
inline void Intrinsic::set__acceptsErrorMask(UInt32 _v) const { get()->_acceptsErrorMask = _v; }
inline Boolean Intrinsic::AffectsState() const { return get()->AffectsState; }
inline void Intrinsic::set_AffectsState(Boolean _v) const { get()->AffectsState = _v; }
inline String& Intrinsic::_note() const { return get()->_note; } // brief documentation, shown by `info`
inline void Intrinsic::set__note(String _v) const { get()->_note = _v; } // brief documentation, shown by `info`
inline FuncDef& Intrinsic::_funcDef() const { return get()->_funcDef; }
inline void Intrinsic::set__funcDef(FuncDef _v) const { get()->_funcDef = _v; }
inline Value Intrinsic::_funcRef() const { return get()->_funcRef; }
inline void Intrinsic::set__funcRef(Value _v) const { get()->_funcRef = _v; }
inline Value Intrinsic::_nameValue() const { return get()->_nameValue; } // Name as a Value, for the VM's lookup table
inline void Intrinsic::set__nameValue(Value _v) const { get()->_nameValue = _v; } // Name as a Value, for the VM's lookup table
inline List<Intrinsic>& Intrinsic::_all() const { return get()->_all; }
inline void Intrinsic::set__all(List<Intrinsic> _v) const { get()->_all = _v; }
inline List<Intrinsic>& Intrinsic::_unregistered() const { return get()->_unregistered; }
inline void Intrinsic::set__unregistered(List<Intrinsic> _v) const { get()->_unregistered = _v; }
inline Dictionary<String, Intrinsic>& Intrinsic::_byName() const { return get()->_byName; }
inline void Intrinsic::set__byName(Dictionary<String, Intrinsic> _v) const { get()->_byName = _v; }
inline Boolean Intrinsic::_initialized() const { return get()->_initialized; }
inline void Intrinsic::set__initialized(Boolean _v) const { get()->_initialized = _v; }
inline Boolean Intrinsic::_creatingCore() const { return get()->_creatingCore; } // true while CoreIntrinsics.Init runs
inline void Intrinsic::set__creatingCore(Boolean _v) const { get()->_creatingCore = _v; } // true while CoreIntrinsics.Init runs
inline Int32 Intrinsic::_version() const { return get()->_version; } // bumped whenever an intrinsic is registered
inline void Intrinsic::set__version(Int32 _v) const { get()->_version = _v; } // bumped whenever an intrinsic is registered
inline Boolean Intrinsic::_isCore() const { return get()->_isCore; }
inline void Intrinsic::set__isCore(Boolean _v) const { get()->_isCore = _v; }
inline Boolean Intrinsic::_markCallbackRegistered() const { return get()->_markCallbackRegistered; }
inline void Intrinsic::set__markCallbackRegistered(Boolean _v) const { get()->_markCallbackRegistered = _v; }
inline List<Value>& Intrinsic::_shortNameKeys() const { return get()->_shortNameKeys; }
inline void Intrinsic::set__shortNameKeys(List<Value> _v) const { get()->_shortNameKeys = _v; }
inline List<String>& Intrinsic::_shortNameVals() const { return get()->_shortNameVals; }
inline void Intrinsic::set__shortNameVals(List<String> _v) const { get()->_shortNameVals = _v; }
inline Boolean Intrinsic::IsCore() const { return get()->IsCore(); }
inline void Intrinsic::AddParam(String name) const { return get()->AddParam(name); }
inline void Intrinsic::AddParam(String name,Value defaultValue) const { return get()->AddParam(name, defaultValue); }
inline void Intrinsic::AddParam(String name,Value defaultValue,Boolean acceptsError) const { return get()->AddParam(name, defaultValue, acceptsError); }
inline void Intrinsic::SetNote(String note) const { return get()->SetNote(note); }
inline String Intrinsic::GetNote() const { return get()->GetNote(); }
inline Value Intrinsic::WithNote(String note) const { return get()->WithNote(note); }
inline void Intrinsic::EnsureBuilt() const { return get()->EnsureBuilt(); }
inline Value Intrinsic::GetFunc() const { return get()->GetFunc(); }
inline Value Intrinsic::NameValue() const { return get()->NameValue(); }
inline FuncDef Intrinsic::BuildFuncDef() const { return get()->BuildFuncDef(); }

} // end of namespace MiniScript
