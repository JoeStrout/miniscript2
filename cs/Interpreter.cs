// Interpreter.cs
//
// The Interpreter class is the main interface to the MiniScript system.
// You give it some MiniScript source code, and tell it where to send its
// output (via delegate functions called TextOutputMethod).  Then you typically
// call RunUntilDone, which returns when either the script has stopped or the
// given timeout has passed.

using System;
using System.Collections.Generic;
// H: #include "IntrinsicAPI.g.h"
// H: #include "VM.g.h"
// H: #include "Parser.g.h"
// H: #include "AST.g.h"
// H: #include "IOHelper.g.h"
// H: #include "Bytecode.g.h"
// H: #include "CodeGenerator.g.h"
// H: #include "CompiledProgram.g.h"
// CPP: #include "StringUtils.g.h"
// CPP: #include "GCManager.g.h"
// CPP: #include "CS_value_util.h"
// CPP: #include "CoreIntrinsics.g.h"

namespace MiniScript {

// H: typedef void* object;

// 
// Interpreter: an object that contains and runs one MiniScript script.
// 
public class Interpreter {

	// 
	// standardOutput: receives the output of the "print" intrinsic.
	// 
	public TextOutputMethod standardOutput;
	
	// 
	// implicitOutput: receives the value of expressions entered when
	// in REPL mode.  If you're not using the REPL() method, you can
	// safely ignore this.
	// 
	public TextOutputMethod implicitOutput = null;

	// 
	// errorOutput: receives error messages from the compiler or runtime.
	// (This happens via the ReportError method, which is virtual; so if you
	// want to catch the actual errors differently, you can subclass
	// Interpreter and override that method.)
	// 
	public TextOutputMethod errorOutput;

	// 
	// hostData is just a convenient place for you to attach some arbitrary
	// data to the interpreter.  It gets passed through to the context object,
	// so you can access it inside your custom intrinsic functions.  Use it
	// for whatever you like (or don't, if you don't feel the need).
	// 
	public object hostData = null;

	// 
	// done: returns true when we don't have a virtual machine, or we do have
	// one and it is done (has reached the end of its code).
	// 
	public bool done {
		get { return vm == null || !vm.IsRunning; }
	}

	// 
	// vm: the virtual machine this interpreter is running.  Most applications
	// will not need to use this, but it's provided for advanced users.
	// 
	public VM vm;

	// 
	// SourceFile: the name of the file this interpreter loaded (e.g. "myScript.ms"),
	// or empty string for source provided directly as a string.
	// Used to populate FuncDef.FileName for stack traces.
	// 
	public String SourceFile = "";

	// 
	// MaxCallDepth: the maximum depth of script function calls before a
	// "Call stack overflow" error.  The call stack grows as needed up to this
	// limit, which is mainly a guard against runaway recursion.  This is
	// applied to the VM whenever one is created (on compile/reset); to change
	// the limit of an already-running program, call vm.SetMaxCallDepth as well.
	// (Default matches VM.DefaultMaxCallDepth.)
	// 
	public Int32 MaxCallDepth = 100000;

	// MemoryLimit: the most memory, in estimated bytes, that the program may
	// use before it stops with an "out of memory" runtime error; 0 for no
	// limit.  Applied to each VM this interpreter creates; to change the limit
	// of an already-running program, set vm.MemoryLimit as well.  See
	// VM.MemoryLimit.
	public Int64 MemoryLimit = 0;

	// Intrinsics: the intrinsics the program has -- what its code can reach
	// by name (see IntrinsicSet); null for every registered intrinsic.  Applied
	// to each VM this interpreter creates (freezing the set); to change an
	// already-running program's, call vm.SetIntrinsics as well.
	public IntrinsicSet Intrinsics = null;

	protected String source;
	protected Parser parser;
	protected List<FuncDef> compiledFunctions;

	// The program being run, when we have one (not in REPL mode, nor after
	// Reset(List<FuncDef>)), which keeps compiledFunctions' constants alive for
	// Restart.  _ownsProgram is true when we compiled it ourselves, so it's ours
	// to release; a program the host handed us may be shared with other
	// interpreters, so the host releases that one.
	private CompiledProgram _program;
	private Boolean _ownsProgram;

	// 
	// The most recent compiler or runtime error, as an error Value, or Value.Null
	// if there is no error.  Host code can inspect this (and its __isa chain)
	// to distinguish error types.
	// 
	public Value Error;

	// 
	// The Value produced by the last complete REPL interaction that had implicit
	// output (a bare expression as the last statement), or Value.Null otherwise.
	// Updated when each REPL run finishes (in REPL or ContinueREPL).  Host code (e.g. the
	// REPL loop in App.cs) reads this to push it into the _out history list.
	// 
	public Value lastImplicitResult = Value.Null;

	// REPL state
	private String _pendingSource;       // accumulated REPL lines so far
	private Boolean _replHasImplicitOutput;  // does the current REPL run end in a bare expression?

	// This interpreter's global namespace.  Created on demand and then kept for
	// the life of the interpreter unless Reset replaces it, so it is stable across
	// REPL lines, across a program ending, and across chaining to a new program.
	// Handed to each VM at Reset.  See notes/GLOBALS.md.
	private Globals _globals;

	// H_WRAPPER: public: Interpreter(InterpreterStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}  
  
	// 
	// Constructor taking some MiniScript source code, and the output delegates.
	// 
	public Interpreter(String source=null, TextOutputMethod standardOutput=null, TextOutputMethod errorOutput=null) {
		Init(source, standardOutput, errorOutput);
	}
	
	private void Init(String _source, TextOutputMethod _standardOutput, TextOutputMethod _errorOutput) {
		source = _source;
		if (_standardOutput == null) {
			_standardOutput = (s, eol) => IOHelper.Print(s); // CPP: _standardOutput = [](String s, Boolean) { IOHelper::Print(s); };
		}
		if (errorOutput == null) errorOutput = _standardOutput;
		standardOutput = _standardOutput;
		errorOutput = _errorOutput;
		Error = Value.Null;
		_globals = null;
	}

	//
	// This interpreter's global namespace, created if it does not exist yet.
	// Available before the first compile, which is what lets a host seed globals
	// (and read them back) without any program having run -- the job the REPL("")
	// bootstrap used to do.
	//
	public Globals GetGlobals() {
		if (_globals == null) _globals = Globals.Create();
		return _globals;
	}

	//
	// Discard every global, in place, along with this program's PerProgram values
	// (including any changes made to the built-in type maps `list`, `string`,
	// etc.), which are rebuilt fresh on next use.  The namespace object and its slot numbering
	// survive, so this takes effect immediately for code that is already running --
	// including the rest of the statement that asked for it, which is what the
	// `reset` intrinsic needs.
	//
	public void ClearGlobals() {
		if (_globals != null) {
			_globals.Clear();
			_globals.ResetPerProgramValues();
		}
	}

	// 
	// Constructor taking source code in the form of a list of strings.
	// 
	public Interpreter(List<String> sourceList, TextOutputMethod standardOutput=null, TextOutputMethod errorOutput=null) {
		String source = String.Join("\n", sourceList);
		Init(source, standardOutput, errorOutput);
	}
	
	//*** BEGIN CS_ONLY ***
	// 
	// Constructor taking source code in the form of a string array.
	// 
	public Interpreter(String[] sourceArray, TextOutputMethod standardOutput=null, TextOutputMethod errorOutput=null) {
		String source = String.Join("\n", sourceArray);
		Init(source, standardOutput, errorOutput);
	}
	//*** END CS_ONLY ***
	
	// H: public: virtual ~InterpreterStorage() { ReleaseGlobals(); }

	//
	// Drop this interpreter's global namespace, releasing the GC root its map
	// holds.  Called by Reset (a new program gets a new namespace) and by the
	// C++ destructor, so an interpreter discarded without a Reset does not leave
	// its globals -- and everything reachable from them -- rooted forever.
	//
	private void ReleaseGlobals() {
		if (_globals != null) {
			_globals.Release();
			_globals = null;
		}
	}

	// H_WRAPPER: public: InterpreterStorage* get_storage() const { return storage.get(); }

	// 
	// Stop the virtual machine, and jump to the end of the program code.
	// Also reset the parser, in case it's stuck waiting for a block ender.
	// 
	public void Stop() {
		if (vm != null) vm.Stop();
		_pendingSource = null;	// discard any partial REPL input
	}

	// 
	// Reset the interpreter with the given source code.
	// 
	public void Reset(String _source="") {
		source = _source;
		parser = null;
		vm = null;
		DropProgram();
		Error = Value.Null;
		// A new program gets a new namespace.  Releasing the old one drops the GC
		// root its map holds; anything still referring to it (a function compiled
		// by the old program and handed to a host, say) keeps it alive normally.
		ReleaseGlobals();
	}

	//
	// Reset the interpreter with the given source code and compile it, but keep
	// the current program's global variables, so the new program starts with
	// those globals already defined.  This is what a "chain to another script"
	// intrinsic (`run`) needs: the outgoing script's state stays available, and
	// any global the new script assigns simply overwrites the inherited value.
	// Functions carried over keep working too, since a top-level function's
	// closure captures this very namespace.
	//
	// This is now just Reset without the part that drops the namespace: the
	// globals were never bound to the outgoing program's registers, so there is
	// nothing to gather off them and nothing to rebind.
	//
	// The outgoing VM is stopped, which matters when (as with `run`) this is
	// called from an intrinsic: we are then inside that VM's own Run loop, and
	// replacing this.vm does not stop it -- without the Stop it would carry on
	// executing the rest of the abandoned program after the intrinsic returns.
	//
	public void ResetPreservingGlobals(String _source="") {
		if (vm != null) vm.Stop();
		Globals keptGlobals = GetGlobals();
		_globals = null;         // hide it from Reset, which Releases what it finds
		Reset(_source);
		_globals = keptGlobals;  // still rooted, since Reset never saw it
		Compile();
	}

	// 
	// Reset the interpreter with pre-compiled functions (e.g. from an assembler).
	// The list must contain a FuncDef named "@main".
	// 
	// Unlike Reset(CompiledProgram), nothing here keeps the functions'
	// constants alive between runs; see CompiledProgram.
	// 
	public void Reset(List<FuncDef> functions) {
		source = null;
		parser = null;
		DropProgram();
		compiledFunctions = functions;
		Error = Value.Null;

		// A new program gets a new namespace, as in Reset(String).
		ReleaseGlobals();
		StartVM();
	}

	// 
	// Reset the interpreter to run a program from CompileProgram, with a fresh
	// global namespace.  The same program may be run by any number of
	// interpreters; this one keeps it alive while it holds it, but never
	// releases it (that's up to whoever compiled it).
	// 
	public void Reset(CompiledProgram program) {
		source = null;
		parser = null;
		DropProgram();
		_program = program;
		_ownsProgram = false;
		compiledFunctions = program.Functions;
		Error = Value.Null;
		ReleaseGlobals();
		StartVM();
	}

	// Forget the current program, releasing it if it's ours.
	private void DropProgram() {
		if (_program != null && _ownsProgram) _program.Release();
		_program = null;
		_ownsProgram = false;
		compiledFunctions = null;
	}

	// Create and configure a VM to run compiledFunctions in this interpreter's
	// namespace -- which already holds anything a host seeded, or (via
	// ResetPreservingGlobals) the outgoing program's globals.
	private void StartVM() {
		vm = new VM();
		ConfigureVM();
		vm.Reset(compiledFunctions, GetGlobals());
	}

	// Apply this interpreter's settings to its VM.
	private void ConfigureVM() {
		vm.SetInterpreter(this);
		vm.SetMaxCallDepth(MaxCallDepth);
		vm.MemoryLimit = MemoryLimit;
		vm.SetIntrinsics(Intrinsics);
	}

	// 
	// Compile our source code, if we haven't already done so, so that we are
	// either ready to run, or generate compiler errors (reported via errorOutput).
	// 
	public void Compile() {
		if (vm != null) return;		// already compiled

		Error = Value.Null;
		Value err;
		CompiledProgram program = CompileProgram(source, SourceFile, out err);
		if (program == null) {
			Error = err;
			ReportError(Error);
			return;
		}
		DropProgram();
		_program = program;
		_ownsProgram = true;
		compiledFunctions = program.Functions;
		StartVM();
	}

	// The parse -> simplify -> code-generate pipeline, for a whole program
	// (asImport false) or a module to import (asImport true).  Returns the
	// functions, [0] being the entry point; or null on an error, which goes in
	// `error` (Value.Null on success).
	private static List<FuncDef> CompileSource(String source, String fileName, Boolean asImport, out Value error) {
		error = Value.Null;
		if (source == null) source = "";
		Parser parser = new Parser();
		parser.Init(source, fileName);
		List<ASTNode> statements = parser.ParseProgram();
		parser.RequireComplete();   // no more input is coming; this is not a REPL
		if (parser.HadError()) {
			error = parser.Error;
			return null;
		}
		// Simplify AST (constant folding, etc.)
		for (Int32 i = 0; i < statements.Count; i++) {
			statements[i] = statements[i].Simplify();
		}
		BytecodeEmitter emitter = new BytecodeEmitter();
		CodeGenerator generator = new CodeGenerator(emitter);
		generator.FileName = fileName;
		List<FuncDef> functions;
		if (asImport) {
			functions = generator.CompileImport(statements, fileName);
		} else {
			generator.CompileProgram(statements, "@main");
			functions = generator.GetFunctions();
		}
		if (!generator.Error.IsNull()) {
			error = generator.Error;
			return null;
		}
		if (functions.Count == 0) return null;
		return functions;
	}

	//
	// Compile a program, for running (now or later, once or many times) in
	// any number of interpreters via Reset(CompiledProgram).  `fileName` is
	// what stack traces and error messages call the source ("" if none).
	// On a parse or compile error, returns null and sets `error` to the
	// error Value (Value.Null on success).  See CompiledProgram for how long
	// the result stays valid.
	//
	public static CompiledProgram CompileProgram(String source, String fileName, out Value error) {
		List<FuncDef> functions = CompileSource(source, fileName, false, out error);
		if (functions == null) return null;
		return new CompiledProgram(functions);
	}

	//
	// Compile a module for import, like CompileToFunc, but as a CompiledProgram
	// that keeps it alive (see CompiledProgram), for a host that caches modules.
	// Its MainFunction() is the module's @main, for VM.ManuallyPushCall.
	//
	public static CompiledProgram CompileModule(String source, String fileName, out Value error) {
		List<FuncDef> functions = CompileSource(source, fileName, true, out error);
		if (functions == null) return null;
		return new CompiledProgram(functions);
	}

	//
	// Compile a standalone chunk of source (e.g. an imported module) to a
	// runnable FuncDef, without touching this interpreter's own VM.  This wraps
	// the parse -> simplify -> code-generate pipeline that `import`-style
	// intrinsics need, so hosts (and our own ShellIntrinsics) don't have to
	// open-code it.  The returned FuncDef is the module's "@main"; nested
	// functions are embedded in it, so it can be handed straight to
	// VM.ManuallyPushCall.  On a parse or compile error, returns a null FuncDef
	// and sets `error` to the error Value (Value.Null on success).
	//
	// Nothing roots the result: run it right away, or use CompileModule.
	//
	public static FuncDef CompileToFunc(String source, String fileName, out Value error) {
		List<FuncDef> functions = CompileSource(source, fileName, true, out error);
		if (functions == null) return null;
		return functions[0];   // the module's @main
	}

	//
	// Synchronously call a MiniScript function value with the given arguments,
	// running the VM re-entrantly to completion, and return its result.  This is
	// the host-facing entry point for calling back into MiniScript from native
	// code (e.g. raylib's file-I/O and trace-log callback hooks): it is safe to
	// call from inside an intrinsic or C callback, where the host needs a result
	// immediately and cannot unwind the VM.  Returns Value.Null if there is no VM.
	//
	public Value RunFunction(Value funcRef, List<Value> args) {
		if (vm == null) return Value.Null;
		return vm.RunFunction(funcRef, args);
	}

	//
	// Reset the virtual machine to the beginning of the code.  Note that this
	// does *not* recompile; it simply resets the VM with the same functions.
	// Useful in cases where you have a short script you want to run over and
	// over, without recompiling every time.
	// 
	public void Restart() {
		if (vm != null && compiledFunctions != null) {
			Error = Value.Null;
			vm.Reset(compiledFunctions);
		}
	}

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
	//
	// <param name="timeLimit">maximum amount of time to run before returning, in seconds</param>
	// <param name="returnEarly">if true, return as soon as the VM yields</param>
	public void RunUntilDone(double timeLimit=60, bool returnEarly=true) {
		if (vm == null) {
			Compile();
			if (vm == null) return;		// (must have been some error)
		}
		double startTime = vm.ElapsedTime();
		vm.yielding = false;
		while (vm.IsRunning) {
			if (vm.ElapsedTime() - startTime > timeLimit) break;	// time's up for now
			vm.Run(0, TimeLeft(startTime, timeLimit));
			if (!vm.Error.IsNull()) {
				// (No collection here; the script is over anyway.)
				Error = vm.Error;
				ReportError(Error);
				Stop();
				return;
			}
			if (vm.yielding) {
				if (returnEarly) break;		// waiting for something
				vm.yielding = false;		// caller wants us to keep going
			}
		}
		GCManager.MaybeCollect(false);
	}

	// What remains of a time slice that began at startTime (by vm.ElapsedTime)
	// and may last timeLimit seconds, for vm.Run's time limit.  vm.Run reads a
	// time limit of 0 as none, so this never returns less than a microsecond:
	// a slice that is already used up still runs a little, as it always has.
	private double TimeLeft(double startTime, double timeLimit) {
		double left = timeLimit - (vm.ElapsedTime() - startTime);
		if (left < 0.000001) left = 0.000001;
		return left;
	}

	// 
	// Run one step (small batch) of the virtual machine.  This method is not
	// very useful except in special cases; usually you will use RunUntilDone instead.
	// 
	public void Step() {
		Compile();
		if (vm == null) return;
		vm.Run(1);
		if (!vm.Error.IsNull()) {
			Error = vm.Error;
			ReportError(Error);
			Stop();
		}
	}

	// 
	// Read Eval Print Loop.  Run the given source until it either terminates,
	// or hits the given time limit, or yields.  When it terminates, if we have new
	// implicit output, print that to the implicitOutput stream.  If it is still
	// Running() when this returns, call ContinueREPL to carry on with it.
	// 
	// <param name="sourceLine">line of source code to parse and run</param>
	// <param name="timeLimit">time limit in seconds</param>
	public void REPL(String sourceLine, double timeLimit=60) {
		if (sourceLine == null) sourceLine = "";

		// Accumulate source lines
		if (_pendingSource == null) {
			_pendingSource = sourceLine;
		} else {
			_pendingSource = _pendingSource + "\n" + sourceLine;
		}

		// Try to parse
		Error = Value.Null;
		if (parser == null) parser = new Parser();
		parser.Init(_pendingSource);
		List<ASTNode> statements = parser.ParseProgram();

		// If parser needs more input, return and wait for next line
		if (parser.NeedMoreInput()) return;

		// If there were parse errors, report and reset
		if (parser.HadError()) {
			Error = parser.Error;
			ReportError(Error);
			_pendingSource = null;
			return;
		}

		// Nothing to do if there are no statements.  (This used to make an
		// exception for REPL("") with no VM yet, because seeding globals needed a
		// compile to have created somewhere to put them.  SetGlobalValue now works
		// before the first compile, so that bootstrap is gone.)
		if (statements.Count == 0) {
			_pendingSource = null;
			return;
		}

		// Simplify AST
		for (Int32 i = 0; i < statements.Count; i++) {
			statements[i] = statements[i].Simplify();
		}

		// Detect implicit output: last statement is a bare expression
		// (not an assignment, block statement, break, continue, or return)
		Boolean hasImplicitOutput = false;
		if (statements.Count > 0) {
			ASTNode lastStmt = statements[statements.Count - 1];
			hasImplicitOutput = !lastStmt.IsStatement();
		}

		// Compile to bytecode.  Each REPL line is its own @main; previously
		// defined functions are reached as funcref values in the globals table.
		BytecodeEmitter emitter = new BytecodeEmitter();
		CodeGenerator generator = new CodeGenerator(emitter);
		generator.CompileProgram(statements, "@main");

		if (!generator.Error.IsNull()) {
			Error = generator.Error;
			ReportError(Error);
			_pendingSource = null;
			return;
		}

		List<FuncDef> functions = generator.GetFunctions();

		// Debug: output the disassembly
		//foreach (String line in Disassembler.Disassemble(functions)) {
		//	IOHelper.Print(line);
		//}

		// Create/reset VM.  The namespace is the interpreter's, so it is the same
		// one every line -- there is no first-line special case, and nothing is
		// rebound onto the new @main's registers.
		if (vm == null) vm = new VM();
		ConfigureVM();
		vm.Reset(functions, GetGlobals());
		_pendingSource = null;
		_replHasImplicitOutput = hasImplicitOutput;
		lastImplicitResult = Value.Null;

		RunREPLSlice(timeLimit);
	}

	//
	// Continue a REPL run that was still going when REPL (or a previous
	// ContinueREPL) returned, because it yielded or hit the time limit.
	// Does nothing if there is no such run.
	//
	// <param name="timeLimit">time limit in seconds</param>
	public void ContinueREPL(double timeLimit=60) {
		if (vm == null || !vm.IsRunning) return;
		RunREPLSlice(timeLimit);
	}

	// Run the current REPL program until it ends, yields, or reaches the time
	// limit.  When it ends, update lastImplicitResult (and invoke implicitOutput).
	// Like RunUntilDone, each slice is one GC tick.
	private void RunREPLSlice(double timeLimit) {
		double startTime = vm.ElapsedTime();
		vm.yielding = false;
		while (vm.IsRunning && !vm.yielding) {
			if (vm.ElapsedTime() - startTime > timeLimit) break;	// time's up for now
			vm.Run(0, TimeLeft(startTime, timeLimit));
			if (!vm.Error.IsNull()) {
				Error = vm.Error;
				ReportError(Error);
				vm.Stop();
				return;		// (no implicit output after an error)
			}
		}
		// (Safe even when the program has just finished: its r0, read below,
		// is still on the register stack, which the VM's roots cover.)
		GCManager.MaybeCollect(false);
		if (vm.IsRunning) return;	// yielding or out of time; not done yet

		// Implicit output: if last statement was a bare expression, capture r0.
		if (_replHasImplicitOutput) {
			Value result = vm.GetStackValue(vm.BaseIndex);
			if (!result.IsNull()) {
				lastImplicitResult = result;
				if (implicitOutput != null) {
					// Pass the VM so that nested lists and maps assigned to globals
					// display by name, as in MiniScript 1.x (print and str do not).
					implicitOutput.Invoke(result.ToString(vm), true);
				}
			}
		}
	}

	// 
	// Report whether the virtual machine is still running, that is,
	// whether it has not yet reached the end of the program code.
	// 
	public bool Running() {
		return vm != null && vm.IsRunning;
	}

	//
	// Report whether the virtual machine is done, that is, whether we have no
	// virtual machine, or we have one and it has reached the end of its code.
	// This is the logical inverse of Running(), provided as a convenience (and
	// for parity with MiniScript 1.x, where host main loops commonly test Done).
	//
	public bool Done() {
		return !Running();
	}

	//
	// Report whether the program in this interpreter called `exit`, and with
	// what result code.  A host main loop polls this after running a slice to
	// decide whether to shut down; a host running a *child* interpreter (an
	// embedded REPL, say) can use it to tell a program that exited from one
	// that simply reached its end.  The state lives on the VM and is cleared
	// whenever a new program is compiled, so this describes the current run.
	//
	public bool ExitRequested() {
		return vm != null && vm.ExitRequested;
	}

	//
	// The result code passed to `exit`, or 0 if the program did not call it.
	//
	public Int32 ExitCode() {
		if (vm == null) return 0;
		return vm.ExitCode;
	}

	//
	// Return whether the parser needs more input, for example because we have
	// run out of source code in the middle of an "if" block.  This is typically
	// used with REPL for making an interactive console, so you can change the
	// prompt when more input is expected.
	// 
	public bool NeedMoreInput() {
		return _pendingSource != null && parser != null && parser.NeedMoreInput();
	}

	// 
	// Get a value from the global namespace of this interpreter.
	//
	// This and SetGlobalValue read and write the same slot, so they agree in every
	// mode.  Both work before the first compile, after the program has ended, and
	// at any call depth -- the namespace does not belong to a running program.
	//
	// <param name="varName">name of global variable to get</param>
	// <returns>Value of the named variable, or Value.Null if not found</returns>
	public Value GetGlobalValue(String varName) {
		Globals globals = GetGlobals();
		Int32 slot = globals.Find(Value.make_string(varName));
		if (slot < 0 || !globals.SlotIsAssigned(slot)) return Value.Null;
		return globals.ValueAtSlot(slot);
	}

	//
	// Set a value in the global namespace of this interpreter, creating the
	// global if it does not exist yet.  See GetGlobalValue.
	//
	// <param name="varName">name of global variable to set</param>
	// <param name="value">value to set</param>
	public void SetGlobalValue(String varName, Value value) {
		Globals globals = GetGlobals();
		globals.SetSlot(globals.Resolve(Value.make_string(varName)), value);
	}

	// 
	// Report an error value to the user via errorOutput.  The default
	// implementation formats the error message as a string and calls
	// ReportError(String).  Subclass and override to do something different
	// (e.g. inspect the error type or store it for later retrieval).
	// 
	// <param name="error">error Value to report</param>
	protected virtual void ReportError(Value error) {
		ReportError(ErrorTypes.DescribeError(error));
	}

	// 
	// Report a single error string to the user via errorOutput.  The default
	// implementation simply invokes errorOutput.  If you want to do something
	// different, subclass Interpreter and override this method.
	// 
	// <param name="message">error message</param>
	protected virtual void ReportError(String message) {
		if (errorOutput != null) errorOutput.Invoke(message, true);
	}
}

}
