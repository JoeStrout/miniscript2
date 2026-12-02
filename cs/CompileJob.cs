// CompileJob.cs
//
// Compiling a program or module in slices, a few lines at a time, so that a
// host can compile a large script without a long pause.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "FuncDef.g.h"
// H: #include "Parser.g.h"
// H: #include "CodeEmitter.g.h"
// H: #include "CodeGenerator.g.h"
// H: #include "CompiledProgram.g.h"
// CPP: #include "AST.g.h"
// CPP: #include "GCManager.g.h"

namespace MiniScript {

//
// CompileJob: the compilation of one source file, done a slice at a time.
// Each call to Step parses and compiles top-level statements until it has
// covered a given number of source lines, then returns, so the host can do
// other work (run VMs, answer a request, draw a frame) before the next call:
//
//     CompileJob job = new CompileJob(source, "big.ms", false);
//     while (!job.Step(500)) { /* other work */ }
//     CompiledProgram program = job.Program();   // null on an error; see Error
//
// The smallest slice is one top-level statement, so a single statement that
// spans many lines (a long function, say) is compiled in one Step all the same.
//
// Interpreter.CompileProgram, CompileModule and CompileToFunc do the same work
// in one go.  The result is exactly the same either way.
//
// While it runs, and once it is done until you take the result with Program,
// the job keeps what it has compiled alive (its constants are GC values, and
// VMs may collect garbage between Steps).  To abandon a job, call Release.
// In C++ that also happens when the last reference to the job goes away;
// in C#, call Release (or Program) yourself.
//
public class CompileJob {
	// The error that stopped the compile (a parse or compile error), or null.
	// Set only once Done.
	public Value Error = Value.Null;

	private Parser _parser;
	private BytecodeEmitter _emitter;
	private CodeGenerator _generator;
	private String _funcName;          // name for @main ("@main", or a module's file name)
	private Boolean _done = false;
	private List<FuncDef> _functions;  // the result, once done without error
	private CompiledProgram _program;  // made by the first call to Program

	// The GC root: a funcref to @main as it is being built, through whose
	// constants everything compiled so far is reachable.  Null once released.
	private Value _root = Value.Null;

	// H_WRAPPER: public: CompileJob(CompileJobStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}

	// Begin compiling the given source.  fileName is what error messages and
	// stack traces call it ("" if none).  asImport: compile a module for
	// import, whose @main returns its top-level locals (as CompileModule
	// does), rather than a program (as CompileProgram does).
	public CompileJob(String source, String fileName, Boolean asImport) {
		if (source == null) source = "";
		_parser = new Parser();
		_parser.Init(source, fileName);
		_emitter = new BytecodeEmitter();
		_generator = new CodeGenerator(_emitter);
		_generator.FileName = fileName;
		_generator.BeginTopLevel(asImport);
		if (asImport) {
			_funcName = fileName;
		} else {
			_funcName = "@main";
		}
		_root = Value.make_funcref(_emitter.PendingFunc, Value.Null);
		GCManager.AddRoot(_root);
	}

	// H: public: ~CompileJobStorage() { Release(); }

	// Compile the next slice: top-level statements until at least lineBudget
	// source lines have been covered (blank lines and comments included), or
	// the source is used up.  Always does at least one statement.  Returns
	// true when the job is done (successfully or not), false if there is more
	// to do.  Calling it again once done does nothing and returns true.
	public Boolean Step(Int32 lineBudget) {
		if (_done) return true;
		Int32 startLine = _parser.CurrentLine();
		while (!_parser.AtEnd()) {
			ASTNode statement = _parser.ParseTopLevelStatement();
			// On a parse error, stop: only the first error is reported anyway.
			if (_parser.HadError()) break;
			// After a compile error, parse the rest without compiling it, since a
			// parse error anywhere in the source takes precedence (see Finish).
			// A statement left unfinished at the end of the source (which the
			// parser does not report itself; see RequireComplete) is not compiled.
			if (statement != null && _generator.Error.IsNull() && !_parser.NeedMoreInput()) {
				_generator.CompileTopLevel(statement.Simplify());
			}
			if (!_parser.AtEnd() && _parser.CurrentLine() - startLine >= lineBudget) return false;
		}
		Finish();
		return true;
	}

	// Wrap up after the last statement: decide on the result or the error.
	private void Finish() {
		_parser.RequireComplete();   // no more input is coming; this is not a REPL
		if (_parser.HadError()) {
			Error = _parser.Error;
		} else {
			_generator.FinishTopLevel(_funcName);
			if (!_generator.Error.IsNull()) {
				Error = _generator.Error;
			} else {
				_functions = _generator.GetFunctions();
			}
		}
		_done = true;
		if (!Error.IsNull()) Release();   // nothing worth keeping
	}

	// Return whether the job is finished (successfully or not).
	public Boolean Done() {
		return _done;
	}

	//
	// The compiled program, once Done, or null if the job is not done or had
	// an error (see Error), or was released before it was done.  The first
	// call makes the CompiledProgram, which from then on keeps the program
	// alive itself (see CompiledProgram), and releases the job's own hold on
	// it; later calls return the same CompiledProgram.  For a job begun with
	// asImport, this is a module for VM.ManuallyPushCall, as from
	// Interpreter.CompileModule.
	//
	public CompiledProgram Program() {
		if (_program != null) return _program;
		if (!_done || _functions == null) return null;
		_program = new CompiledProgram(_functions);
		Release();
		return _program;
	}

	//
	// The compiled functions ([0] being @main), once Done, or null if the job
	// is not done or had an error.  Unlike Program, this does not keep them
	// alive past the job's own hold on them, which ends when you call Release
	// or Program (or in C++, when the job goes away).
	//
	public List<FuncDef> Functions() {
		if (!_done) return null;
		return _functions;
	}

	// Stop keeping what this job has compiled alive.  If the job is not done,
	// it is abandoned: Step does nothing more, and there will be no result.
	// Safe to call more than once.
	public void Release() {
		if (!_root.IsNull()) {
			GCManager.RemoveRoot(_root);
			_root = Value.Null;
		}
		if (!_done) {
			_done = true;
			_functions = null;
		}
	}
}

}
