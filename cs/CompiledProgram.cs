// CompiledProgram.cs
//
// A compiled MiniScript program, ready to run in any number of interpreters.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "FuncDef.g.h"
// CPP: #include "GCManager.g.h"

namespace MiniScript {

//
// CompiledProgram: a compiled MiniScript program -- its @main plus the
// functions defined in it -- ready to run in any number of interpreters,
// each in its own VM, now or later.  Get one from Interpreter.CompileProgram,
// and run it with Interpreter.Reset(CompiledProgram).
//
// The bytecode's constants (nested function templates, long strings, etc.)
// are GC values, which nothing else keeps alive while no VM is running the
// program; so a CompiledProgram roots them for as long as it lives.  In C++,
// that is until the last reference to it goes away.  In C#, it is until you
// call Release, which you should do when you are done with it (and not
// before every VM running it is done too).
//
public class CompiledProgram {
	// All the program's functions; [0] is @main.  Do not modify.
	public List<FuncDef> Functions;

	// The GC root: a funcref to @main, through whose constants everything else
	// in the program is reachable.  Null once released.
	private Value _root = Value.Null;

	// H_WRAPPER: public: CompiledProgram(CompiledProgramStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}

	public CompiledProgram(List<FuncDef> functions) {
		Functions = functions;
		_root = Value.make_funcref(functions[0], Value.Null);
		GCManager.AddRoot(_root);
	}

	// H: public: ~CompiledProgramStorage() { Release(); }

	// The program's entry point (its top level).
	public FuncDef MainFunction() {
		return Functions[0];
	}

	// Stop keeping this program's constants alive.  After this, the program
	// must not be run again (though a VM already running it is fine: a VM keeps
	// the constants of whatever it is running alive).  Safe to call more than once.
	public void Release() {
		if (!_root.IsNull()) {
			GCManager.RemoveRoot(_root);
			_root = Value.Null;
		}
	}
}

}
