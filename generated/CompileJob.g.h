// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompileJob.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// CompileJob.cs
// Compiling a program or module in slices, a few lines at a time, so that a
// host can compile a large script without a long pause.

#include "value.h"
#include "FuncDef.g.h"
#include "Parser.g.h"
#include "CodeEmitter.g.h"
#include "CodeGenerator.g.h"
#include "CompiledProgram.g.h"

namespace MiniScript {

// DECLARATIONS

class CompileJobStorage : public std::enable_shared_from_this<CompileJobStorage> {
	friend struct CompileJob;
	public: Value Error = Value::Null;
	private: Parser _parser;
	private: BytecodeEmitter _emitter;
	private: CodeGenerator _generator;
	private: String _funcName; // name for @main ("@main", or a module's file name)
	private: Boolean _done = Boolean(false);
	private: List<FuncDef> _functions; // the result, once done without error
	private: CompiledProgram _program; // made by the first call to Program
	private: Value _root = Value::Null;
	// The error that stopped the compile (a parse or compile error), or null.
	// Set only once Done.

	// The GC root: a funcref to @main as it is being built, through whose
	// constants everything compiled so far is reachable.  Null once released.

	// Begin compiling the given source.  fileName is what error messages and
	// stack traces call it ("" if none).  asImport: compile a module for
	// import, whose @main returns its top-level locals (as CompileModule
	// does), rather than a program (as CompileProgram does).
	public: CompileJobStorage(String source, String fileName, Boolean asImport);
	public: ~CompileJobStorage() { Release(); }

	// Compile the next slice: top-level statements until at least lineBudget
	// source lines have been covered (blank lines and comments included), or
	// the source is used up.  Always does at least one statement.  Returns
	// true when the job is done (successfully or not), false if there is more
	// to do.  Calling it again once done does nothing and returns true.
	public: Boolean Step(Int32 lineBudget);

	// Wrap up after the last statement: decide on the result or the error.
	private: void Finish();

	// Return whether the job is finished (successfully or not).
	public: Boolean Done();

	// The compiled program, once Done, or null if the job is not done or had
	// an error (see Error), or was released before it was done.  The first
	// call makes the CompiledProgram, which from then on keeps the program
	// alive itself (see CompiledProgram), and releases the job's own hold on
	// it; later calls return the same CompiledProgram.  For a job begun with
	// asImport, this is a module for VM.ManuallyPushCall, as from
	// Interpreter.CompileModule.
	public: CompiledProgram Program();

	// The compiled functions ([0] being @main), once Done, or null if the job
	// is not done or had an error.  Unlike Program, this does not keep them
	// alive past the job's own hold on them, which ends when you call Release
	// or Program (or in C++, when the job goes away).
	public: List<FuncDef> Functions();

	// Stop keeping what this job has compiled alive.  If the job is not done,
	// it is abandoned: Step does nothing more, and there will be no result.
	// Safe to call more than once.
	public: void Release();
}; // end of class CompileJobStorage

// CompileJob: the compilation of one source file, done a slice at a time.
// Each call to Step parses and compiles top-level statements until it has
// covered a given number of source lines, then returns, so the host can do
// other work (run VMs, answer a request, draw a frame) before the next call:
//     CompileJob job = new CompileJob(source, "big.ms", false);
//     while (!job.Step(500)) { /* other work */ }
//     CompiledProgram program = job.Program();   // null on an error; see Error
// The smallest slice is one top-level statement, so a single statement that
// spans many lines (a long function, say) is compiled in one Step all the same.
// Interpreter.CompileProgram, CompileModule and CompileToFunc do the same work
// in one go.  The result is exactly the same either way.
// While it runs, and once it is done until you take the result with Program,
// the job keeps what it has compiled alive (its constants are GC values, and
// VMs may collect garbage between Steps).  To abandon a job, call Release.
// In C++ that also happens when the last reference to the job goes away;
// in C#, call Release (or Program) yourself.
struct CompileJob {
	friend class CompileJobStorage;
	protected: std::shared_ptr<CompileJobStorage> storage;
  public:
	CompileJob(std::shared_ptr<CompileJobStorage> stor) : storage(stor) {}
	CompileJob() : storage(nullptr) {}
	CompileJob(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const CompileJob& inst) { return inst.storage == nullptr; }
	private: CompileJobStorage* get() const;

	public: Value Error() const;
	public: void set_Error(Value _v) const;
	private: Parser& _parser() const;
	private: void set__parser(Parser _v) const;
	private: BytecodeEmitter& _emitter() const;
	private: void set__emitter(BytecodeEmitter _v) const;
	private: CodeGenerator& _generator() const;
	private: void set__generator(CodeGenerator _v) const;
	private: String& _funcName() const; // name for @main ("@main", or a module's file name)
	private: void set__funcName(String _v) const; // name for @main ("@main", or a module's file name)
	private: Boolean _done() const;
	private: void set__done(Boolean _v) const;
	private: List<FuncDef>& _functions() const; // the result, once done without error
	private: void set__functions(List<FuncDef> _v) const; // the result, once done without error
	private: CompiledProgram& _program() const; // made by the first call to Program
	private: void set__program(CompiledProgram _v) const; // made by the first call to Program
	private: Value _root() const;
	private: void set__root(Value _v) const;
	public: CompileJob(CompileJobStorage* p) : storage(p ? p->shared_from_this() : nullptr) {}
	// The error that stopped the compile (a parse or compile error), or null.
	// Set only once Done.

	// The GC root: a funcref to @main as it is being built, through whose
	// constants everything compiled so far is reachable.  Null once released.

	// Begin compiling the given source.  fileName is what error messages and
	// stack traces call it ("" if none).  asImport: compile a module for
	// import, whose @main returns its top-level locals (as CompileModule
	// does), rather than a program (as CompileProgram does).
	public: static CompileJob New(String source, String fileName, Boolean asImport) {
		return CompileJob(std::make_shared<CompileJobStorage>(source, fileName, asImport));
	}

	// Compile the next slice: top-level statements until at least lineBudget
	// source lines have been covered (blank lines and comments included), or
	// the source is used up.  Always does at least one statement.  Returns
	// true when the job is done (successfully or not), false if there is more
	// to do.  Calling it again once done does nothing and returns true.
	public: inline Boolean Step(Int32 lineBudget) const;

	// Wrap up after the last statement: decide on the result or the error.
	private: inline void Finish() const;

	// Return whether the job is finished (successfully or not).
	public: inline Boolean Done() const;

	// The compiled program, once Done, or null if the job is not done or had
	// an error (see Error), or was released before it was done.  The first
	// call makes the CompiledProgram, which from then on keeps the program
	// alive itself (see CompiledProgram), and releases the job's own hold on
	// it; later calls return the same CompiledProgram.  For a job begun with
	// asImport, this is a module for VM.ManuallyPushCall, as from
	// Interpreter.CompileModule.
	public: inline CompiledProgram Program() const;

	// The compiled functions ([0] being @main), once Done, or null if the job
	// is not done or had an error.  Unlike Program, this does not keep them
	// alive past the job's own hold on them, which ends when you call Release
	// or Program (or in C++, when the job goes away).
	public: inline List<FuncDef> Functions() const;

	// Stop keeping what this job has compiled alive.  If the job is not done,
	// it is abandoned: Step does nothing more, and there will be no result.
	// Safe to call more than once.
	public: inline void Release() const;
}; // end of struct CompileJob

// INLINE METHODS

inline CompileJobStorage* CompileJob::get() const { return static_cast<CompileJobStorage*>(storage.get()); }
inline Value CompileJob::Error() const { return get()->Error; }
inline void CompileJob::set_Error(Value _v) const { get()->Error = _v; }
inline Parser& CompileJob::_parser() const { return get()->_parser; }
inline void CompileJob::set__parser(Parser _v) const { get()->_parser = _v; }
inline BytecodeEmitter& CompileJob::_emitter() const { return get()->_emitter; }
inline void CompileJob::set__emitter(BytecodeEmitter _v) const { get()->_emitter = _v; }
inline CodeGenerator& CompileJob::_generator() const { return get()->_generator; }
inline void CompileJob::set__generator(CodeGenerator _v) const { get()->_generator = _v; }
inline String& CompileJob::_funcName() const { return get()->_funcName; } // name for @main ("@main", or a module's file name)
inline void CompileJob::set__funcName(String _v) const { get()->_funcName = _v; } // name for @main ("@main", or a module's file name)
inline Boolean CompileJob::_done() const { return get()->_done; }
inline void CompileJob::set__done(Boolean _v) const { get()->_done = _v; }
inline List<FuncDef>& CompileJob::_functions() const { return get()->_functions; } // the result, once done without error
inline void CompileJob::set__functions(List<FuncDef> _v) const { get()->_functions = _v; } // the result, once done without error
inline CompiledProgram& CompileJob::_program() const { return get()->_program; } // made by the first call to Program
inline void CompileJob::set__program(CompiledProgram _v) const { get()->_program = _v; } // made by the first call to Program
inline Value CompileJob::_root() const { return get()->_root; }
inline void CompileJob::set__root(Value _v) const { get()->_root = _v; }
inline Boolean CompileJob::Step(Int32 lineBudget) const { return get()->Step(lineBudget); }
inline void CompileJob::Finish() const { return get()->Finish(); }
inline Boolean CompileJob::Done() const { return get()->Done(); }
inline CompiledProgram CompileJob::Program() const { return get()->Program(); }
inline List<FuncDef> CompileJob::Functions() const { return get()->Functions(); }
inline void CompileJob::Release() const { return get()->Release(); }

} // end of namespace MiniScript
