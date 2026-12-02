// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompileJob.cs

#include "CompileJob.g.h"
#include "AST.g.h"
#include "GCManager.g.h"

namespace MiniScript {

CompileJobStorage::CompileJobStorage(String source,String fileName,Boolean asImport) {
	if (IsNull(source)) source = "";
	_parser =  Parser::New();
	_parser.Init(source, fileName);
	_emitter =  BytecodeEmitter::New();
	_generator =  CodeGenerator::New(_emitter);
	_generator.set_FileName(fileName);
	_generator.BeginTopLevel(asImport);
	if (asImport) {
		_funcName = fileName;
	} else {
		_funcName = "@main";
	}
	_root = Value::make_funcref(_emitter.PendingFunc(), Value::Null);
	GCManager::AddRoot(_root);
}
Boolean CompileJobStorage::Step(Int32 lineBudget) {
	if (_done) return Boolean(true);
	Int32 startLine = _parser.CurrentLine();
	while (!_parser.AtEnd()) {
		ASTNode statement = _parser.ParseTopLevelStatement();
		// On a parse error, stop: only the first error is reported anyway.
		if (_parser.HadError()) break;
		// After a compile error, parse the rest without compiling it, since a
		// parse error anywhere in the source takes precedence (see Finish).
		// A statement left unfinished at the end of the source (which the
		// parser does not report itself; see RequireComplete) is not compiled.
		if (!IsNull(statement) && _generator.Error().IsNull() && !_parser.NeedMoreInput()) {
			_generator.CompileTopLevel(statement.Simplify());
		}
		if (!_parser.AtEnd() && _parser.CurrentLine() - startLine >= lineBudget) return Boolean(false);
	}
	Finish();
	return Boolean(true);
}
void CompileJobStorage::Finish() {
	_parser.RequireComplete();   // no more input is coming; this is not a REPL
	if (_parser.HadError()) {
		Error = _parser.Error();
	} else {
		_generator.FinishTopLevel(_funcName);
		if (!_generator.Error().IsNull()) {
			Error = _generator.Error();
		} else {
			_functions = _generator.GetFunctions();
		}
	}
	_done = Boolean(true);
	if (!Error.IsNull()) Release();   // nothing worth keeping
}
Boolean CompileJobStorage::Done() {
	return _done;
}
CompiledProgram CompileJobStorage::Program() {
	if (!IsNull(_program)) return _program;
	if (!_done || IsNull(_functions)) return nullptr;
	_program =  CompiledProgram::New(_functions);
	Release();
	return _program;
}
List<FuncDef> CompileJobStorage::Functions() {
	if (!_done) return nullptr;
	return _functions;
}
void CompileJobStorage::Release() {
	if (!_root.IsNull()) {
		GCManager::RemoveRoot(_root);
		_root = Value::Null;
	}
	if (!_done) {
		_done = Boolean(true);
		_functions = nullptr;
	}
}

} // end of namespace MiniScript
