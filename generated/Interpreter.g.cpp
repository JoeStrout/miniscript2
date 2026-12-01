// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Interpreter.cs

#include "Interpreter.g.h"
#include "StringUtils.g.h"
#include "GCManager.g.h"
#include "CS_value_util.h"
#include "CoreIntrinsics.g.h"

namespace MiniScript {

InterpreterStorage::InterpreterStorage(String source,TextOutputMethod standardOutput,TextOutputMethod errorOutput) {
	Init(source, standardOutput, errorOutput);
}
void InterpreterStorage::Init(String _source,TextOutputMethod _standardOutput,TextOutputMethod _errorOutput) {
	source = _source;
	if (IsNull(_standardOutput)) {
		_standardOutput = [](String s, Boolean) { IOHelper::Print(s); };
	}
	if (IsNull(errorOutput)) errorOutput = _standardOutput;
	standardOutput = _standardOutput;
	errorOutput = _errorOutput;
	Error = Value::Null;
	_globals = nullptr;
}
Globals InterpreterStorage::GetGlobals() {
	if (IsNull(_globals)) _globals = Globals::Create();
	return _globals;
}
void InterpreterStorage::ClearGlobals() {
	if (!IsNull(_globals)) {
		_globals.Clear();
		_globals.ResetPerProgramValues();
	}
}
InterpreterStorage::InterpreterStorage(List<String> sourceList,TextOutputMethod standardOutput,TextOutputMethod errorOutput) {
	String source = String::Join("\n", sourceList);
	Init(source, standardOutput, errorOutput);
}
void InterpreterStorage::ReleaseGlobals() {
	if (!IsNull(_globals)) {
		_globals.Release();
		_globals = nullptr;
	}
}
void InterpreterStorage::Stop() {
	if (!IsNull(vm)) vm.Stop();
	_pendingSource = nullptr;	// discard any partial REPL input
}
void InterpreterStorage::Reset(String _source) {
	source = _source;
	parser = nullptr;
	vm = nullptr;
	DropProgram();
	Error = Value::Null;
	// A new program gets a new namespace.  Releasing the old one drops the GC
	// root its map holds; anything still referring to it (a function compiled
	// by the old program and handed to a host, say) keeps it alive normally.
	ReleaseGlobals();
}
void InterpreterStorage::ResetPreservingGlobals(String _source) {
	if (!IsNull(vm)) vm.Stop();
	Globals keptGlobals = GetGlobals();
	_globals = nullptr;         // hide it from Reset, which Releases what it finds
	Reset(_source);
	_globals = keptGlobals;  // still rooted, since Reset never saw it
	Compile();
}
void InterpreterStorage::Reset(List<FuncDef> functions) {
	source = nullptr;
	parser = nullptr;
	DropProgram();
	compiledFunctions = functions;
	Error = Value::Null;

	// A new program gets a new namespace, as in Reset(String).
	ReleaseGlobals();
	StartVM();
}
void InterpreterStorage::Reset(CompiledProgram program) {
	source = nullptr;
	parser = nullptr;
	DropProgram();
	_program = program;
	_ownsProgram = Boolean(false);
	compiledFunctions = program.Functions();
	Error = Value::Null;
	ReleaseGlobals();
	StartVM();
}
void InterpreterStorage::DropProgram() {
	if (!IsNull(_program) && _ownsProgram) _program.Release();
	_program = nullptr;
	_ownsProgram = Boolean(false);
	compiledFunctions = nullptr;
}
void InterpreterStorage::StartVM() {
	Interpreter _this(std::static_pointer_cast<InterpreterStorage>(shared_from_this()));
	vm =  VM::New();
	vm.SetInterpreter(_this);
	vm.SetMaxCallDepth(MaxCallDepth);
	vm.set_MemoryLimit(MemoryLimit);
	vm.Reset(compiledFunctions, GetGlobals());
}
void InterpreterStorage::Compile() {
	if (!IsNull(vm)) return;		// already compiled

	Error = Value::Null;
	Value err;
	CompiledProgram program = CompileProgram(source, SourceFile, &err);
	if (IsNull(program)) {
		Error = err;
		ReportError(Error);
		return;
	}
	DropProgram();
	_program = program;
	_ownsProgram = Boolean(true);
	compiledFunctions = program.Functions();
	StartVM();
}
List<FuncDef> InterpreterStorage::CompileSource(String source,String fileName,Boolean asImport,Value* error) {
	*error = Value::Null;
	if (IsNull(source)) source = "";
	Parser parser =  Parser::New();
	parser.Init(source, fileName);
	List<ASTNode> statements = parser.ParseProgram();
	parser.RequireComplete();   // no more input is coming; this is not a REPL
	if (parser.HadError()) {
		*error = parser.Error();
		return nullptr;
	}
	// Simplify AST (constant folding, etc.)
	for (Int32 i = 0; i < statements.Count(); i++) {
		statements[i] = statements[i].Simplify();
	}
	BytecodeEmitter emitter =  BytecodeEmitter::New();
	CodeGenerator generator =  CodeGenerator::New(emitter);
	generator.set_FileName(fileName);
	List<FuncDef> functions;
	if (asImport) {
		functions = generator.CompileImport(statements, fileName);
	} else {
		generator.CompileProgram(statements, "@main");
		functions = generator.GetFunctions();
	}
	if (!generator.Error().IsNull()) {
		*error = generator.Error();
		return nullptr;
	}
	if (functions.Count() == 0) return nullptr;
	return functions;
}
CompiledProgram InterpreterStorage::CompileProgram(String source,String fileName,Value* error) {
	List<FuncDef> functions = CompileSource(source, fileName, Boolean(false), &*error);
	if (IsNull(functions)) return nullptr;
	return  CompiledProgram::New(functions);
}
CompiledProgram InterpreterStorage::CompileModule(String source,String fileName,Value* error) {
	List<FuncDef> functions = CompileSource(source, fileName, Boolean(true), &*error);
	if (IsNull(functions)) return nullptr;
	return  CompiledProgram::New(functions);
}
FuncDef InterpreterStorage::CompileToFunc(String source,String fileName,Value* error) {
	List<FuncDef> functions = CompileSource(source, fileName, Boolean(true), &*error);
	if (IsNull(functions)) return nullptr;
	return functions[0];   // the module's @main
}
Value InterpreterStorage::RunFunction(Value funcRef,List<Value> args) {
	if (IsNull(vm)) return Value::Null;
	return vm.RunFunction(funcRef, args);
}
void InterpreterStorage::Restart() {
	if (!IsNull(vm) && !IsNull(compiledFunctions)) {
		Error = Value::Null;
		vm.Reset(compiledFunctions);
	}
}
void InterpreterStorage::RunUntilDone(double timeLimit,bool returnEarly) {
	if (IsNull(vm)) {
		Compile();
		if (IsNull(vm)) return;		// (must have been some error)
	}
	double startTime = vm.ElapsedTime();
	vm.set_yielding(Boolean(false));
	while (vm.IsRunning()) {
		if (vm.ElapsedTime() - startTime > timeLimit) break;	// time's up for now
		vm.Run(0, TimeLeft(startTime, timeLimit));
		if (!vm.Error().IsNull()) {
			// (No collection here; the script is over anyway.)
			Error = vm.Error();
			ReportError(Error);
			Stop();
			return;
		}
		if (vm.yielding()) {
			if (returnEarly) break;		// waiting for something
			vm.set_yielding(Boolean(false));		// caller wants us to keep going
		}
	}
	GCManager::MaybeCollect(Boolean(false));
}
double InterpreterStorage::TimeLeft(double startTime,double timeLimit) {
	double left = timeLimit - (vm.ElapsedTime() - startTime);
	if (left < 0.000001) left = 0.000001;
	return left;
}
void InterpreterStorage::Step() {
	Compile();
	if (IsNull(vm)) return;
	vm.Run(1);
	if (!vm.Error().IsNull()) {
		Error = vm.Error();
		ReportError(Error);
		Stop();
	}
}
void InterpreterStorage::REPL(String sourceLine,double timeLimit) {
	Interpreter _this(std::static_pointer_cast<InterpreterStorage>(shared_from_this()));
	if (IsNull(sourceLine)) sourceLine = "";

	// Accumulate source lines
	if (IsNull(_pendingSource)) {
		_pendingSource = sourceLine;
	} else {
		_pendingSource = _pendingSource + "\n" + sourceLine;
	}

	// Try to parse
	Error = Value::Null;
	if (IsNull(parser)) parser =  Parser::New();
	parser.Init(_pendingSource);
	List<ASTNode> statements = parser.ParseProgram();

	// If parser needs more input, return and wait for next line
	if (parser.NeedMoreInput()) return;

	// If there were parse errors, report and reset
	if (parser.HadError()) {
		Error = parser.Error();
		ReportError(Error);
		_pendingSource = nullptr;
		return;
	}

	// Nothing to do if there are no statements.  (This used to make an
	// exception for REPL("") with no VM yet, because seeding globals needed a
	// compile to have created somewhere to put them.  SetGlobalValue now works
	// before the first compile, so that bootstrap is gone.)
	if (statements.Count() == 0) {
		_pendingSource = nullptr;
		return;
	}

	// Simplify AST
	for (Int32 i = 0; i < statements.Count(); i++) {
		statements[i] = statements[i].Simplify();
	}

	// Detect implicit output: last statement is a bare expression
	// (not an assignment, block statement, break, continue, or return)
	Boolean hasImplicitOutput = Boolean(false);
	if (statements.Count() > 0) {
		ASTNode lastStmt = statements[statements.Count() - 1];
		hasImplicitOutput = !lastStmt.IsStatement();
	}

	// Compile to bytecode.  Each REPL line is its own @main; previously
	// defined functions are reached as funcref values in the globals table.
	BytecodeEmitter emitter =  BytecodeEmitter::New();
	CodeGenerator generator =  CodeGenerator::New(emitter);
	generator.CompileProgram(statements, "@main");

	if (!generator.Error().IsNull()) {
		Error = generator.Error();
		ReportError(Error);
		_pendingSource = nullptr;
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
	if (IsNull(vm)) vm =  VM::New();
	vm.SetInterpreter(_this);
	vm.SetMaxCallDepth(MaxCallDepth);
	vm.set_MemoryLimit(MemoryLimit);
	vm.Reset(functions, GetGlobals());
	_pendingSource = nullptr;
	_replHasImplicitOutput = hasImplicitOutput;
	lastImplicitResult = Value::Null;

	RunREPLSlice(timeLimit);
}
void InterpreterStorage::ContinueREPL(double timeLimit) {
	if (IsNull(vm) || !vm.IsRunning()) return;
	RunREPLSlice(timeLimit);
}
void InterpreterStorage::RunREPLSlice(double timeLimit) {
	double startTime = vm.ElapsedTime();
	vm.set_yielding(Boolean(false));
	while (vm.IsRunning() && !vm.yielding()) {
		if (vm.ElapsedTime() - startTime > timeLimit) break;	// time's up for now
		vm.Run(0, TimeLeft(startTime, timeLimit));
		if (!vm.Error().IsNull()) {
			Error = vm.Error();
			ReportError(Error);
			vm.Stop();
			return;		// (no implicit output after an error)
		}
	}
	// (Safe even when the program has just finished: its r0, read below,
	// is still on the register stack, which the VM's roots cover.)
	GCManager::MaybeCollect(Boolean(false));
	if (vm.IsRunning()) return;	// yielding or out of time; not done yet

	// Implicit output: if last statement was a bare expression, capture r0.
	if (_replHasImplicitOutput) {
		Value result = vm.GetStackValue(vm.BaseIndex());
		if (!result.IsNull()) {
			lastImplicitResult = result;
			if (!IsNull(implicitOutput)) {
				// Pass the VM so that nested lists and maps assigned to globals
				// display by name, as in MiniScript 1.x (print and str do not).
				implicitOutput(result.ToString(vm), Boolean(true));
			}
		}
	}
}
bool InterpreterStorage::Running() {
	return !IsNull(vm) && vm.IsRunning();
}
bool InterpreterStorage::Done() {
	return !Running();
}
bool InterpreterStorage::ExitRequested() {
	return !IsNull(vm) && vm.ExitRequested();
}
Int32 InterpreterStorage::ExitCode() {
	if (IsNull(vm)) return 0;
	return vm.ExitCode();
}
bool InterpreterStorage::NeedMoreInput() {
	return !IsNull(_pendingSource) && !IsNull(parser) && parser.NeedMoreInput();
}
Value InterpreterStorage::GetGlobalValue(String varName) {
	Globals globals = GetGlobals();
	Int32 slot = globals.Find(Value::make_string(varName));
	if (slot < 0 || !globals.SlotIsAssigned(slot)) return Value::Null;
	return globals.ValueAtSlot(slot);
}
void InterpreterStorage::SetGlobalValue(String varName,Value value) {
	Globals globals = GetGlobals();
	globals.SetSlot(globals.Resolve(Value::make_string(varName)), value);
}
void InterpreterStorage::ReportError(Value error) {
	ReportError(ErrorTypes::DescribeError(error));
}
void InterpreterStorage::ReportError(String message) {
	if (!IsNull(errorOutput)) errorOutput(message, Boolean(true));
}

} // end of namespace MiniScript
