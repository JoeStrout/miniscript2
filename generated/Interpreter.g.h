// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Interpreter.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// Interpreter.cs
// The Interpreter class is the main interface to the MiniScript system.
// You give it some MiniScript source code, and tell it where to send its
// output (via delegate functions called TextOutputMethod).  Then you typically
// call RunUntilDone, which returns when either the script has stopped or the
// given timeout has passed.

#include "IntrinsicAPI.g.h"
#include "VM.g.h"
#include "Parser.g.h"
#include "AST.g.h"
#include "IOHelper.g.h"
#include "Bytecode.g.h"
#include "CodeGenerator.g.h"
#include "CompiledProgram.g.h"
#include "CompileJob.g.h"

namespace MiniScript {
typedef void* object;

// DECLARATIONS

class InterpreterStorage : public std::enable_shared_from_this<InterpreterStorage> {
	friend struct Interpreter;
	public: TextOutputMethod standardOutput;
	public: TextOutputMethod implicitOutput = nullptr;
	public: TextOutputMethod errorOutput;
	public: object hostData = nullptr;
	public: VM vm;
	public: String SourceFile = "";
	public: Int32 MaxCallDepth = 100000;
	public: Int64 MemoryLimit = 0;
	public: IntrinsicSet Intrinsics = nullptr;
	protected: String source;
	protected: Parser parser;
	protected: List<FuncDef> compiledFunctions;
	private: CompiledProgram _program;
	private: Boolean _ownsProgram;
	public: Value Error;
	public: Value lastImplicitResult = Value::Null;
	private: String _pendingSource; // accumulated REPL lines so far
	private: Boolean _replHasImplicitOutput; // does the current REPL run end in a bare expression?
	private: Globals _globals;

	// 
	// standardOutput: receives the output of the "print" intrinsic.
	// 
	
	// 
	// implicitOutput: receives the value of expressions entered when
	// in REPL mode.  If you're not using the REPL() method, you can
	// safely ignore this.
	// 

	// 
	// errorOutput: receives error messages from the compiler or runtime.
	// (This happens via the ReportError method, which is virtual; so if you
	// want to catch the actual errors differently, you can subclass
	// Interpreter and override that method.)
	// 

	// 
	// hostData is just a convenient place for you to attach some arbitrary
	// data to the interpreter.  It gets passed through to the context object,
	// so you can access it inside your custom intrinsic functions.  Use it
	// for whatever you like (or don't, if you don't feel the need).
	// 

	// 
	// done: returns true when we don't have a virtual machine, or we do have
	// one and it is done (has reached the end of its code).
	// 

	// 
	// vm: the virtual machine this interpreter is running.  Most applications
	// will not need to use this, but it's provided for advanced users.
	// 

	// 
	// SourceFile: the name of the file this interpreter loaded (e.g. "myScript.ms"),
	// or empty string for source provided directly as a string.
	// Used to populate FuncDef.FileName for stack traces.
	// 

	// 
	// MaxCallDepth: the maximum depth of script function calls before a
	// "Call stack overflow" error.  The call stack grows as needed up to this
	// limit, which is mainly a guard against runaway recursion.  This is
	// applied to the VM whenever one is created (on compile/reset); to change
	// the limit of an already-running program, call vm.SetMaxCallDepth as well.
	// (Default matches VM.DefaultMaxCallDepth.)
	// 

	// MemoryLimit: the most memory, in estimated bytes, that the program may
	// use before it stops with an "out of memory" runtime error; 0 for no
	// limit.  Applied to each VM this interpreter creates; to change the limit
	// of an already-running program, set vm.MemoryLimit as well.  See
	// VM.MemoryLimit.

	// Intrinsics: the intrinsics the program has -- what its code can reach
	// by name (see IntrinsicSet); null for every registered intrinsic.  Applied
	// to each VM this interpreter creates (freezing the set); to change an
	// already-running program's, call vm.SetIntrinsics as well.

	// The program being run, when we have one (not in REPL mode, nor after
	// Reset(List<FuncDef>)), which keeps compiledFunctions' constants alive for
	// Restart.  _ownsProgram is true when we compiled it ourselves, so it's ours
	// to release; a program the host handed us may be shared with other
	// interpreters, so the host releases that one.

	// 
	// The most recent compiler or runtime error, as an error Value, or Value.Null
	// if there is no error.  Host code can inspect this (and its __isa chain)
	// to distinguish error types.
	// 

	// 
	// The Value produced by the last complete REPL interaction that had implicit
	// output (a bare expression as the last statement), or Value.Null otherwise.
	// Updated when each REPL run finishes (in REPL or ContinueREPL).  Host code (e.g. the
	// REPL loop in App.cs) reads this to push it into the _out history list.
	// 

	// REPL state

	// This interpreter's global namespace.  Created on demand and then kept for
	// the life of the interpreter unless Reset replaces it, so it is stable across
	// REPL lines, across a program ending, and across chaining to a new program.
	// Handed to each VM at Reset.  See notes/GLOBALS.md.

  
	// 
	// Constructor taking some MiniScript source code, and the output delegates.
	// 
	public: InterpreterStorage(String source=nullptr, TextOutputMethod standardOutput=nullptr, TextOutputMethod errorOutput=nullptr);
	
	private: void Init(String _source, TextOutputMethod _standardOutput, TextOutputMethod _errorOutput);

	// This interpreter's global namespace, created if it does not exist yet.
	// Available before the first compile, which is what lets a host seed globals
	// (and read them back) without any program having run -- the job the REPL("")
	// bootstrap used to do.
	public: Globals GetGlobals();

	// Discard every global, in place, along with this program's PerProgram values
	// (including any changes made to the built-in type maps `list`, `string`,
	// etc.), which are rebuilt fresh on next use.  The namespace object and its slot numbering
	// survive, so this takes effect immediately for code that is already running --
	// including the rest of the statement that asked for it, which is what the
	// `reset` intrinsic needs.
	public: void ClearGlobals();

	// 
	// Constructor taking source code in the form of a list of strings.
	// 
	public: InterpreterStorage(List<String> sourceList, TextOutputMethod standardOutput=nullptr, TextOutputMethod errorOutput=nullptr);
	public: virtual ~InterpreterStorage() { ReleaseGlobals(); }
	
	

	// Drop this interpreter's global namespace, releasing the GC root its map
	// holds.  Called by Reset (a new program gets a new namespace) and by the
	// C++ destructor, so an interpreter discarded without a Reset does not leave
	// its globals -- and everything reachable from them -- rooted forever.
	private: void ReleaseGlobals();

	// 
	// Stop the virtual machine, and jump to the end of the program code.
	// Also reset the parser, in case it's stuck waiting for a block ender.
	// 
	public: void Stop();

	// 
	// Reset the interpreter with the given source code.
	// 
	public: void Reset(String _source="");

	// Reset the interpreter with the given source code and compile it, but keep
	// the current program's global variables, so the new program starts with
	// those globals already defined.  This is what a "chain to another script"
	// intrinsic (`run`) needs: the outgoing script's state stays available, and
	// any global the new script assigns simply overwrites the inherited value.
	// Functions carried over keep working too, since a top-level function's
	// closure captures this very namespace.
	// This is now just Reset without the part that drops the namespace: the
	// globals were never bound to the outgoing program's registers, so there is
	// nothing to gather off them and nothing to rebind.
	// The outgoing VM is stopped, which matters when (as with `run`) this is
	// called from an intrinsic: we are then inside that VM's own Run loop, and
	// replacing this.vm does not stop it -- without the Stop it would carry on
	// executing the rest of the abandoned program after the intrinsic returns.
	public: void ResetPreservingGlobals(String _source="");

	// 
	// Reset the interpreter with pre-compiled functions (e.g. from an assembler).
	// The list must contain a FuncDef named "@main".
	// 
	// Unlike Reset(CompiledProgram), nothing here keeps the functions'
	// constants alive between runs; see CompiledProgram.
	// 
	public: void Reset(List<FuncDef> functions);

	// 
	// Reset the interpreter to run a program from CompileProgram, with a fresh
	// global namespace.  The same program may be run by any number of
	// interpreters; this one keeps it alive while it holds it, but never
	// releases it (that's up to whoever compiled it).
	// 
	public: void Reset(CompiledProgram program);

	// Forget the current program, releasing it if it's ours.
	private: void DropProgram();

	// Create and configure a VM to run compiledFunctions in this interpreter's
	// namespace -- which already holds anything a host seeded, or (via
	// ResetPreservingGlobals) the outgoing program's globals.
	private: void StartVM();

	// Apply this interpreter's settings to its VM.
	private: void ConfigureVM();

	// 
	// Compile our source code, if we haven't already done so, so that we are
	// either ready to run, or generate compiler errors (reported via errorOutput).
	// 
	public: void Compile();

	// The parse -> simplify -> code-generate pipeline, for a whole program
	// (asImport false) or a module to import (asImport true).  Returns the
	// functions, [0] being the entry point; or null on an error, which goes in
	// `error` (Value.Null on success).  This is a CompileJob done in one Step.
	private: static List<FuncDef> CompileSource(String source, String fileName, Boolean asImport, Value* error);

	// Compile a program, for running (now or later, once or many times) in
	// any number of interpreters via Reset(CompiledProgram).  `fileName` is
	// what stack traces and error messages call the source ("" if none).
	// On a parse or compile error, returns null and sets `error` to the
	// error Value (Value.Null on success).  See CompiledProgram for how long
	// the result stays valid.
	public: static CompiledProgram CompileProgram(String source, String fileName, Value* error);

	// Compile a module for import, like CompileToFunc, but as a CompiledProgram
	// that keeps it alive (see CompiledProgram), for a host that caches modules.
	// Its MainFunction() is the module's @main, for VM.ManuallyPushCall.
	public: static CompiledProgram CompileModule(String source, String fileName, Value* error);

	// Compile a standalone chunk of source (e.g. an imported module) to a
	// runnable FuncDef, without touching this interpreter's own VM.  This wraps
	// the parse -> simplify -> code-generate pipeline that `import`-style
	// intrinsics need, so hosts (and our own ShellIntrinsics) don't have to
	// open-code it.  The returned FuncDef is the module's "@main"; nested
	// functions are embedded in it, so it can be handed straight to
	// VM.ManuallyPushCall.  On a parse or compile error, returns a null FuncDef
	// and sets `error` to the error Value (Value.Null on success).
	// Nothing roots the result: run it right away, or use CompileModule.
	public: static FuncDef CompileToFunc(String source, String fileName, Value* error);

	// Synchronously call a MiniScript function value with the given arguments,
	// running the VM re-entrantly to completion, and return its result.  This is
	// the host-facing entry point for calling back into MiniScript from native
	// code (e.g. raylib's file-I/O and trace-log callback hooks): it is safe to
	// call from inside an intrinsic or C callback, where the host needs a result
	// immediately and cannot unwind the VM.  Returns Value.Null if there is no VM.
	public: Value RunFunction(Value funcRef, List<Value> args);

	// Reset the virtual machine to the beginning of the code.  Note that this
	// does *not* recompile; it simply resets the VM with the same functions.
	// Useful in cases where you have a short script you want to run over and
	// over, without recompiling every time.
	// 
	public: void Restart();

	// 
	// Run the compiled code until we either reach the end, or we reach the
	// specified time limit.  In the latter case, you can then call RunUntilDone
	// again to continue execution right from where it left off.
	///
	// Or, if returnEarly is true, we will also return if the VM is yielding
	// (i.e., an intrinsic needs to wait for something).  Again, call
	// RunUntilDone again later to continue.
	///
	// Note that this method first compiles the source code if it wasn't compiled
	// already, and in that case, may generate compiler errors.  And of course
	// it may generate runtime errors while running.  In either case, these are
	// reported via errorOutput.
	///
	// Each call is one GC tick (see GCManager.MaybeCollect): a host that drives
	// the script by calling this once per frame, with a frame-sized timeLimit,
	// gets garbage collected even if the script never yields.  Such a host
	// should not also call GCManager.MaybeCollect(false) itself.
	// <param name="timeLimit">maximum amount of time to run before returning, in seconds</param>
	// <param name="returnEarly">if true, return as soon as the VM yields</param>
	public: void RunUntilDone(double timeLimit=60, bool returnEarly=Boolean(true));

	// What remains of a time slice that began at startTime (by vm.ElapsedTime)
	// and may last timeLimit seconds, for vm.Run's time limit.  vm.Run reads a
	// time limit of 0 as none, so this never returns less than a microsecond:
	// a slice that is already used up still runs a little, as it always has.
	private: double TimeLeft(double startTime, double timeLimit);

	// 
	// Run one step (small batch) of the virtual machine.  This method is not
	// very useful except in special cases; usually you will use RunUntilDone instead.
	// 
	public: void Step();

	// 
	// Read Eval Print Loop.  Run the given source until it either terminates,
	// or hits the given time limit, or yields.  When it terminates, if we have new
	// implicit output, print that to the implicitOutput stream.  If it is still
	// Running() when this returns, call ContinueREPL to carry on with it.
	// 
	// <param name="sourceLine">line of source code to parse and run</param>
	// <param name="timeLimit">time limit in seconds</param>
	public: void REPL(String sourceLine, double timeLimit=60);

	// Continue a REPL run that was still going when REPL (or a previous
	// ContinueREPL) returned, because it yielded or hit the time limit.
	// Does nothing if there is no such run.
	// <param name="timeLimit">time limit in seconds</param>
	public: void ContinueREPL(double timeLimit=60);

	// Run the current REPL program until it ends, yields, or reaches the time
	// limit.  When it ends, update lastImplicitResult (and invoke implicitOutput).
	// Like RunUntilDone, each slice is one GC tick.
	private: void RunREPLSlice(double timeLimit);

	// 
	// Report whether the virtual machine is still running, that is,
	// whether it has not yet reached the end of the program code.
	// 
	public: bool Running();

	// Report whether the virtual machine is done, that is, whether we have no
	// virtual machine, or we have one and it has reached the end of its code.
	// This is the logical inverse of Running(), provided as a convenience (and
	// for parity with MiniScript 1.x, where host main loops commonly test Done).
	public: bool Done();

	// Report whether the program in this interpreter called `exit`, and with
	// what result code.  A host main loop polls this after running a slice to
	// decide whether to shut down; a host running a *child* interpreter (an
	// embedded REPL, say) can use it to tell a program that exited from one
	// that simply reached its end.  The state lives on the VM and is cleared
	// whenever a new program is compiled, so this describes the current run.
	public: bool ExitRequested();

	// The result code passed to `exit`, or 0 if the program did not call it.
	public: Int32 ExitCode();

	// Return whether the parser needs more input, for example because we have
	// run out of source code in the middle of an "if" block.  This is typically
	// used with REPL for making an interactive console, so you can change the
	// prompt when more input is expected.
	// 
	public: bool NeedMoreInput();

	// 
	// Get a value from the global namespace of this interpreter.
	// This and SetGlobalValue read and write the same slot, so they agree in every
	// mode.  Both work before the first compile, after the program has ended, and
	// at any call depth -- the namespace does not belong to a running program.
	// <param name="varName">name of global variable to get</param>
	// <returns>Value of the named variable, or Value.Null if not found</returns>
	public: Value GetGlobalValue(String varName);

	// Set a value in the global namespace of this interpreter, creating the
	// global if it does not exist yet.  See GetGlobalValue.
	// <param name="varName">name of global variable to set</param>
	// <param name="value">value to set</param>
	public: void SetGlobalValue(String varName, Value value);

	// 
	// Report an error value to the user via errorOutput.  The default
	// implementation formats the error message as a string and calls
	// ReportError(String).  Subclass and override to do something different
	// (e.g. inspect the error type or store it for later retrieval).
	// 
	// <param name="error">error Value to report</param>
	protected: virtual void ReportError(Value error);

	// 
	// Report a single error string to the user via errorOutput.  The default
	// implementation simply invokes errorOutput.  If you want to do something
	// different, subclass Interpreter and override this method.
	// 
	// <param name="message">error message</param>
	protected: virtual void ReportError(String message);
}; // end of class InterpreterStorage

// 
// Interpreter: an object that contains and runs one MiniScript script.
// 
struct Interpreter {
	friend class InterpreterStorage;
	protected: std::shared_ptr<InterpreterStorage> storage;
  public:
	Interpreter(std::shared_ptr<InterpreterStorage> stor) : storage(stor) {}
	Interpreter() : storage(nullptr) {}
	Interpreter(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const Interpreter& inst) { return inst.storage == nullptr; }
	private: InterpreterStorage* get() const;

	public: TextOutputMethod& standardOutput() const;
	public: void set_standardOutput(TextOutputMethod _v) const;
	public: TextOutputMethod& implicitOutput() const;
	public: void set_implicitOutput(TextOutputMethod _v) const;
	public: TextOutputMethod& errorOutput() const;
	public: void set_errorOutput(TextOutputMethod _v) const;
	public: object hostData() const;
	public: void set_hostData(object _v) const;
	public: VM& vm() const;
	public: void set_vm(VM _v) const;
	public: String& SourceFile() const;
	public: void set_SourceFile(String _v) const;
	public: Int32 MaxCallDepth() const;
	public: void set_MaxCallDepth(Int32 _v) const;
	public: Int64 MemoryLimit() const;
	public: void set_MemoryLimit(Int64 _v) const;
	public: IntrinsicSet& Intrinsics() const;
	public: void set_Intrinsics(IntrinsicSet _v) const;
	protected: String& source() const;
	protected: void set_source(String _v) const;
	protected: Parser& parser() const;
	protected: void set_parser(Parser _v) const;
	protected: List<FuncDef>& compiledFunctions() const;
	protected: void set_compiledFunctions(List<FuncDef> _v) const;
	private: CompiledProgram& _program() const;
	private: void set__program(CompiledProgram _v) const;
	private: Boolean _ownsProgram() const;
	private: void set__ownsProgram(Boolean _v) const;
	public: Value Error() const;
	public: void set_Error(Value _v) const;
	public: Value lastImplicitResult() const;
	public: void set_lastImplicitResult(Value _v) const;
	private: String& _pendingSource() const; // accumulated REPL lines so far
	private: void set__pendingSource(String _v) const; // accumulated REPL lines so far
	private: Boolean _replHasImplicitOutput() const; // does the current REPL run end in a bare expression?
	private: void set__replHasImplicitOutput(Boolean _v) const; // does the current REPL run end in a bare expression?
	private: Globals& _globals() const;
	private: void set__globals(Globals _v) const;
	public: Interpreter(InterpreterStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}  

	// 
	// standardOutput: receives the output of the "print" intrinsic.
	// 
	
	// 
	// implicitOutput: receives the value of expressions entered when
	// in REPL mode.  If you're not using the REPL() method, you can
	// safely ignore this.
	// 

	// 
	// errorOutput: receives error messages from the compiler or runtime.
	// (This happens via the ReportError method, which is virtual; so if you
	// want to catch the actual errors differently, you can subclass
	// Interpreter and override that method.)
	// 

	// 
	// hostData is just a convenient place for you to attach some arbitrary
	// data to the interpreter.  It gets passed through to the context object,
	// so you can access it inside your custom intrinsic functions.  Use it
	// for whatever you like (or don't, if you don't feel the need).
	// 

	// 
	// done: returns true when we don't have a virtual machine, or we do have
	// one and it is done (has reached the end of its code).
	// 

	// 
	// vm: the virtual machine this interpreter is running.  Most applications
	// will not need to use this, but it's provided for advanced users.
	// 

	// 
	// SourceFile: the name of the file this interpreter loaded (e.g. "myScript.ms"),
	// or empty string for source provided directly as a string.
	// Used to populate FuncDef.FileName for stack traces.
	// 

	// 
	// MaxCallDepth: the maximum depth of script function calls before a
	// "Call stack overflow" error.  The call stack grows as needed up to this
	// limit, which is mainly a guard against runaway recursion.  This is
	// applied to the VM whenever one is created (on compile/reset); to change
	// the limit of an already-running program, call vm.SetMaxCallDepth as well.
	// (Default matches VM.DefaultMaxCallDepth.)
	// 

	// MemoryLimit: the most memory, in estimated bytes, that the program may
	// use before it stops with an "out of memory" runtime error; 0 for no
	// limit.  Applied to each VM this interpreter creates; to change the limit
	// of an already-running program, set vm.MemoryLimit as well.  See
	// VM.MemoryLimit.

	// Intrinsics: the intrinsics the program has -- what its code can reach
	// by name (see IntrinsicSet); null for every registered intrinsic.  Applied
	// to each VM this interpreter creates (freezing the set); to change an
	// already-running program's, call vm.SetIntrinsics as well.

	// The program being run, when we have one (not in REPL mode, nor after
	// Reset(List<FuncDef>)), which keeps compiledFunctions' constants alive for
	// Restart.  _ownsProgram is true when we compiled it ourselves, so it's ours
	// to release; a program the host handed us may be shared with other
	// interpreters, so the host releases that one.

	// 
	// The most recent compiler or runtime error, as an error Value, or Value.Null
	// if there is no error.  Host code can inspect this (and its __isa chain)
	// to distinguish error types.
	// 

	// 
	// The Value produced by the last complete REPL interaction that had implicit
	// output (a bare expression as the last statement), or Value.Null otherwise.
	// Updated when each REPL run finishes (in REPL or ContinueREPL).  Host code (e.g. the
	// REPL loop in App.cs) reads this to push it into the _out history list.
	// 

	// REPL state

	// This interpreter's global namespace.  Created on demand and then kept for
	// the life of the interpreter unless Reset replaces it, so it is stable across
	// REPL lines, across a program ending, and across chaining to a new program.
	// Handed to each VM at Reset.  See notes/GLOBALS.md.

  
	// 
	// Constructor taking some MiniScript source code, and the output delegates.
	// 
	public: static Interpreter New(String source=nullptr, TextOutputMethod standardOutput=nullptr, TextOutputMethod errorOutput=nullptr) {
		return Interpreter(std::make_shared<InterpreterStorage>(source, standardOutput, errorOutput));
	}
	
	private: inline void Init(String _source, TextOutputMethod _standardOutput, TextOutputMethod _errorOutput) const;

	// This interpreter's global namespace, created if it does not exist yet.
	// Available before the first compile, which is what lets a host seed globals
	// (and read them back) without any program having run -- the job the REPL("")
	// bootstrap used to do.
	public: inline Globals GetGlobals() const;

	// Discard every global, in place, along with this program's PerProgram values
	// (including any changes made to the built-in type maps `list`, `string`,
	// etc.), which are rebuilt fresh on next use.  The namespace object and its slot numbering
	// survive, so this takes effect immediately for code that is already running --
	// including the rest of the statement that asked for it, which is what the
	// `reset` intrinsic needs.
	public: inline void ClearGlobals() const;

	// 
	// Constructor taking source code in the form of a list of strings.
	// 
	public: static Interpreter New(List<String> sourceList, TextOutputMethod standardOutput=nullptr, TextOutputMethod errorOutput=nullptr) {
		return Interpreter(std::make_shared<InterpreterStorage>(sourceList, standardOutput, errorOutput));
	}
	
	

	// Drop this interpreter's global namespace, releasing the GC root its map
	// holds.  Called by Reset (a new program gets a new namespace) and by the
	// C++ destructor, so an interpreter discarded without a Reset does not leave
	// its globals -- and everything reachable from them -- rooted forever.
	private: inline void ReleaseGlobals() const;
	public: InterpreterStorage* get_storage() const { return storage.get(); }

	// 
	// Stop the virtual machine, and jump to the end of the program code.
	// Also reset the parser, in case it's stuck waiting for a block ender.
	// 
	public: inline void Stop() const;

	// 
	// Reset the interpreter with the given source code.
	// 
	public: inline void Reset(String _source="") const;

	// Reset the interpreter with the given source code and compile it, but keep
	// the current program's global variables, so the new program starts with
	// those globals already defined.  This is what a "chain to another script"
	// intrinsic (`run`) needs: the outgoing script's state stays available, and
	// any global the new script assigns simply overwrites the inherited value.
	// Functions carried over keep working too, since a top-level function's
	// closure captures this very namespace.
	// This is now just Reset without the part that drops the namespace: the
	// globals were never bound to the outgoing program's registers, so there is
	// nothing to gather off them and nothing to rebind.
	// The outgoing VM is stopped, which matters when (as with `run`) this is
	// called from an intrinsic: we are then inside that VM's own Run loop, and
	// replacing this.vm does not stop it -- without the Stop it would carry on
	// executing the rest of the abandoned program after the intrinsic returns.
	public: inline void ResetPreservingGlobals(String _source="") const;

	// 
	// Reset the interpreter with pre-compiled functions (e.g. from an assembler).
	// The list must contain a FuncDef named "@main".
	// 
	// Unlike Reset(CompiledProgram), nothing here keeps the functions'
	// constants alive between runs; see CompiledProgram.
	// 
	public: inline void Reset(List<FuncDef> functions) const;

	// 
	// Reset the interpreter to run a program from CompileProgram, with a fresh
	// global namespace.  The same program may be run by any number of
	// interpreters; this one keeps it alive while it holds it, but never
	// releases it (that's up to whoever compiled it).
	// 
	public: inline void Reset(CompiledProgram program) const;

	// Forget the current program, releasing it if it's ours.
	private: inline void DropProgram() const;

	// Create and configure a VM to run compiledFunctions in this interpreter's
	// namespace -- which already holds anything a host seeded, or (via
	// ResetPreservingGlobals) the outgoing program's globals.
	private: inline void StartVM() const;

	// Apply this interpreter's settings to its VM.
	private: inline void ConfigureVM() const;

	// 
	// Compile our source code, if we haven't already done so, so that we are
	// either ready to run, or generate compiler errors (reported via errorOutput).
	// 
	public: inline void Compile() const;

	// The parse -> simplify -> code-generate pipeline, for a whole program
	// (asImport false) or a module to import (asImport true).  Returns the
	// functions, [0] being the entry point; or null on an error, which goes in
	// `error` (Value.Null on success).  This is a CompileJob done in one Step.
	private: static List<FuncDef> CompileSource(String source, String fileName, Boolean asImport, Value* error) { return InterpreterStorage::CompileSource(source, fileName, asImport, error); }

	// Compile a program, for running (now or later, once or many times) in
	// any number of interpreters via Reset(CompiledProgram).  `fileName` is
	// what stack traces and error messages call the source ("" if none).
	// On a parse or compile error, returns null and sets `error` to the
	// error Value (Value.Null on success).  See CompiledProgram for how long
	// the result stays valid.
	public: static CompiledProgram CompileProgram(String source, String fileName, Value* error) { return InterpreterStorage::CompileProgram(source, fileName, error); }

	// Compile a module for import, like CompileToFunc, but as a CompiledProgram
	// that keeps it alive (see CompiledProgram), for a host that caches modules.
	// Its MainFunction() is the module's @main, for VM.ManuallyPushCall.
	public: static CompiledProgram CompileModule(String source, String fileName, Value* error) { return InterpreterStorage::CompileModule(source, fileName, error); }

	// Compile a standalone chunk of source (e.g. an imported module) to a
	// runnable FuncDef, without touching this interpreter's own VM.  This wraps
	// the parse -> simplify -> code-generate pipeline that `import`-style
	// intrinsics need, so hosts (and our own ShellIntrinsics) don't have to
	// open-code it.  The returned FuncDef is the module's "@main"; nested
	// functions are embedded in it, so it can be handed straight to
	// VM.ManuallyPushCall.  On a parse or compile error, returns a null FuncDef
	// and sets `error` to the error Value (Value.Null on success).
	// Nothing roots the result: run it right away, or use CompileModule.
	public: static FuncDef CompileToFunc(String source, String fileName, Value* error) { return InterpreterStorage::CompileToFunc(source, fileName, error); }

	// Synchronously call a MiniScript function value with the given arguments,
	// running the VM re-entrantly to completion, and return its result.  This is
	// the host-facing entry point for calling back into MiniScript from native
	// code (e.g. raylib's file-I/O and trace-log callback hooks): it is safe to
	// call from inside an intrinsic or C callback, where the host needs a result
	// immediately and cannot unwind the VM.  Returns Value.Null if there is no VM.
	public: inline Value RunFunction(Value funcRef, List<Value> args) const;

	// Reset the virtual machine to the beginning of the code.  Note that this
	// does *not* recompile; it simply resets the VM with the same functions.
	// Useful in cases where you have a short script you want to run over and
	// over, without recompiling every time.
	// 
	public: inline void Restart() const;

	// 
	// Run the compiled code until we either reach the end, or we reach the
	// specified time limit.  In the latter case, you can then call RunUntilDone
	// again to continue execution right from where it left off.
	///
	// Or, if returnEarly is true, we will also return if the VM is yielding
	// (i.e., an intrinsic needs to wait for something).  Again, call
	// RunUntilDone again later to continue.
	///
	// Note that this method first compiles the source code if it wasn't compiled
	// already, and in that case, may generate compiler errors.  And of course
	// it may generate runtime errors while running.  In either case, these are
	// reported via errorOutput.
	///
	// Each call is one GC tick (see GCManager.MaybeCollect): a host that drives
	// the script by calling this once per frame, with a frame-sized timeLimit,
	// gets garbage collected even if the script never yields.  Such a host
	// should not also call GCManager.MaybeCollect(false) itself.
	// <param name="timeLimit">maximum amount of time to run before returning, in seconds</param>
	// <param name="returnEarly">if true, return as soon as the VM yields</param>
	public: inline void RunUntilDone(double timeLimit=60, bool returnEarly=Boolean(true)) const;

	// What remains of a time slice that began at startTime (by vm.ElapsedTime)
	// and may last timeLimit seconds, for vm.Run's time limit.  vm.Run reads a
	// time limit of 0 as none, so this never returns less than a microsecond:
	// a slice that is already used up still runs a little, as it always has.
	private: inline double TimeLeft(double startTime, double timeLimit) const;

	// 
	// Run one step (small batch) of the virtual machine.  This method is not
	// very useful except in special cases; usually you will use RunUntilDone instead.
	// 
	public: inline void Step() const;

	// 
	// Read Eval Print Loop.  Run the given source until it either terminates,
	// or hits the given time limit, or yields.  When it terminates, if we have new
	// implicit output, print that to the implicitOutput stream.  If it is still
	// Running() when this returns, call ContinueREPL to carry on with it.
	// 
	// <param name="sourceLine">line of source code to parse and run</param>
	// <param name="timeLimit">time limit in seconds</param>
	public: inline void REPL(String sourceLine, double timeLimit=60) const;

	// Continue a REPL run that was still going when REPL (or a previous
	// ContinueREPL) returned, because it yielded or hit the time limit.
	// Does nothing if there is no such run.
	// <param name="timeLimit">time limit in seconds</param>
	public: inline void ContinueREPL(double timeLimit=60) const;

	// Run the current REPL program until it ends, yields, or reaches the time
	// limit.  When it ends, update lastImplicitResult (and invoke implicitOutput).
	// Like RunUntilDone, each slice is one GC tick.
	private: inline void RunREPLSlice(double timeLimit) const;

	// 
	// Report whether the virtual machine is still running, that is,
	// whether it has not yet reached the end of the program code.
	// 
	public: inline bool Running() const;

	// Report whether the virtual machine is done, that is, whether we have no
	// virtual machine, or we have one and it has reached the end of its code.
	// This is the logical inverse of Running(), provided as a convenience (and
	// for parity with MiniScript 1.x, where host main loops commonly test Done).
	public: inline bool Done() const;

	// Report whether the program in this interpreter called `exit`, and with
	// what result code.  A host main loop polls this after running a slice to
	// decide whether to shut down; a host running a *child* interpreter (an
	// embedded REPL, say) can use it to tell a program that exited from one
	// that simply reached its end.  The state lives on the VM and is cleared
	// whenever a new program is compiled, so this describes the current run.
	public: inline bool ExitRequested() const;

	// The result code passed to `exit`, or 0 if the program did not call it.
	public: inline Int32 ExitCode() const;

	// Return whether the parser needs more input, for example because we have
	// run out of source code in the middle of an "if" block.  This is typically
	// used with REPL for making an interactive console, so you can change the
	// prompt when more input is expected.
	// 
	public: inline bool NeedMoreInput() const;

	// 
	// Get a value from the global namespace of this interpreter.
	// This and SetGlobalValue read and write the same slot, so they agree in every
	// mode.  Both work before the first compile, after the program has ended, and
	// at any call depth -- the namespace does not belong to a running program.
	// <param name="varName">name of global variable to get</param>
	// <returns>Value of the named variable, or Value.Null if not found</returns>
	public: inline Value GetGlobalValue(String varName) const;

	// Set a value in the global namespace of this interpreter, creating the
	// global if it does not exist yet.  See GetGlobalValue.
	// <param name="varName">name of global variable to set</param>
	// <param name="value">value to set</param>
	public: inline void SetGlobalValue(String varName, Value value) const;

	// 
	// Report an error value to the user via errorOutput.  The default
	// implementation formats the error message as a string and calls
	// ReportError(String).  Subclass and override to do something different
	// (e.g. inspect the error type or store it for later retrieval).
	// 
	// <param name="error">error Value to report</param>
	protected: inline virtual void ReportError(Value error) const;

	// 
	// Report a single error string to the user via errorOutput.  The default
	// implementation simply invokes errorOutput.  If you want to do something
	// different, subclass Interpreter and override this method.
	// 
	// <param name="message">error message</param>
	protected: inline virtual void ReportError(String message) const;
}; // end of struct Interpreter

// INLINE METHODS

inline InterpreterStorage* Interpreter::get() const { return static_cast<InterpreterStorage*>(storage.get()); }
inline TextOutputMethod& Interpreter::standardOutput() const { return get()->standardOutput; }
inline void Interpreter::set_standardOutput(TextOutputMethod _v) const { get()->standardOutput = _v; }
inline TextOutputMethod& Interpreter::implicitOutput() const { return get()->implicitOutput; }
inline void Interpreter::set_implicitOutput(TextOutputMethod _v) const { get()->implicitOutput = _v; }
inline TextOutputMethod& Interpreter::errorOutput() const { return get()->errorOutput; }
inline void Interpreter::set_errorOutput(TextOutputMethod _v) const { get()->errorOutput = _v; }
inline object Interpreter::hostData() const { return get()->hostData; }
inline void Interpreter::set_hostData(object _v) const { get()->hostData = _v; }
inline VM& Interpreter::vm() const { return get()->vm; }
inline void Interpreter::set_vm(VM _v) const { get()->vm = _v; }
inline String& Interpreter::SourceFile() const { return get()->SourceFile; }
inline void Interpreter::set_SourceFile(String _v) const { get()->SourceFile = _v; }
inline Int32 Interpreter::MaxCallDepth() const { return get()->MaxCallDepth; }
inline void Interpreter::set_MaxCallDepth(Int32 _v) const { get()->MaxCallDepth = _v; }
inline Int64 Interpreter::MemoryLimit() const { return get()->MemoryLimit; }
inline void Interpreter::set_MemoryLimit(Int64 _v) const { get()->MemoryLimit = _v; }
inline IntrinsicSet& Interpreter::Intrinsics() const { return get()->Intrinsics; }
inline void Interpreter::set_Intrinsics(IntrinsicSet _v) const { get()->Intrinsics = _v; }
inline String& Interpreter::source() const { return get()->source; }
inline void Interpreter::set_source(String _v) const { get()->source = _v; }
inline Parser& Interpreter::parser() const { return get()->parser; }
inline void Interpreter::set_parser(Parser _v) const { get()->parser = _v; }
inline List<FuncDef>& Interpreter::compiledFunctions() const { return get()->compiledFunctions; }
inline void Interpreter::set_compiledFunctions(List<FuncDef> _v) const { get()->compiledFunctions = _v; }
inline CompiledProgram& Interpreter::_program() const { return get()->_program; }
inline void Interpreter::set__program(CompiledProgram _v) const { get()->_program = _v; }
inline Boolean Interpreter::_ownsProgram() const { return get()->_ownsProgram; }
inline void Interpreter::set__ownsProgram(Boolean _v) const { get()->_ownsProgram = _v; }
inline Value Interpreter::Error() const { return get()->Error; }
inline void Interpreter::set_Error(Value _v) const { get()->Error = _v; }
inline Value Interpreter::lastImplicitResult() const { return get()->lastImplicitResult; }
inline void Interpreter::set_lastImplicitResult(Value _v) const { get()->lastImplicitResult = _v; }
inline String& Interpreter::_pendingSource() const { return get()->_pendingSource; } // accumulated REPL lines so far
inline void Interpreter::set__pendingSource(String _v) const { get()->_pendingSource = _v; } // accumulated REPL lines so far
inline Boolean Interpreter::_replHasImplicitOutput() const { return get()->_replHasImplicitOutput; } // does the current REPL run end in a bare expression?
inline void Interpreter::set__replHasImplicitOutput(Boolean _v) const { get()->_replHasImplicitOutput = _v; } // does the current REPL run end in a bare expression?
inline Globals& Interpreter::_globals() const { return get()->_globals; }
inline void Interpreter::set__globals(Globals _v) const { get()->_globals = _v; }
inline void Interpreter::Init(String _source,TextOutputMethod _standardOutput,TextOutputMethod _errorOutput) const { return get()->Init(_source, _standardOutput, _errorOutput); }
inline Globals Interpreter::GetGlobals() const { return get()->GetGlobals(); }
inline void Interpreter::ClearGlobals() const { return get()->ClearGlobals(); }
inline void Interpreter::ReleaseGlobals() const { return get()->ReleaseGlobals(); }
inline void Interpreter::Stop() const { return get()->Stop(); }
inline void Interpreter::Reset(String _source) const { return get()->Reset(_source); }
inline void Interpreter::ResetPreservingGlobals(String _source) const { return get()->ResetPreservingGlobals(_source); }
inline void Interpreter::Reset(List<FuncDef> functions) const { return get()->Reset(functions); }
inline void Interpreter::Reset(CompiledProgram program) const { return get()->Reset(program); }
inline void Interpreter::DropProgram() const { return get()->DropProgram(); }
inline void Interpreter::StartVM() const { return get()->StartVM(); }
inline void Interpreter::ConfigureVM() const { return get()->ConfigureVM(); }
inline void Interpreter::Compile() const { return get()->Compile(); }
inline Value Interpreter::RunFunction(Value funcRef,List<Value> args) const { return get()->RunFunction(funcRef, args); }
inline void Interpreter::Restart() const { return get()->Restart(); }
inline void Interpreter::RunUntilDone(double timeLimit,bool returnEarly) const { return get()->RunUntilDone(timeLimit, returnEarly); }
inline double Interpreter::TimeLeft(double startTime,double timeLimit) const { return get()->TimeLeft(startTime, timeLimit); }
inline void Interpreter::Step() const { return get()->Step(); }
inline void Interpreter::REPL(String sourceLine,double timeLimit) const { return get()->REPL(sourceLine, timeLimit); }
inline void Interpreter::ContinueREPL(double timeLimit) const { return get()->ContinueREPL(timeLimit); }
inline void Interpreter::RunREPLSlice(double timeLimit) const { return get()->RunREPLSlice(timeLimit); }
inline bool Interpreter::Running() const { return get()->Running(); }
inline bool Interpreter::Done() const { return get()->Done(); }
inline bool Interpreter::ExitRequested() const { return get()->ExitRequested(); }
inline Int32 Interpreter::ExitCode() const { return get()->ExitCode(); }
inline bool Interpreter::NeedMoreInput() const { return get()->NeedMoreInput(); }
inline Value Interpreter::GetGlobalValue(String varName) const { return get()->GetGlobalValue(varName); }
inline void Interpreter::SetGlobalValue(String varName,Value value) const { return get()->SetGlobalValue(varName, value); }
inline void Interpreter::ReportError(Value error) const { return get()->ReportError(error); }
inline void Interpreter::ReportError(String message) const { return get()->ReportError(message); }

} // end of namespace MiniScript
