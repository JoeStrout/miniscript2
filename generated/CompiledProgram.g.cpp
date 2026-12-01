// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompiledProgram.cs

#include "CompiledProgram.g.h"
#include "GCManager.g.h"

namespace MiniScript {

CompiledProgramStorage::CompiledProgramStorage(List<FuncDef> functions) {
	Functions = functions;
	_root = Value::make_funcref(functions[0], Value::Null);
	GCManager::AddRoot(_root);
}
FuncDef CompiledProgramStorage::MainFunction() {
	return Functions[0];
}
void CompiledProgramStorage::Release() {
	if (!_root.IsNull()) {
		GCManager::RemoveRoot(_root);
		_root = Value::Null;
	}
}

} // end of namespace MiniScript
