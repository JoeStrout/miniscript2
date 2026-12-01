// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompiledProgram.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// CompiledProgram.cs
// A compiled MiniScript program, ready to run in any number of interpreters.

#include "value.h"
#include "FuncDef.g.h"

namespace MiniScript {

// DECLARATIONS

class CompiledProgramStorage : public std::enable_shared_from_this<CompiledProgramStorage> {
	friend struct CompiledProgram;
	public: List<FuncDef> Functions;
	private: Value _root = Value::Null;
	// All the program's functions; [0] is @main.  Do not modify.

	// The GC root: a funcref to @main, through whose constants everything else
	// in the program is reachable.  Null once released.

	public: CompiledProgramStorage(List<FuncDef> functions);
	public: ~CompiledProgramStorage() { Release(); }

	// The program's entry point (its top level).
	public: FuncDef MainFunction();

	// Stop keeping this program's constants alive.  After this, the program
	// must not be run again (though a VM already running it is fine: a VM keeps
	// the constants of whatever it is running alive).  Safe to call more than once.
	public: void Release();
}; // end of class CompiledProgramStorage

// CompiledProgram: a compiled MiniScript program -- its @main plus the
// functions defined in it -- ready to run in any number of interpreters,
// each in its own VM, now or later.  Get one from Interpreter.CompileProgram,
// and run it with Interpreter.Reset(CompiledProgram).
// The bytecode's constants (nested function templates, long strings, etc.)
// are GC values, which nothing else keeps alive while no VM is running the
// program; so a CompiledProgram roots them for as long as it lives.  In C++,
// that is until the last reference to it goes away.  In C#, it is until you
// call Release, which you should do when you are done with it (and not
// before every VM running it is done too).
struct CompiledProgram {
	friend class CompiledProgramStorage;
	protected: std::shared_ptr<CompiledProgramStorage> storage;
  public:
	CompiledProgram(std::shared_ptr<CompiledProgramStorage> stor) : storage(stor) {}
	CompiledProgram() : storage(nullptr) {}
	CompiledProgram(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const CompiledProgram& inst) { return inst.storage == nullptr; }
	private: CompiledProgramStorage* get() const;

	public: List<FuncDef>& Functions() const;
	public: void set_Functions(List<FuncDef> _v) const;
	private: Value _root() const;
	private: void set__root(Value _v) const;
	public: CompiledProgram(CompiledProgramStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}
	// All the program's functions; [0] is @main.  Do not modify.

	// The GC root: a funcref to @main, through whose constants everything else
	// in the program is reachable.  Null once released.

	public: static CompiledProgram New(List<FuncDef> functions) {
		return CompiledProgram(std::make_shared<CompiledProgramStorage>(functions));
	}

	// The program's entry point (its top level).
	public: inline FuncDef MainFunction() const;

	// Stop keeping this program's constants alive.  After this, the program
	// must not be run again (though a VM already running it is fine: a VM keeps
	// the constants of whatever it is running alive).  Safe to call more than once.
	public: inline void Release() const;
}; // end of struct CompiledProgram

// INLINE METHODS

inline CompiledProgramStorage* CompiledProgram::get() const { return static_cast<CompiledProgramStorage*>(storage.get()); }
inline List<FuncDef>& CompiledProgram::Functions() const { return get()->Functions; }
inline void CompiledProgram::set_Functions(List<FuncDef> _v) const { get()->Functions = _v; }
inline Value CompiledProgram::_root() const { return get()->_root; }
inline void CompiledProgram::set__root(Value _v) const { get()->_root = _v; }
inline FuncDef CompiledProgram::MainFunction() const { return get()->MainFunction(); }
inline void CompiledProgram::Release() const { return get()->Release(); }

} // end of namespace MiniScript
