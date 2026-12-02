// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CodeGenerator.cs

#include "CodeGenerator.g.h"
#include "StringUtils.g.h"
#include "CS_Math.h"

namespace MiniScript {

const Int32 CodeGeneratorStorage::MaxRegIndex = 255;
const Int32 CodeGeneratorStorage::MaxVarRegIndex = 200;
CodeGeneratorStorage::CodeGeneratorStorage(CodeEmitterBase emitter) {
	_emitter = emitter;
	_regInUse =  List<Boolean>::New();
	_firstAvailable = 0;
	_maxRegUsed = -1;
	_variableRegs =  Dictionary<String, Int32>::New();
	_namedStack =  List<String>::New();
	_namedIsReg =  List<Boolean>::New();
	_localOnlyName = "";
	_localOnlyDeferred = Boolean(false);
	_breakNames =  List<String>::New();
	_breakIsReg =  List<Boolean>::New();
	_breakStarts =  List<Int32>::New();
	_breakSeen =  List<Boolean>::New();
	_loopNameMarks =  List<Int32>::New();
	_loopReserved =  List<String>::New();
	_loopReservedStarts =  List<Int32>::New();
	_targetReg = -1;
	_loopExitLabels =  List<Int32>::New();
	_loopContinueLabels =  List<Int32>::New();
	_functions =  List<FuncDef>::New();
	_globalScope = Boolean(false);
	_isImport = Boolean(false);
	_spilledVars =  Dictionary<String, Boolean>::New();
	Error = Value::Null;
}
List<FuncDef> CodeGeneratorStorage::GetFunctions() {
	return _functions;
}
Int32 CodeGeneratorStorage::AllocReg() {
	// Scan from _firstAvailable to find first free register
	Int32 reg = _firstAvailable;
	while (reg < _regInUse.Count() && _regInUse[reg]) {
		reg = reg + 1;
	}

	// Out of registers.  Named variables spill to the frame's variable map
	// before it comes to this (see AllocVarReg), so what is left here is the
	// machinery of a single statement -- temps, a callee frame base -- which
	// has no such fallback.  Report it as a compile error rather than letting
	// the emitter truncate the operand.
	if (reg > MaxRegIndex) {
		if (Error.IsNull()) {
			Error = ErrorTypes::CompilerError("out of registers: statement too complex", FileName, _emitter.CurrentLine());
		}
		return MaxRegIndex;
	}

	// Expand the list if needed
	while (_regInUse.Count() <= reg) {
		_regInUse.Add(Boolean(false));
	}

	// Mark register as in use
	_regInUse[reg] = Boolean(true);

	// Update _firstAvailable to search from next position
	_firstAvailable = reg + 1;

	// Update high water mark
	if (reg > _maxRegUsed) _maxRegUsed = reg;

	_emitter.ReserveRegister(reg);
	return reg;
}
void CodeGeneratorStorage::FreeReg(Int32 reg) {
	if (reg < 0 || reg >= _regInUse.Count()) return;

	_regInUse[reg] = Boolean(false);

	// Update _firstAvailable if this register is lower
	if (reg < _firstAvailable) _firstAvailable = reg;

	// Update _maxRegUsed if we freed the highest register
	if (reg == _maxRegUsed) {
		// Search downward for the new maximum register in use
		_maxRegUsed = reg - 1;
		while (_maxRegUsed >= 0 && !_regInUse[_maxRegUsed]) {
			_maxRegUsed = _maxRegUsed - 1;
		}
	}
}
Int32 CodeGeneratorStorage::AllocVarReg() {
	if (_firstAvailable > MaxVarRegIndex) return -1;
	Int32 reg = AllocReg();
	if (reg <= MaxVarRegIndex) return reg;
	FreeReg(reg);
	return -1;
}
Boolean CodeGeneratorStorage::IsSpilled(String varName) {
	Boolean spilled;
	if (!_spilledVars.TryGetValue(varName, &spilled)) return Boolean(false);
	return spilled;
}
void CodeGeneratorStorage::MarkSpilled(String varName) {
	_spilledVars[varName] = Boolean(true);
}
void CodeGeneratorStorage::EmitSpilledStore(String varName,Int32 valueReg) {
	Int32 nameIdx = _emitter.AddConstant(Value::make_string(varName));
	_emitter.EmitAB(Opcode::LSTORE_rA_kBC, valueReg, nameIdx,
		Interp("local {} = r{} (no register available)", varName, valueReg));
}
Int32 CodeGeneratorStorage::AllocConsecutiveRegs(Int32 count) {
	if (count <= 0) return -1;
	if (count == 1) return AllocReg();

	// Find first position where 'count' consecutive registers are free
	Int32 startReg = _firstAvailable;
	while (Boolean(true)) {
		// Check if registers startReg through startReg+count-1 are all free
		Boolean allFree = Boolean(true);
		for (Int32 i = 0; i < count; i++) {
			Int32 reg = startReg + i;
			if (reg < _regInUse.Count() && _regInUse[reg]) {
				allFree = Boolean(false);
				startReg = reg + 1;  // Skip past this in-use register
				break;
			}
		}
		if (allFree) break;
	}

	if (startReg + count - 1 > MaxRegIndex) {
		if (Error.IsNull()) {
			Error = ErrorTypes::CompilerError("out of registers: statement too complex", FileName, _emitter.CurrentLine());
		}
		return MaxRegIndex - count + 1;
	}

	// Allocate all registers in the block
	for (Int32 i = 0; i < count; i++) {
		Int32 reg = startReg + i;
		// Expand the list if needed
		while (_regInUse.Count() <= reg) {
			_regInUse.Add(Boolean(false));
		}
		_regInUse[reg] = Boolean(true);
		_emitter.ReserveRegister(reg);
		if (reg > _maxRegUsed) _maxRegUsed = reg;
	}

	// Update _firstAvailable
	_firstAvailable = startReg + count;

	return startReg;
}
Boolean CodeGeneratorStorage::IsLiveVariableReg(Int32 reg) {
	for (Int32 r : _variableRegs.GetValues()) {
		if (r == reg) return Boolean(true);
	}
	return Boolean(false);
}
Int32 CodeGeneratorStorage::CompileInto(ASTNode node,Int32 targetReg) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	_targetReg = targetReg;
	Int32 result = node.Accept(_this);
	_targetReg = -1;
	return result;
}
Int32 CodeGeneratorStorage::GetTargetOrAlloc() {
	Int32 target = _targetReg;
	_targetReg = -1;  // Clear immediately to avoid affecting nested calls
	if (target >= 0) return target;
	return AllocReg();
}
Int32 CodeGeneratorStorage::Compile(ASTNode ast) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	return ast.Accept(_this);
}
void CodeGeneratorStorage::ResetTempRegisters() {
	_regInUse.Clear();
	_regInUse.Add(Boolean(true));  // r0
	_firstAvailable = 1;
	for (Int32 reg : _variableRegs.GetValues()) {
		while (_regInUse.Count() <= reg) {
			_regInUse.Add(Boolean(false));
		}
		_regInUse[reg] = Boolean(true);
		if (reg >= _firstAvailable) _firstAvailable = reg + 1;
	}
}
void CodeGeneratorStorage::CompileBody(List<ASTNode> body) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	for (Int32 i = 0; i < body.Count(); i++) {
		ResetTempRegisters();
		if (body[i].Line() != 0) _emitter.set_CurrentLine(body[i].Line());
		Int32 resultReg = body[i].Accept(_this);
		EmitDiscardCheck(body[i], resultReg);
	}
}
void CodeGeneratorStorage::EmitDiscardCheck(ASTNode stmt,Int32 resultReg) {
	if (stmt.IsStatement() || resultReg < 0) return;
	_emitter.EmitA(Opcode::ERRCHK_rA, resultReg, "halt if result is an uncaught error");
}
void CodeGeneratorStorage::CompileConditionalBody(List<ASTNode> body) {
	Int32 mark = _namedStack.Count();
	CompileBody(body);
	PopNamesTo(mark);
}
void CodeGeneratorStorage::MergeBranchNames(Int32 mark,List<String> thenNames,List<Boolean> thenIsReg,Boolean thenAbrupt,Boolean elseAbrupt) {
	// Only one arm can reach past the if: keep exactly that arm's names.
	if (thenAbrupt && !elseAbrupt) return;  // the else arm's names are already in place
	if (elseAbrupt && !thenAbrupt) {
		PopNamesTo(mark);
		for (Int32 i = 0; i < thenNames.Count(); i++) PushName(thenNames[i], thenIsReg[i]);
		return;
	}

	// Otherwise keep what both arms assigned.  (If both are abrupt nothing
	// after the if is reachable, so the intersection is as good as anything.)
	List<String> keep =  List<String>::New();
	List<Boolean> keepIsReg =  List<Boolean>::New();
	for (Int32 i = 0; i < thenNames.Count(); i++) {
		for (Int32 j = mark; j < _namedStack.Count(); j++) {
			if (_namedStack[j] != thenNames[i]) continue;
			keep.Add(thenNames[i]);
			keepIsReg.Add(thenIsReg[i] && _namedIsReg[j]);
			break;
		}
	}
	PopNamesTo(mark);
	for (Int32 i = 0; i < keep.Count(); i++) PushName(keep[i], keepIsReg[i]);
}
Boolean CodeGeneratorStorage::EndsAbruptly(List<ASTNode> body) {
	if (body.Count() == 0) return Boolean(false);
	ASTNode last = body[body.Count() - 1];

	ReturnNode returnN = As<ReturnNode, ReturnNodeStorage>(last);
	if (!IsNull(returnN)) return Boolean(true);
	BreakNode breakN = As<BreakNode, BreakNodeStorage>(last);
	if (!IsNull(breakN)) return Boolean(true);
	ContinueNode continueN = As<ContinueNode, ContinueNodeStorage>(last);
	if (!IsNull(continueN)) return Boolean(true);

	// A nested if leaves abruptly only if every way through it does.
	IfNode ifN = As<IfNode, IfNodeStorage>(last);
	if (!IsNull(ifN) && ifN.ElseBody().Count() > 0) {
		return EndsAbruptly(ifN.ThenBody()) && EndsAbruptly(ifN.ElseBody());
	}
	return Boolean(false);
}
String CodeGeneratorStorage::PendingVarRegKey(String varName) {
	return "@pending " + varName;
}
List<String> CodeGeneratorStorage::ReserveBodyVarRegs(List<ASTNode> body) {
	List<String> reserved =  List<String>::New();
	_loopReservedStarts.Add(_loopReserved.Count());
	if (_globalScope) return reserved;

	List<String> assigned =  List<String>::New();
	CollectAssignedVars(body, assigned);
	for (Int32 i = 0; i < assigned.Count(); i++) {
		String name = assigned[i];
		Int32 existing;
		// Already has a register (a parameter, an earlier statement, or an
		// enclosing loop that reserved it), or we just reserved it ourselves.
		if (_variableRegs.TryGetValue(name, &existing)) continue;
		String key = PendingVarRegKey(name);
		if (_variableRegs.TryGetValue(key, &existing)) continue;
		// No register to reserve means the name will spill at its assignment,
		// and a variable in the frame's map needs no protection from the
		// condition's register reuse -- there is no register to protect.
		Int32 bodyReg = AllocVarReg();
		if (bodyReg < 0) continue;
		_variableRegs[key] = bodyReg;
		reserved.Add(name);
		_loopReserved.Add(name);
	}
	return reserved;
}
void CodeGeneratorStorage::ReleaseBodyVarRegs(List<String> reserved) {
	for (Int32 i = 0; i < reserved.Count(); i++) {
		String key = PendingVarRegKey(reserved[i]);
		Int32 reg;
		if (!_variableRegs.TryGetValue(key, &reg)) continue;
		_variableRegs.Remove(key);
		FreeReg(reg);
	}
	Int32 start = _loopReservedStarts[_loopReservedStarts.Count() - 1];
	_loopReservedStarts.RemoveAt(_loopReservedStarts.Count() - 1);
	while (_loopReserved.Count() > start) _loopReserved.RemoveAt(_loopReserved.Count() - 1);
}
Boolean CodeGeneratorStorage::MayBeAssignedByEarlierIteration(String varName) {
	for (Int32 i = 0; i < _loopReserved.Count(); i++) {
		if (_loopReserved[i] == varName) return Boolean(true);
	}
	return Boolean(false);
}
Int32 CodeGeneratorStorage::TakeVarReg(String varName) {
	Int32 reg;
	String key = PendingVarRegKey(varName);
	if (_variableRegs.TryGetValue(key, &reg)) {
		_variableRegs.Remove(key);
		return reg;
	}
	return AllocVarReg();
}
void CodeGeneratorStorage::CollectAssignedVars(List<ASTNode> body,List<String> result) {
	for (Int32 i = 0; i < body.Count(); i++) {
		ASTNode node = body[i];

		AssignmentNode assignN = As<AssignmentNode, AssignmentNodeStorage>(node);
		if (!IsNull(assignN)) { result.Add(assignN.Variable()); continue; }

		WhileNode whileN = As<WhileNode, WhileNodeStorage>(node);
		if (!IsNull(whileN)) { CollectAssignedVars(whileN.Body(), result); continue; }

		IfNode ifN = As<IfNode, IfNodeStorage>(node);
		if (!IsNull(ifN)) {
			CollectAssignedVars(ifN.ThenBody(), result);
			CollectAssignedVars(ifN.ElseBody(), result);
			continue;
		}

		ForNode forN = As<ForNode, ForNodeStorage>(node);
		if (!IsNull(forN)) {
			result.Add(forN.Variable());
			CollectAssignedVars(forN.Body(), result);
			continue;
		}
	}
}
List<String> CodeGeneratorStorage::HoistableBodyNames(List<ASTNode> body) {
	List<String> result =  List<String>::New();
	// Top-level names are slots in the Globals table, not registers, and no NAME
	// is emitted for them.  See notes/GLOBALS.md.
	if (_globalScope) return result;

	for (Int32 i = 0; i < body.Count(); i++) {
		// Past a break or continue nothing later qualifies: the code it jumps to
		// can read a variable whose assignment it skipped.
		if (i > 0 && MayLeaveLoop(body[i - 1])) return result;

		AssignmentNode assignN = As<AssignmentNode, AssignmentNodeStorage>(body[i]);
		if (IsNull(assignN)) continue;
		String name = assignN.Variable();

		if (IsDefinitelyAssigned(name)) continue;
		Int32 existing;
		if (_variableRegs.TryGetValue(name, &existing)) continue;
		// Needs a register to name, which ReserveBodyVarRegs parked for it.
		if (!_variableRegs.TryGetValue(PendingVarRegKey(name), &existing)) continue;
		if (ContainsName(result, name)) continue;

		// Any read at or before the assignment disqualifies it.  Including the
		// statement itself covers a RHS that reads the name; that is a compile
		// error in its own right (see VisitIdentifier), but the test here does
		// not depend on that check catching it first.
		Boolean readEarlier = Boolean(false);
		for (Int32 j = 0; j <= i; j++) {
			if (!body[j].MayReadVar(name)) continue;
			readEarlier = Boolean(true);
			break;
		}
		if (readEarlier) continue;

		result.Add(name);
	}
	return result;
}
Boolean CodeGeneratorStorage::MayLeaveLoop(ASTNode node) {
	BreakNode breakN = As<BreakNode, BreakNodeStorage>(node);
	if (!IsNull(breakN)) return Boolean(true);
	ContinueNode continueN = As<ContinueNode, ContinueNodeStorage>(node);
	if (!IsNull(continueN)) return Boolean(true);

	IfNode ifN = As<IfNode, IfNodeStorage>(node);
	if (!IsNull(ifN)) return AnyLeavesLoop(ifN.ThenBody()) || AnyLeavesLoop(ifN.ElseBody());

	return Boolean(false);
}
Boolean CodeGeneratorStorage::AnyLeavesLoop(List<ASTNode> nodes) {
	if (IsNull(nodes)) return Boolean(false);
	for (Int32 i = 0; i < nodes.Count(); i++) {
		if (MayLeaveLoop(nodes[i])) return Boolean(true);
	}
	return Boolean(false);
}
Boolean CodeGeneratorStorage::ContainsName(List<String> names,String name) {
	for (Int32 i = 0; i < names.Count(); i++) {
		if (names[i] == name) return Boolean(true);
	}
	return Boolean(false);
}
Int32 CodeGeneratorStorage::EmitHoistedNames(List<String> names) {
	Int32 mark = _namedStack.Count();
	for (Int32 i = 0; i < names.Count(); i++) {
		Int32 reg;
		if (!_variableRegs.TryGetValue(PendingVarRegKey(names[i]), &reg)) continue;
		Int32 nameIdx = _emitter.AddConstant(Value::make_string(names[i]));
		_emitter.EmitAB(Opcode::NAME_rA_kBC, reg, nameIdx,
			Interp("use r{} for {} (hoisted)", reg, names[i]));
		PushName(names[i], Boolean(true));
	}
	return mark;
}
void CodeGeneratorStorage::PushName(String varName,Boolean isReg) {
	_namedStack.Add(varName);
	_namedIsReg.Add(isReg);
}
void CodeGeneratorStorage::PopNamesTo(Int32 mark) {
	while (_namedStack.Count() > mark) {
		_namedStack.RemoveAt(_namedStack.Count() - 1);
		_namedIsReg.RemoveAt(_namedIsReg.Count() - 1);
	}
}
Boolean CodeGeneratorStorage::IsRegisterNamed(String varName) {
	for (Int32 i = 0; i < _namedStack.Count(); i++) {
		if (_namedStack[i] == varName && _namedIsReg[i]) return Boolean(true);
	}
	return Boolean(false);
}
Boolean CodeGeneratorStorage::IsDefinitelyAssigned(String varName) {
	for (Int32 i = 0; i < _namedStack.Count(); i++) {
		if (_namedStack[i] == varName) return Boolean(true);
	}
	return Boolean(false);
}
void CodeGeneratorStorage::EnsureNamed(String varName,Int32 varReg) {
	if (IsRegisterNamed(varName)) return;
	Int32 nameIdx = _emitter.AddConstant(Value::make_string(varName));
	_emitter.EmitAB(Opcode::NAME_rA_kBC, varReg, nameIdx, Interp("use r{} for {}", varReg, varName));
	PushName(varName, Boolean(true));
}
void CodeGeneratorStorage::NoteLocalsDeclared(String varName) {
	if (IsDefinitelyAssigned(varName)) return;
	PushName(varName, Boolean(false));
}
void CodeGeneratorStorage::ClearLoopNames() {
	_breakNames.Clear();
	_breakIsReg.Clear();
	_breakStarts.Clear();
	_breakSeen.Clear();
	_loopNameMarks.Clear();
	_loopReserved.Clear();
	_loopReservedStarts.Clear();
}
void CodeGeneratorStorage::BeginLoopNames() {
	_breakStarts.Add(_breakNames.Count());
	_breakSeen.Add(Boolean(false));
	_loopNameMarks.Add(_namedStack.Count());
}
void CodeGeneratorStorage::NoteBreak() {
	if (_breakStarts.Count() == 0) return;
	Int32 loop = _breakStarts.Count() - 1;
	Int32 start = _breakStarts[loop];
	Int32 mark = _loopNameMarks[loop];

	if (!_breakSeen[loop]) {
		for (Int32 i = mark; i < _namedStack.Count(); i++) {
			_breakNames.Add(_namedStack[i]);
			_breakIsReg.Add(_namedIsReg[i]);
		}
		_breakSeen[loop] = Boolean(true);
		return;
	}

	// Later breaks narrow it: keep only what this path assigns too.
	List<String> keep =  List<String>::New();
	List<Boolean> keepIsReg =  List<Boolean>::New();
	for (Int32 i = start; i < _breakNames.Count(); i++) {
		for (Int32 j = mark; j < _namedStack.Count(); j++) {
			if (_namedStack[j] != _breakNames[i]) continue;
			keep.Add(_breakNames[i]);
			keepIsReg.Add(_breakIsReg[i] && _namedIsReg[j]);
			break;
		}
	}
	while (_breakNames.Count() > start) {
		_breakNames.RemoveAt(_breakNames.Count() - 1);
		_breakIsReg.RemoveAt(_breakIsReg.Count() - 1);
	}
	for (Int32 i = 0; i < keep.Count(); i++) {
		_breakNames.Add(keep[i]);
		_breakIsReg.Add(keepIsReg[i]);
	}
}
void CodeGeneratorStorage::EndLoopNames(Boolean alwaysRuns) {
	Int32 loop = _breakStarts.Count() - 1;
	Int32 start = _breakStarts[loop];

	if (alwaysRuns && _breakSeen[loop]) {
		for (Int32 i = start; i < _breakNames.Count(); i++) {
			if (IsDefinitelyAssigned(_breakNames[i])) continue;
			PushName(_breakNames[i], _breakIsReg[i]);
		}
	}

	while (_breakNames.Count() > start) {
		_breakNames.RemoveAt(_breakNames.Count() - 1);
		_breakIsReg.RemoveAt(_breakIsReg.Count() - 1);
	}
	_breakStarts.RemoveAt(loop);
	_breakSeen.RemoveAt(loop);
	_loopNameMarks.RemoveAt(loop);
}
Boolean CodeGeneratorStorage::IsAlwaysTrue(ASTNode condition) {
	NumberNode num = As<NumberNode, NumberNodeStorage>(condition);
	if (!IsNull(num)) return num.Value() != 0;
	StringNode str = As<StringNode, StringNodeStorage>(condition);
	if (!IsNull(str)) return str.Value() != "";
	ListNode list = As<ListNode, ListNodeStorage>(condition);
	if (!IsNull(list)) return list.Elements().Count() != 0;
	MapNode map = As<MapNode, MapNodeStorage>(condition);
	if (!IsNull(map)) return map.Keys().Count() != 0;
	IdentifierNode ident = As<IdentifierNode, IdentifierNodeStorage>(condition);
	if (!IsNull(ident)) return ident.Name() == "true";
	return Boolean(false);
}
String CodeGeneratorStorage::LoopVarRegKey(String varName) {
	return "@loopvar " + varName;
}
Int32 CodeGeneratorStorage::AddGlobalRef(String varName) {
	Int32 refIdx = _emitter.AddGlobalRef(Value::make_string(varName));
	if (refIdx > 65535 && Error.IsNull()) {
		Error = ErrorTypes::CompilerError("too many distinct global variables in one function", FileName, _emitter.CurrentLine());
	}
	return refIdx;
}
void CodeGeneratorStorage::BeginGlobalScope() {
	_globalScope = Boolean(true);
}
void CodeGeneratorStorage::EmitGlobalStore(String varName,Int32 valueReg) {
	_emitter.EmitAB(Opcode::GSTORE_rA_iBC, valueReg, AddGlobalRef(varName),
		Interp("{} = r{}", varName, valueReg));
}
void CodeGeneratorStorage::EmitFreeLoad(Boolean addressOf,Int32 resultReg,String varName,String comment) {
	Opcode op = addressOf ? Opcode::GLOADV_rA_iBC : Opcode::GLOADC_rA_iBC;
	_emitter.EmitAB(op, resultReg, AddGlobalRef(varName), comment);
}
FuncDef CodeGeneratorStorage::CompileFunction(ASTNode ast,String funcName) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	_regInUse.Clear();
	_firstAvailable = 0;
	_maxRegUsed = -1;
	_variableRegs.Clear();
	_spilledVars.Clear();
	_namedStack.Clear();
	_namedIsReg.Clear();
	ClearLoopNames();
	_globalScope = Boolean(false);

	Int32 resultReg = ast.Accept(_this);

	// Move result to r0 if not already there (and if there is a result)
	if (resultReg > 0) {
		_emitter.EmitABC(Opcode::LOAD_rA_rB, 0, resultReg, 0, "move Function result to r0");
	}
	_emitter.Emit(Opcode::RETURN, nullptr);

	return _emitter.Finalize(funcName);
}
List<FuncDef> CodeGeneratorStorage::CompileImport(List<ASTNode> statements,String funcName) {
	BeginTopLevel(Boolean(true));
	for (Int32 i = 0; i < statements.Count(); i++) {
		CompileTopLevel(statements[i]);
	}
	FinishTopLevel(funcName);
	return _functions;
}
FuncDef CodeGeneratorStorage::CompileProgram(List<ASTNode> statements,String funcName) {
	BeginTopLevel(Boolean(false));
	for (Int32 i = 0; i < statements.Count(); i++) {
		CompileTopLevel(statements[i]);
	}
	return FinishTopLevel(funcName);
}
void CodeGeneratorStorage::BeginTopLevel(Boolean asImport) {
	_regInUse.Clear();
	_firstAvailable = 0;
	_maxRegUsed = -1;
	_variableRegs.Clear();
	_spilledVars.Clear();
	_namedStack.Clear();
	_namedIsReg.Clear();
	ClearLoopNames();

	// Reserve index 0 for @main
	_functions.Clear();
	_functions.Add(nullptr);

	_isImport = asImport;
	if (asImport) {
		// A module's top-level names are its LOCALS, not globals -- that is the
		// whole point of returning them as a map -- so this is not global scope.
		_globalScope = Boolean(false);
	} else {
		BeginGlobalScope();
	}
}
void CodeGeneratorStorage::CompileTopLevel(ASTNode statement) {
	ResetTempRegisters();
	if (statement.Line() != 0) _emitter.set_CurrentLine(statement.Line());
	Int32 resultReg = CompileInto(statement, 0);
	EmitDiscardCheck(statement, resultReg);
}
FuncDef CodeGeneratorStorage::FinishTopLevel(String funcName) {
	if (_isImport) _emitter.EmitA(Opcode::LOCALS_rA, 0, "return locals");
	_emitter.Emit(Opcode::RETURN, nullptr);

	FuncDef mainFunc = _emitter.Finalize(funcName);
	// A module's @main is named for its file (see Interpreter.CompileSource),
	// so funcName is the file name there.
	if (_isImport) {
		mainFunc.set_FileName(funcName);
	} else {
		mainFunc.set_FileName(FileName);
	}
	_functions[0] = mainFunc;
	return mainFunc;
}
Int32 CodeGeneratorStorage::Visit(NumberNode node) {
	Int32 reg = GetTargetOrAlloc();
	Double value = node.Value();

	// Check if value fits in signed 16-bit immediate
	if (value == Math::Floor(value) && value >= -32768 && value <= 32767) {
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, reg, (Int32)value, Interp("r{} = {}", reg, value));
	} else {
		// Store in constants and load from there
		Int32 constIdx = _emitter.AddConstant(Value(value));
		_emitter.EmitAB(Opcode::LOAD_rA_kBC, reg, constIdx, Interp("r{} = {}", reg, value));
	}
	return reg;
}
Int32 CodeGeneratorStorage::Visit(StringNode node) {
	Int32 reg = GetTargetOrAlloc();
	Int32 constIdx = _emitter.AddConstant(Value::make_string(node.Value()));
	_emitter.EmitAB(Opcode::LOAD_rA_kBC, reg, constIdx, Interp("r{} = \"{}\"", reg, node.Value()));
	return reg;
}
Int32 CodeGeneratorStorage::VisitIdentifier(IdentifierNode node,bool addressOf) {
	Int32 resultReg = GetTargetOrAlloc();

	// Handle built-in constants
	if (node.Name() == "null") {
		_emitter.EmitA(Opcode::LOADNULL_rA, resultReg, Interp("r{} = null", resultReg));
		return resultReg;
	}
	if (node.Name() == "true") {
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, resultReg, 1, Interp("r{} = true", resultReg));
		return resultReg;
	}
	if (node.Name() == "false") {
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, resultReg, 0, Interp("r{} = false", resultReg));
		return resultReg;
	}

	// Reading the variable that the assignment we are inside is creating.  The
	// local does not exist yet, so this can only mean the enclosing scope's
	// variable of the same name -- and on the next time through a loop it would
	// mean the local instead, which is nobody's intent.  MiniScript 1 warned
	// here and read the outer one; MS2 requires the intent to be written down.
	//
	// Unless an earlier pass through an enclosing loop may have created the local
	// already (see MayBeAssignedByEarlierIteration), in which case the read is
	// legitimate and means that local.  We cannot tell from here whether the
	// branch that creates it has run, so the same rule is enforced at run time
	// instead: CHKNAME requires the register to be holding this variable, and
	// errors rather than reaching past it to a nonlocal.
	if (_localOnlyName != "" && node.Name() == _localOnlyName) {
		if (!_localOnlyDeferred) {
			if (Error.IsNull()) {
				Error = ErrorTypes::CompilerError(StringUtils::Format(
					"illegal assignment to unqualified local '{0}' based on nonlocal", node.Name()),
					FileName, _emitter.CurrentLine());
			}
			return resultReg;
		}
		Int32 checkReg;
		if (_variableRegs.TryGetValue(node.Name(), &checkReg)) {
			Int32 checkIdx = _emitter.AddConstant(Value::make_string(node.Name()));
			_emitter.EmitAB(Opcode::CHKNAME_rA_kBC, checkReg, checkIdx,
				Interp("require r{} to be holding {}", checkReg, node.Name()));
		}
	}

	Int32 varReg;
	String at = addressOf ? "@" : "";
	if (_variableRegs.TryGetValue(node.Name(), &varReg)) {
		// Variable found - emit LOADC (load-and-call for implicit function invocation)
		EmitNamedLoad(addressOf, resultReg, varReg, Value::make_string(node.Name()),
			Interp("r{} = {}{}", resultReg, at, node.Name()));
	} else if (_variableRegs.TryGetValue(PendingVarRegKey(node.Name()), &varReg)) {
		// The local does not exist yet, but an enclosing loop has reserved the
		// register it will live in (see ReserveBodyVarRegs), and this read sits
		// ahead of the assignment that creates it.  One instruction has to serve
		// both the iteration where the local does not exist and the ones after it
		// does, so read the reserved register the guarded way: the NAME op is what
		// makes the guard match, so until the assignment has run once this falls
		// back to the run-time search and finds the enclosing scope, and from then
		// on it finds the local that now shadows it.
		EmitNamedLoad(addressOf, resultReg, varReg, Value::make_string(node.Name()),
			Interp("r{} = {}{} (outer until assigned)", resultReg, at, node.Name()));
	} else {
		// Variable has no register here: at global scope it is a slot, and
		// otherwise it may be an enclosing local, so the search happens at
		// runtime.  EmitFreeLoad picks between the two.
		EmitFreeLoad(addressOf, resultReg, node.Name(),
			Interp("r{} = {}{} (outer)", resultReg, at, node.Name()));
	}

	return resultReg;
}
void CodeGeneratorStorage::EmitNamedLoad(Boolean addressOf,Int32 resultReg,Int32 srcReg,Value nameVal,String comment) {
	Int32 nameIdx = _emitter.AddConstant(nameVal);
	if (nameIdx <= 255) {
		Opcode op = addressOf ? Opcode::LOADV_rA_rB_kC : Opcode::LOADC_rA_rB_kC;
		_emitter.EmitABC(op, resultReg, srcReg, nameIdx, comment);
		return;
	}
	Opcode regOp = addressOf ? Opcode::LOADV_rA_rB_rC : Opcode::LOADC_rA_rB_rC;
	Int32 nameReg = AllocReg();
	_emitter.EmitAB(Opcode::LOAD_rA_kBC, nameReg, nameIdx,
		Interp("r{} = name for {}", nameReg, comment));
	_emitter.EmitABC(regOp, resultReg, srcReg, nameReg, comment);
	FreeReg(nameReg);
}
Int32 CodeGeneratorStorage::Visit(IdentifierNode node) {
	return VisitIdentifier(node, Boolean(false));
}
Int32 CodeGeneratorStorage::Visit(AssignmentNode node) {
	if (_targetReg > 0) {
		if (Error.IsNull()) Error = ErrorTypes::CompilerError(StringUtils::Format("unexpected target register {0} in assignment", _targetReg), FileName, _emitter.CurrentLine());
	}

	if (_globalScope) return VisitGlobalAssignment(node);
	if (IsSpilled(node.Variable())) return VisitSpilledAssignment(node);

	// Get or allocate register for this variable.
	Int32 varReg;
	Boolean isNew = !_variableRegs.TryGetValue(node.Variable(), &varReg);
	if (isNew) {
		// Hmm.  Should we allocate a new register for this variable, or
		// just claim the target register as our storage?  I'm going to alloc
		// a new one for now, because I can't be sure the caller won't free
		// the target register when done.  But we should probably return to
		// this later and see if we can optimize it more.
		varReg = TakeVarReg(node.Variable());
		// No register left for another variable: this one lives in the frame's
		// variable map from here on, in this function and every later one that
		// mentions it.
		if (varReg < 0) {
			MarkSpilled(node.Variable());
			return VisitSpilledAssignment(node);
		}
	}

	// A first assignment whose RHS names the same variable is an error: see
	// VisitIdentifier, which reports it.  The test is definite assignment, not
	// isNew -- isNew asks whether the name has a register anywhere in this
	// function, which stays true after a conditional body even though the
	// assignment in it may never have run.  Arm _localOnlyName before compiling
	// the RHS and disarm it after; nested function bodies compile with their own
	// CodeGenerator, so it cannot leak into one.
	//
	// Inside a loop there is a third state between "certainly assigned" and "not
	// assigned yet": a sibling branch of an `if` may have created the local on an
	// earlier iteration.  `result = result * item` in the else arm of the usual
	// accumulator idiom means that local, not some nonlocal the author never
	// mentioned, so it compiles rather than erroring.  It takes a register already
	// claimed to reach this state: while the name is only reserved, no path has
	// assigned it, and `n = n + 1` in a loop body stays the error it should be.
	//
	// The rule itself does not weaken -- reading a nonlocal to seed an unqualified
	// local is still forbidden -- it just moves to run time, where the answer is
	// known.  VisitIdentifier emits a CHKNAME ahead of the read, so a path that
	// reaches it with the local still unassigned raises Undefined Local Identifier
	// instead of quietly picking up whatever nonlocal shares the name.
	Boolean localOnly = !IsDefinitelyAssigned(node.Variable());
	Boolean deferred = localOnly && !isNew && MayBeAssignedByEarlierIteration(node.Variable());

	// Creating a variable whose name the RHS may read through `locals`/`outer`/
	// `globals` is the one case where the NAME op has to wait: NAME is not a
	// passive binding, and letting it run first would show the RHS a half-created
	// variable.  The RHS then has to land in a temp so the copy can follow the
	// NAME (see below).  The routes that get here are the dynamic-scope one, which
	// MayReadVar reports conservatively (ScopeNode always answers true), and the
	// deferred sibling-branch read; a bare read anywhere else is the error above.
	//
	// This is only about *creating* a variable.  Once it exists, the RHS should
	// read its register, so NAME stays ahead of the RHS and no temp is needed --
	// "x = x + 1" compiles straight into x's register.  Guarding the destination
	// against a RHS that overwrites it before reading its operands is a separate
	// concern, handled by IsLiveVariableReg in Visit(ListNode)/Visit(MapNode).
	//
	// The test is whether a NAME already dominates, which is exactly when
	// EnsureNamed below has nothing to emit and so nothing to order against.  A
	// brand-new variable is one case; the other is the sibling-branch read above,
	// where the register exists but the name is not established on this path, and
	// running its NAME first would show the read an unwritten register instead of
	// letting it fall back to the enclosing scope.
	Boolean useTemp = !IsRegisterNamed(node.Variable()) && node.Value().MayReadVar(node.Variable());

	// Emit a NAME op unless one already dominates this point.  This must run
	// on every path that assigns the variable, including conditional branches
	// (e.g. the else clause of a single-line if), or the variable would be
	// undefined at runtime when only that path executes.
	if (!useTemp) EnsureNamed(node.Variable(), varReg);
	// If the RHS is a function expression, note the current function count so we
	// can assign the variable name to the resulting FuncDef afterward.
	FunctionNode rhsFunc = As<FunctionNode, FunctionNodeStorage>(node.Value());
	Int32 funcIndexBeforeRHS = _functions.Count();

	String savedLocalOnly = _localOnlyName;
	Boolean savedDeferred = _localOnlyDeferred;
	if (localOnly) {
		_localOnlyName = node.Variable();
		_localOnlyDeferred = deferred;
	}

	if (useTemp) {
		Int32 tempReg = AllocReg();
		Int32 rhsReg = CompileInto(node.Value(), tempReg);
		_localOnlyName = savedLocalOnly;
		_localOnlyDeferred = savedDeferred;
		// NAME is not a passive binding: via MapToRegister it imports any existing
		// value for this name out of the frame's live LocalVarMap into the
		// register.  Copying the temp in afterwards overwrites that stale import
		// with the value we just computed, so the copy must follow the NAME.
		EnsureNamed(node.Variable(), varReg);
		_emitter.EmitABC(Opcode::LOAD_rA_rB, varReg, rhsReg, 0, Interp("r{} = r{}", varReg, rhsReg));
		FreeReg(tempReg);
	} else {
		CompileInto(node.Value(), varReg);  // get RHS directly into the variable's register
		_localOnlyName = savedLocalOnly;
		_localOnlyDeferred = savedDeferred;
	}

	// The variable exists from here on, so nested expressions in later statements
	// may read its register directly.
	if (isNew) _variableRegs[node.Variable()] = varReg;

	// If the RHS was a function expression, give that FuncDef the variable name.
	if (!IsNull(rhsFunc) && funcIndexBeforeRHS < _functions.Count()) {
		FuncDef rhsFuncDef = _functions[funcIndexBeforeRHS];
		if (!IsNull(rhsFuncDef)) rhsFuncDef.set_Name(node.Variable());
	}

	// Note that we don't FreeReg(varReg) here, as we need this register to
	// continue to serve as the storage for this variable for the life of
	// the function.  (TODO: or until some lifetime analysis determines that
	// the variable will never be read again.)

	// BUT, if varReg is not the explicit target register, then we need to copy
	// the value there as well.  Not sure why that would ever be the case (since
	// assignment can't be used in an expression in MiniScript).  So:
	return varReg;
}
Int32 CodeGeneratorStorage::VisitGlobalAssignment(AssignmentNode node) {
	// If the RHS is a function expression, note the current function count so
	// we can name the resulting FuncDef afterward.
	FunctionNode rhsFunc = As<FunctionNode, FunctionNodeStorage>(node.Value());
	Int32 funcIndexBeforeRHS = _functions.Count();

	Int32 valueReg = AllocReg();
	CompileInto(node.Value(), valueReg);

	if (!IsNull(rhsFunc) && funcIndexBeforeRHS < _functions.Count()) {
		FuncDef rhsFuncDef = _functions[funcIndexBeforeRHS];
		if (!IsNull(rhsFuncDef)) rhsFuncDef.set_Name(node.Variable());
	}

	EmitGlobalStore(node.Variable(), valueReg);
	return valueReg;
}
Int32 CodeGeneratorStorage::VisitSpilledAssignment(AssignmentNode node) {
	FunctionNode rhsFunc = As<FunctionNode, FunctionNodeStorage>(node.Value());
	Int32 funcIndexBeforeRHS = _functions.Count();

	String savedLocalOnly = _localOnlyName;
	Boolean savedDeferred = _localOnlyDeferred;
	if (!IsDefinitelyAssigned(node.Variable())) {
		_localOnlyName = node.Variable();
		_localOnlyDeferred = Boolean(false);
	}

	Int32 valueReg = AllocReg();
	CompileInto(node.Value(), valueReg);

	_localOnlyName = savedLocalOnly;
	_localOnlyDeferred = savedDeferred;

	if (!IsNull(rhsFunc) && funcIndexBeforeRHS < _functions.Count()) {
		FuncDef rhsFuncDef = _functions[funcIndexBeforeRHS];
		if (!IsNull(rhsFuncDef)) rhsFuncDef.set_Name(node.Variable());
	}

	EmitSpilledStore(node.Variable(), valueReg);
	// The variable exists from here on, but through the map rather than a
	// register -- the same state `locals.x = ...` leaves behind, and recorded
	// the same way.
	PushName(node.Variable(), Boolean(false));
	return valueReg;
}
Int32 CodeGeneratorStorage::Visit(IndexedAssignmentNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 containerReg = node.Target().Accept(_this);
	Int32 indexReg = node.Index().Accept(_this);

	Int32 valueReg;
	if (!IsNull(node.CompoundOp())) {
		// Compound assignment, e.g. `a[i] += v`: read through the registers
		// already holding the container and index, so that those expressions
		// are evaluated only once.  The read is the same one `a[i]` or `a.x`
		// would do on its own, so a getter is called when present.
		valueReg = AllocReg();
		String readDesc = Interp("{}[{}]", node.Target().ToStr(), node.Index().ToStr());
		EmitAccessOrInvoke(valueReg, containerReg, indexReg, Boolean(false), node.IsDotAccess(), node.Target(), readDesc);
		Int32 rhsReg = node.Value().Accept(_this);
		Opcode op = ArithOpcode(node.CompoundOp());
		if (op == Opcode::NOOP) {
			if (Error.IsNull()) Error = ErrorTypes::CompilerError("unknown compound assignment operator", FileName, _emitter.CurrentLine());
		} else {
			_emitter.EmitABC(op, valueReg, valueReg, rhsReg,
				Interp("r{} = {} {} {}", valueReg, readDesc, node.CompoundOp(), node.Value().ToStr()));
		}
		FreeReg(rhsReg);
	} else {
		// If the RHS is a function expression, note the current function count so we
		// can assign a name to the resulting FuncDef afterward.
		FunctionNode rhsFunc = As<FunctionNode, FunctionNodeStorage>(node.Value());
		Int32 funcIndexBeforeRHS = _functions.Count();

		valueReg = node.Value().Accept(_this);

		// If the RHS was a function expression, give it the LHS name.
		if (!IsNull(rhsFunc) && funcIndexBeforeRHS < _functions.Count()) {
			FuncDef rhsFuncDef = _functions[funcIndexBeforeRHS];
			if (!IsNull(rhsFuncDef) && !IsNull(node.LHSName())) {
				rhsFuncDef.set_Name(node.LHSName());
			}
		}
	}

	EmitPropertyStore(node, containerReg, indexReg, valueReg);

	// `locals.x = ...` creates local x as surely as `x = ...` does, so a later
	// `x = x + 1` is reading a variable that exists.  Record it (no register is
	// bound, hence the false flag; the read still goes through the frame's
	// variable map).  Only for a constant name: `locals[expr]` names nothing we
	// can know here.  At global scope `locals` is the globals table, which has
	// no register-based naming at all.
	if (!_globalScope) {
		ScopeNode scopeTarget = As<ScopeNode, ScopeNodeStorage>(node.Target());
		StringNode nameIndex = As<StringNode, StringNodeStorage>(node.Index());
		if (!IsNull(scopeTarget) && !IsNull(nameIndex) && scopeTarget.Scope() == ScopeType::Locals) {
			NoteLocalsDeclared(nameIndex.Value());
		}
	}

	FreeReg(valueReg);
	FreeReg(indexReg);
	return containerReg;
}
void CodeGeneratorStorage::EmitPropertyStore(IndexedAssignmentNode node,Int32 containerReg,Int32 indexReg,Int32 valueReg) {
	String desc = node.ToStr();

	// `super.x = v` splits the two halves of the operation apart: the setter
	// is looked up starting at super (so it finds the *parent's* setter, or
	// none, rather than the one currently running), but the plain store it
	// falls back to lands on self.  That combination is what makes
	// `super.x = value` mean "do the ordinary storage" inside a setter.
	SuperNode superTarget = As<SuperNode, SuperNodeStorage>(node.Target());
	Int32 storeReg = containerReg;
	if (!IsNull(superTarget)) storeReg = GetSelfReg();

	Int32 setterReg = AllocReg();
	_emitter.EmitABC(Opcode::SETRFIND_rA_rB_rC, setterReg, containerReg, indexReg,
		Interp("r{} = setter for {}, if any", setterReg, node.Index().ToStr()));
	if (!IsNull(superTarget)) {
		_emitter.EmitA(Opcode::SETSELF_rA, storeReg, "preserve self for super setter");
	}

	Int32 plainStore = _emitter.CreateLabel();
	Int32 afterStore = _emitter.CreateLabel();
	_emitter.EmitBranch(Opcode::BRFALSE_rA_iBC, setterReg, plainStore, "no setter: store normally");

	// The RHS goes into a register of its own for the call, because
	// EmitCallSequence frees the argument registers it is given and the
	// plain-store path below still needs valueReg.
	Int32 argReg = AllocReg();
	_emitter.EmitABC(Opcode::LOAD_rA_rB, argReg, valueReg, 0, Interp("r{} = setter argument", argReg));
	List<Int32> argRegs =  List<Int32>::New();
	argRegs.Add(argReg);
	Int32 resultReg = EmitCallSequence(setterReg, argRegs, -1, Interp("setter {}=", node.Index().ToStr()));
	// A setter's return value is discarded, which puts it under the same rule
	// as a bare expression statement (see EmitDiscardCheck): an error thrown
	// away here is one nobody could ever catch, so halt on it.  Any other
	// value is simply ignored.
	_emitter.EmitA(Opcode::ERRCHK_rA, resultReg, "halt if the setter returned an uncaught error");
	FreeReg(resultReg);
	FreeReg(setterReg);
	_emitter.EmitJump(Opcode::JUMP_iABC, afterStore, "setter handled the assignment");

	_emitter.PlaceLabel(plainStore);
	_emitter.EmitABC(Opcode::IDXSET_rA_rB_rC, storeReg, indexReg, valueReg, desc);
	_emitter.PlaceLabel(afterStore);
}
Opcode CodeGeneratorStorage::ArithOpcode(String op) {
	if (op == Op::PLUS) return Opcode::ADD_rA_rB_rC;
	if (op == Op::MINUS) return Opcode::SUB_rA_rB_rC;
	if (op == Op::TIMES) return Opcode::MUL_rA_rB_rC;
	if (op == Op::DIVIDE) return Opcode::DIV_rA_rB_rC;
	if (op == Op::MOD) return Opcode::MOD_rA_rB_rC;
	if (op == Op::POWER) return Opcode::POW_rA_rB_rC;
	return Opcode::NOOP;
}
Int32 CodeGeneratorStorage::Visit(UnaryOpNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	if (node.Op() == Op::ADDRESS_OF) {
		// Special case: lookup without function call (address-of)
		IdentifierNode ident = As<IdentifierNode, IdentifierNodeStorage>(node.Operand());
		if (!IsNull(ident)) return VisitIdentifier(ident, Boolean(true));
		MemberNode member = As<MemberNode, MemberNodeStorage>(node.Operand());
		if (!IsNull(member)) return VisitMember(member, Boolean(true));
		IndexNode index = As<IndexNode, IndexNodeStorage>(node.Operand());
		if (!IsNull(index)) return VisitIndex(index, Boolean(true));
		// On anything else, @ has no effect.
		return node.Operand().Accept(_this);
	}
		
	Int32 resultReg = GetTargetOrAlloc();  // Capture target before any recursive calls

	Int32 operandReg = node.Operand().Accept(_this);

	if (node.Op() == Op::MINUS) {
		// Negate: result = 0 - operand
		Int32 zeroReg = AllocReg();
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, zeroReg, 0, "r{zeroReg} = 0 (for negation)");
		_emitter.EmitABC(Opcode::SUB_rA_rB_rC, resultReg, zeroReg, operandReg, Interp("r{} = -{}", resultReg, node.Operand().ToStr()));
		FreeReg(zeroReg);
		FreeReg(operandReg);
		return resultReg;
	} else if (node.Op() == Op::NOT) {
		// Fuzzy logic NOT: 1 - AbsClamp01(operand)
		_emitter.EmitABC(Opcode::NOT_rA_rB, resultReg, operandReg, 0, Interp("not {}", node.Operand().ToStr()));
		FreeReg(operandReg);
		return resultReg;
	} else if (node.Op() == Op::NEW) {
		// new: create a map with __isa set to the operand
		_emitter.EmitABC(Opcode::NEW_rA_rB, resultReg, operandReg, 0, Interp("new {}", node.Operand().ToStr()));
		FreeReg(operandReg);
		return resultReg;
	}

	// Unknown unary operator - move operand to result if needed
	if (Error.IsNull()) Error = ErrorTypes::CompilerError("unknown unary operator", FileName, _emitter.CurrentLine());
	if (operandReg != resultReg) {
		_emitter.EmitABC(Opcode::LOAD_rA_rB, resultReg, operandReg, 0, "move to target");
		FreeReg(operandReg);
	}
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(BinaryOpNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// 'and'/'or' use short-circuit evaluation: the right operand is not
	// evaluated if the left operand alone determines the result.
	if (node.Op() == Op::AND || node.Op() == Op::OR) {
		return CompileShortCircuit(node);
	}

	Int32 resultReg = GetTargetOrAlloc();  // Capture target before any recursive calls
	Int32 leftReg = node.Left().Accept(_this);
	Int32 rightReg = node.Right().Accept(_this);

	Opcode op = Opcode::NOOP;
	String opSymbol = "?";

	if (node.Op() == Op::PLUS) {
		op = Opcode::ADD_rA_rB_rC;
		opSymbol = "+";
	} else if (node.Op() == Op::MINUS) {
		op = Opcode::SUB_rA_rB_rC;
		opSymbol = "-";
	} else if (node.Op() == Op::TIMES) {
		op = Opcode::MUL_rA_rB_rC;
		opSymbol = "*";
	} else if (node.Op() == Op::DIVIDE) {
		op = Opcode::DIV_rA_rB_rC;
		opSymbol = "/";
	} else if (node.Op() == Op::MOD) {
		op = Opcode::MOD_rA_rB_rC;
		opSymbol = "%";
	} else if (node.Op() == Op::LESS_THAN) {
		op = Opcode::LT_rA_rB_rC;
		opSymbol = "<";
	} else if (node.Op() == Op::LESS_EQUAL) {
		op = Opcode::LE_rA_rB_rC;
		opSymbol = "<=";
	} else if (node.Op() == Op::EQUALS) {
		op = Opcode::EQ_rA_rB_rC;
		opSymbol = "==";
	} else if (node.Op() == Op::NOT_EQUAL) {
		op = Opcode::NE_rA_rB_rC;
		opSymbol = "!=";
	} else if (node.Op() == Op::GREATER_THAN) {
		// a > b is same as b < a
		op = Opcode::LT_rA_rB_rC;
		opSymbol = ">";
		// Swap operands
		Int32 temp = leftReg;
		leftReg = rightReg;
		rightReg = temp;
	} else if (node.Op() == Op::GREATER_EQUAL) {
		// a >= b is same as b <= a
		op = Opcode::LE_rA_rB_rC;
		opSymbol = ">=";
		// Swap operands
		Int32 temp = leftReg;
		leftReg = rightReg;
		rightReg = temp;
	} else if (node.Op() == Op::POWER) {
		op = Opcode::POW_rA_rB_rC;
		opSymbol = "^";
	} else if (node.Op() == Op::ISA) {
		op = Opcode::ISA_rA_rB_rC;
		opSymbol = "isa";
	}

	if (op != Opcode::NOOP) {
		_emitter.EmitABC(op, resultReg, leftReg, rightReg,
			Interp("r{} = {} {} {}", resultReg, node.Left().ToStr(), opSymbol, node.Right().ToStr()));
	}

	FreeReg(rightReg);
	FreeReg(leftReg);
	return resultReg;
}
Int32 CodeGeneratorStorage::CompileShortCircuit(BinaryOpNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Boolean isAnd = (node.Op() == Op::AND);
	Int32 resultReg = GetTargetOrAlloc();
	Int32 doneLabel = _emitter.CreateLabel();

	Int32 leftReg = node.Left().Accept(_this);

	if (isAnd) {
		// 'and': error left -> result is the error; false left -> result 0;
		// true left -> evaluate right and combine with the fuzzy AND op.
		Int32 errLabel = _emitter.CreateLabel();
		Int32 zeroLabel = _emitter.CreateLabel();
		_emitter.EmitBranch(Opcode::BRERR_rA_iBC, leftReg, errLabel, "short-circuit 'and': left is error");
		_emitter.EmitBranch(Opcode::BRFALSE_rA_iBC, leftReg, zeroLabel, "short-circuit 'and': left is false");

		Int32 rightReg = node.Right().Accept(_this);
		_emitter.EmitABC(Opcode::AND_rA_rB_rC, resultReg, leftReg, rightReg,
			Interp("r{} = {} and {}", resultReg, node.Left().ToStr(), node.Right().ToStr()));
		FreeReg(rightReg);
		_emitter.EmitJump(Opcode::JUMP_iABC, doneLabel, "skip short-circuit value");

		_emitter.PlaceLabel(errLabel);
		_emitter.EmitABC(Opcode::LOAD_rA_rB, resultReg, leftReg, 0,
			Interp("r{} = {} (error short-circuit)", resultReg, node.Left().ToStr()));
		_emitter.EmitJump(Opcode::JUMP_iABC, doneLabel, "skip short-circuit value");

		_emitter.PlaceLabel(zeroLabel);
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, resultReg, 0, Interp("r{} = 0 (short-circuit)", resultReg));
	} else {
		// 'or': error left -> evaluate right (the fuzzy OR op returns the
		// right operand); a fully-true left -> result 1; otherwise evaluate
		// right and combine with the fuzzy OR op.  The result is 1 only when
		// the left operand's fuzzy value is >= 1 (a partial value like 0.5
		// must NOT short-circuit, since 0.5 or x is genuinely fuzzy).  We
		// test that by negating: not(left) is false exactly when left is
		// fully true, which reduces the question to a plain BRFALSE.
		Int32 oneLabel = _emitter.CreateLabel();
		Int32 evalLabel = _emitter.CreateLabel();
		_emitter.EmitBranch(Opcode::BRERR_rA_iBC, leftReg, evalLabel, "short-circuit 'or': left is error");
		Int32 notReg = AllocReg();
		_emitter.EmitABC(Opcode::NOT_rA_rB, notReg, leftReg, 0, Interp("r{} = not {}", notReg, node.Left().ToStr()));
		_emitter.EmitBranch(Opcode::BRFALSE_rA_iBC, notReg, oneLabel, "short-circuit 'or': left is fully true");
		FreeReg(notReg);

		_emitter.PlaceLabel(evalLabel);
		Int32 rightReg = node.Right().Accept(_this);
		_emitter.EmitABC(Opcode::OR_rA_rB_rC, resultReg, leftReg, rightReg,
			Interp("r{} = {} or {}", resultReg, node.Left().ToStr(), node.Right().ToStr()));
		FreeReg(rightReg);
		_emitter.EmitJump(Opcode::JUMP_iABC, doneLabel, "skip short-circuit value");

		_emitter.PlaceLabel(oneLabel);
		_emitter.EmitAB(Opcode::LOAD_rA_iBC, resultReg, 1, Interp("r{} = 1 (short-circuit)", resultReg));
	}

	FreeReg(leftReg);
	_emitter.PlaceLabel(doneLabel);
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(ComparisonChainNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 resultReg = GetTargetOrAlloc();

	// Evaluate ALL operands first (each exactly once)
	List<Int32> valueRegs =  List<Int32>::New();
	for (Int32 i = 0; i < node.Operands().Count(); i++) {
		valueRegs.Add(node.Operands()[i].Accept(_this));
	}

	// First comparison → resultReg
	EmitComparison(node.Operators()[0], resultReg, valueRegs[0], valueRegs[1]);

	// Each subsequent comparison: compute into tempReg, multiply with resultReg
	for (Int32 i = 1; i < node.Operators().Count(); i++) {
		Int32 tempReg = AllocReg();
		EmitComparison(node.Operators()[i], tempReg, valueRegs[i], valueRegs[i + 1]);
		_emitter.EmitABC(Opcode::MUL_rA_rB_rC, resultReg, resultReg, tempReg, "chain AND");
		FreeReg(tempReg);
	}

	// Free operand registers
	for (Int32 i = 0; i < valueRegs.Count(); i++) {
		FreeReg(valueRegs[i]);
	}

	return resultReg;
}
void CodeGeneratorStorage::EmitComparison(String op,Int32 destReg,Int32 leftReg,Int32 rightReg) {
	if (op == Op::LESS_THAN) {
		_emitter.EmitABC(Opcode::LT_rA_rB_rC, destReg, leftReg, rightReg, "chain <");
	} else if (op == Op::LESS_EQUAL) {
		_emitter.EmitABC(Opcode::LE_rA_rB_rC, destReg, leftReg, rightReg, "chain <=");
	} else if (op == Op::GREATER_THAN) {
		_emitter.EmitABC(Opcode::LT_rA_rB_rC, destReg, rightReg, leftReg, "chain >");
	} else if (op == Op::GREATER_EQUAL) {
		_emitter.EmitABC(Opcode::LE_rA_rB_rC, destReg, rightReg, leftReg, "chain >=");
	} else if (op == Op::EQUALS) {
		_emitter.EmitABC(Opcode::EQ_rA_rB_rC, destReg, leftReg, rightReg, "chain ==");
	} else if (op == Op::NOT_EQUAL) {
		_emitter.EmitABC(Opcode::NE_rA_rB_rC, destReg, leftReg, rightReg, "chain !=");
	}
}
Int32 CodeGeneratorStorage::Visit(CallNode node) {
	// Capture target register if one was specified (don't allocate yet)
	Int32 explicitTarget = _targetReg;
	_targetReg = -1;

	// Check if the function is a known local variable
	Int32 funcVarReg;
	if (_variableRegs.TryGetValue(node.Function(), &funcVarReg)) {
		// Known local: ARGBLK + ARGs + CALL_rA_rB_rC
		return CompileUserCall(node, funcVarReg, explicitTarget);
	}

	// Not a known local — fetch the funcref by name, without auto-invoking it
	// (so, the LOADV/GLOADV side of the pair rather than LOADC/GLOADC).
	Int32 funcReg = AllocReg();
	EmitFreeLoad(Boolean(true), funcReg, node.Function(),
		Interp("r{} = @{} (runtime lookup)", funcReg, node.Function()));

	Int32 result = CompileUserCall(node, funcReg, explicitTarget);
	FreeReg(funcReg);
	return result;
}
Int32 CodeGeneratorStorage::CompileUserCall(CallNode node,Int32 funcVarReg,Int32 explicitTarget) {
	List<Int32> argRegs = CompileArguments(node.Arguments());
	return EmitCallSequence(funcVarReg, argRegs, explicitTarget, Interp("call {}", node.Function()));
}
List<Int32> CodeGeneratorStorage::CompileArguments(List<ASTNode> arguments) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	List<Int32> argRegs =  List<Int32>::New();
	for (Int32 i = 0; i < arguments.Count(); i++) {
		argRegs.Add(arguments[i].Accept(_this));
	}
	return argRegs;
}
Int32 CodeGeneratorStorage::EmitCallSequence(Int32 funcReg,List<Int32> argRegs,Int32 explicitTarget,String comment) {
	Int32 argCount = argRegs.Count();

	// Emit ARGBLK + ARG instructions
	_emitter.EmitABC(Opcode::ARGBLK_iABC, 0, 0, argCount, Interp("argblock {}", argCount));
	for (Int32 i = 0; i < argCount; i++) {
		_emitter.EmitA(Opcode::ARG_rA, argRegs[i], Interp("arg {}", i));
	}

	// Determine callee frame base (past all our used registers)
	Int32 calleeBase = _maxRegUsed + 1;
	// The base is an operand, so it has the same 8-bit ceiling everything else
	// does.  Nothing can spill to make room for it, so this is an error like
	// running out of temps -- and for the same reason, it takes a function with
	// hundreds of live variables to reach.
	if (calleeBase > MaxRegIndex) {
		if (Error.IsNull()) {
			Error = ErrorTypes::CompilerError("out of registers: statement too complex", FileName, _emitter.CurrentLine());
		}
		calleeBase = MaxRegIndex;
	}
	_emitter.ReserveRegister(calleeBase);

	// Determine result register
	Int32 resultReg = (explicitTarget >= 0) ? explicitTarget : AllocReg();

	// Emit CALL: result in rA, callee frame at rB, funcref in rC
	_emitter.EmitABC(Opcode::CALL_rA_rB_rC, resultReg, calleeBase, funcReg,
		Interp("{}, result to r{}", comment, resultReg));

	// Free argument registers
	for (Int32 i = 0; i < argCount; i++) {
		FreeReg(argRegs[i]);
	}

	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(GroupNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// Groups just delegate to their inner expression
	return node.Expression().Accept(_this);
}
Int32 CodeGeneratorStorage::Visit(ListNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 listReg = GetTargetOrAlloc();

	// LIST writes its destination before the elements are evaluated, so if the
	// destination holds a live variable, an element that reads that variable would
	// see the new (empty) list instead -- e.g. "x = [x]" would build a list
	// containing itself.  Build in a temp and copy at the end.
	Int32 buildReg = listReg;
	if (IsLiveVariableReg(listReg)) buildReg = AllocReg();

	// Create a list with the given number of elements
	Int32 count = node.Elements().Count();
	_emitter.EmitAB(Opcode::LIST_rA_iBC, buildReg, count, Interp("r{} = new list[{}]", buildReg, count));

	// Push each element onto the list
	for (Int32 i = 0; i < count; i++) {
		Int32 elemReg = node.Elements()[i].Accept(_this);
		_emitter.EmitABC(Opcode::PUSH_rA_rB, buildReg, elemReg, 0, Interp("push element {} onto r{}", i, buildReg));
		FreeReg(elemReg);
	}

	if (buildReg != listReg) {
		_emitter.EmitABC(Opcode::LOAD_rA_rB, listReg, buildReg, 0, Interp("r{} = r{}", listReg, buildReg));
		FreeReg(buildReg);
	}

	return listReg;
}
Int32 CodeGeneratorStorage::Visit(MapNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 mapReg = GetTargetOrAlloc();

	// As in Visit(ListNode): MAP writes its destination before the keys and values
	// are evaluated, so build in a temp when the destination is live.
	Int32 buildReg = mapReg;
	if (IsLiveVariableReg(mapReg)) buildReg = AllocReg();

	// Create a map
	Int32 count = node.Keys().Count();
	_emitter.EmitAB(Opcode::MAP_rA_iBC, buildReg, count, Interp("new map[{}]", count));

	// Set each key-value pair
	for (Int32 i = 0; i < count; i++) {
		Int32 keyReg = node.Keys()[i].Accept(_this);
		Int32 valueReg = node.Values()[i].Accept(_this);
		_emitter.EmitABC(Opcode::IDXSET_rA_rB_rC, buildReg, keyReg, valueReg, Interp("map[{}] = {}", node.Keys()[i].ToStr(), node.Values()[i].ToStr()));
		FreeReg(valueReg);
		FreeReg(keyReg);
	}

	if (buildReg != mapReg) {
		_emitter.EmitABC(Opcode::LOAD_rA_rB, mapReg, buildReg, 0, Interp("r{} = r{}", mapReg, buildReg));
		FreeReg(buildReg);
	}

	return mapReg;
}
Int32 CodeGeneratorStorage::Visit(IndexNode node) {
	return VisitIndex(node, Boolean(false));
}
Int32 CodeGeneratorStorage::VisitIndex(IndexNode node,bool addressOf) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 resultReg = GetTargetOrAlloc();  // Capture target before any recursive calls
	Int32 targetReg = node.Target().Accept(_this);
	Int32 indexReg = node.Index().Accept(_this);
	String comment = Interp("{}[{}]", node.Target().ToStr(), node.Index().ToStr());

	EmitAccessOrInvoke(resultReg, targetReg, indexReg, addressOf, Boolean(false), node.Target(), comment);

	FreeReg(indexReg);
	FreeReg(targetReg);
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(SliceNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 resultReg = GetTargetOrAlloc();
	Int32 containerReg = node.Target().Accept(_this);

	// Allocate two consecutive registers for start and end indices
	Int32 startReg = AllocConsecutiveRegs(2);
	Int32 endReg = startReg + 1;

	if (!IsNull(node.StartIndex())) {
		CompileInto(node.StartIndex(), startReg);
	} else {
		_emitter.EmitA(Opcode::LOADNULL_rA, startReg, Interp("r{} = null (slice start)", startReg));
	}

	if (!IsNull(node.EndIndex())) {
		CompileInto(node.EndIndex(), endReg);
	} else {
		_emitter.EmitA(Opcode::LOADNULL_rA, endReg, Interp("r{} = null (slice end)", endReg));
	}

	_emitter.EmitABC(Opcode::SLICE_rA_rB_rC, resultReg, containerReg, startReg,
		Interp("r{} = {}[{}]", resultReg, node.Target().ToStr(), node.ToStr()));

	FreeReg(endReg);
	FreeReg(startReg);
	FreeReg(containerReg);
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(MemberNode node) {
	return VisitMember(node, Boolean(false));
}
Int32 CodeGeneratorStorage::VisitMember(MemberNode node,bool addressOf) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	Int32 resultReg = GetTargetOrAlloc();
	Int32 targetReg = node.Target().Accept(_this);
	Int32 indexReg = AllocReg();
	Int32 constIdx = _emitter.AddConstant(Value::make_string(node.Member()));
	_emitter.EmitAB(Opcode::LOAD_rA_kBC, indexReg, constIdx, Interp("r{} = \"{}\"", indexReg, node.Member()));
	String comment = Interp("{}.{}", node.Target().ToStr(), node.Member());

	EmitAccessOrInvoke(resultReg, targetReg, indexReg, addressOf, Boolean(true), node.Target(), comment);

	FreeReg(indexReg);
	FreeReg(targetReg);
	return resultReg;
}
void CodeGeneratorStorage::EmitAccessOrInvoke(Int32 resultReg,Int32 targetReg,Int32 indexReg,bool addressOf,bool isDotAccess,ASTNode targetNode,String comment) {
	if (!isDotAccess) {
		String at = addressOf ? "@" : "";
		_emitter.EmitABC(Opcode::IDXGET_rA_rB_rC, resultReg, targetReg, indexReg, Interp("{}{}", at, comment));
	} else if (addressOf) {
		_emitter.EmitABC(Opcode::INDEX_rA_rB_rC, resultReg, targetReg, indexReg,
			Interp("@{}", comment));
	} else {
		_emitter.EmitABC(Opcode::METHFIND_rA_rB_rC, resultReg, targetReg, indexReg, comment);
		SuperNode superTarget = As<SuperNode, SuperNodeStorage>(targetNode);
		if (!IsNull(superTarget)) {
			Int32 selfReg = GetSelfReg();
			_emitter.EmitA(Opcode::SETSELF_rA, selfReg, Interp("preserve self for super access"));
		}
		_emitter.EmitA(Opcode::CALLIFREF_rA, resultReg, Interp("auto-invoke if funcref"));
	}
}
Int32 CodeGeneratorStorage::Visit(ExprCallNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// Capture and clear _targetReg up front, so that evaluating the
	// receiver/function expression doesn't accidentally consume it.
	Int32 explicitTarget = _targetReg;
	_targetReg = -1;

	// Check if the function expression is a member access or index operation
	// on a map — if so, this is a method call and we need to set self/super.
	MemberNode memberTarget = As<MemberNode, MemberNodeStorage>(node.Function());
	if (!IsNull(memberTarget)) {
		// obj.method() via ExprCallNode — treat as method call
		SuperNode superTarget = As<SuperNode, SuperNodeStorage>(memberTarget.Target());
		bool preserveSelf = (!IsNull(superTarget));
		Int32 receiverReg = memberTarget.Target().Accept(_this);
		_targetReg = explicitTarget;  // restore for EmitMethodCall
		Int32 resultReg = EmitMethodCall(receiverReg, memberTarget.Member(), node.Arguments(), preserveSelf);
		FreeReg(receiverReg);
		return resultReg;
	}

	IndexNode indexTarget = As<IndexNode, IndexNodeStorage>(node.Function());
	if (!IsNull(indexTarget)) {
		// obj[key]() — treat as method call if key is a string
		SuperNode superTarget = As<SuperNode, SuperNodeStorage>(indexTarget.Target());
		bool preserveSelf = (!IsNull(superTarget));

		// Evaluate receiver and key
		Int32 receiverReg = indexTarget.Target().Accept(_this);
		Int32 keyReg = indexTarget.Index().Accept(_this);

		// Compile arguments before the method lookup, so that a METHFIND
		// emitted while evaluating an argument can't clobber the pending
		// self/super context for this call.
		List<Int32> argRegs = CompileArguments(node.Arguments());

		// Use METHFIND instead of INDEX
		Int32 funcReg = AllocReg();
		_emitter.EmitABC(Opcode::METHFIND_rA_rB_rC, funcReg, receiverReg, keyReg,
			Interp("r{} = method lookup", funcReg));

		// For super[key]() calls, preserve self
		if (preserveSelf) {
			Int32 selfReg = GetSelfReg();
			_emitter.EmitA(Opcode::SETSELF_rA, selfReg, Interp("preserve self for super call"));
		}

		FreeReg(keyReg);
		Int32 resultReg = EmitCallSequence(funcReg, argRegs, explicitTarget, "method call via index");
		FreeReg(funcReg);
		FreeReg(receiverReg);
		return resultReg;
	}

	// Regular function call (not a method call)
	// Evaluate the function expression to get the funcref
	Int32 funcReg2 = node.Function().Accept(_this);

	List<Int32> argRegs2 = CompileArguments(node.Arguments());
	Int32 resultReg2 = EmitCallSequence(funcReg2, argRegs2, explicitTarget, "call expr");
	FreeReg(funcReg2);

	return resultReg2;
}
Int32 CodeGeneratorStorage::Visit(MethodCallNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// Capture and clear _targetReg up front, so that evaluating the
	// receiver doesn't accidentally consume it.
	Int32 explicitTarget = _targetReg;
	_targetReg = -1;

	// Check if the target is 'super' — if so, preserve current self
	SuperNode superTarget = As<SuperNode, SuperNodeStorage>(node.Target());
	bool preserveSelf = (!IsNull(superTarget));

	// Evaluate receiver
	Int32 receiverReg = node.Target().Accept(_this);

	// Restore _targetReg so EmitMethodCall places the result there
	_targetReg = explicitTarget;

	// Emit method call
	Int32 resultReg = EmitMethodCall(receiverReg, node.Method(), node.Arguments(), preserveSelf);

	FreeReg(receiverReg);
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(WhileNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// The loop is rotated: the condition is tested once on the way in, and again
	// at the bottom of the body, so the steady state costs one branch per
	// iteration instead of a branch plus an unconditional jump.
	//
	//       [evaluate condition]     <-- preheader copy
	//       BRFALSE condReg, afterLoop
	//       [hoisted NAME ops]
	//   top:
	//       [body statements]
	//   continueTarget:
	//       [evaluate condition]     <-- back-edge copy
	//       BRTRUE condReg, top
	//   afterLoop:
	//
	// The condition runs the same number of times as in the straight-line
	// layout, just relocated, so side effects in it are unaffected.  What the
	// rotation buys beyond the branch is the preheader: code that runs once, and
	// only when the body is going to run at least once.  That is where a NAME op
	// for a variable the body creates belongs -- see HoistableBodyNames.
	//
	// Compiling the condition twice is also more accurate than compiling it
	// once.  The back-edge copy sees the body's variables, so a condition
	// mentioning one reads the local it now is, while the preheader copy still
	// reaches the enclosing scope -- which is what each point actually means.
	Boolean alwaysRuns = IsAlwaysTrue(node.Condition());

	Int32 top = _emitter.CreateLabel();
	Int32 continueTarget = _emitter.CreateLabel();
	Int32 afterLoop = _emitter.CreateLabel();

	// `continue` goes to the back-edge test, not to the top of the body: it means
	// "next iteration", and the test decides whether there is one.
	_loopExitLabels.Add(afterLoop);
	_loopContinueLabels.Add(continueTarget);
	BeginLoopNames();

	// Give the body's new variables their registers before compiling the
	// condition, so the condition allocates around them rather than on top of
	// them; the back edge below re-runs the condition after the body.  See
	// ReserveBodyVarRegs.
	List<String> reserved = ReserveBodyVarRegs(node.Body());

	// Preheader: the entry test.  A constant-true condition needs none -- the
	// body always runs -- and emitting one would only add dead code.
	if (!alwaysRuns) {
		Int32 condReg = node.Condition().Accept(_this);
		_emitter.EmitBranch(Opcode::BRFALSE_rA_iBC, condReg, afterLoop, "skip loop if false");
		FreeReg(condReg);
	}

	// Still in the preheader, and past the entry test: the body runs from here.
	Int32 nameMark = EmitHoistedNames(HoistableBodyNames(node.Body()));

	_emitter.PlaceLabel(top);
	CompileConditionalBody(node.Body());

	// Back edge.  The body's registers are still reserved, so the test allocates
	// around them the way the preheader copy did.
	_emitter.PlaceLabel(continueTarget);
	ResetTempRegisters();
	if (node.Condition().Line() != 0) _emitter.set_CurrentLine(node.Condition().Line());
	if (alwaysRuns) {
		_emitter.EmitJump(Opcode::JUMP_iABC, top, "loop back");
	} else {
		Int32 backReg = node.Condition().Accept(_this);
		_emitter.EmitBranch(Opcode::BRTRUE_rA_iBC, backReg, top, "loop back if true");
		FreeReg(backReg);
	}

	ReleaseBodyVarRegs(reserved);
	_emitter.PlaceLabel(afterLoop);

	// The hoisted names live only for the duration of the loop: reaching here by
	// way of the entry test means the preheader's NAME ops never ran.  Dropping
	// them before EndLoopNames leaves it free to restore any that every `break`
	// agreed on, which is sound because a break implies the body ran.
	PopNamesTo(nameMark);

	_loopExitLabels.RemoveAt(_loopExitLabels.Count() - 1);
	_loopContinueLabels.RemoveAt(_loopContinueLabels.Count() - 1);
	EndLoopNames(alwaysRuns);

	// While loops don't produce a value
	return -1;
}
Int32 CodeGeneratorStorage::Visit(IfNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// If statement generates:
	//       [evaluate condition]
	//       BRFALSE condReg, elseLabel (or afterIf if no else)
	//       [then body]
	//       JUMP afterIf
	//   elseLabel:
	//       [else body]
	//   afterIf:

	Int32 afterIf = _emitter.CreateLabel();
	Int32 elseLabel = (node.ElseBody().Count() > 0) ? _emitter.CreateLabel() : afterIf;

	// Evaluate condition
	Int32 condReg = node.Condition().Accept(_this);

	// Branch to else (or afterIf) if condition is false
	_emitter.EmitBranch(Opcode::BRFALSE_rA_iBC, condReg, elseLabel, "if condition false, jump to else");
	FreeReg(condReg);

	// Compile "then" body.  With no else there is a path around it, so its
	// assignments are forgotten; with an else, MergeBranchNames decides.
	if (node.ElseBody().Count() == 0) {
		CompileConditionalBody(node.ThenBody());
	} else {
		Int32 mark = _namedStack.Count();
		CompileBody(node.ThenBody());

		// Take the then arm's names off the stack before compiling the else arm:
		// the else arm is an alternative path, not a continuation, so nothing the
		// then arm assigned is in scope for it.
		List<String> thenNames =  List<String>::New();
		List<Boolean> thenIsReg =  List<Boolean>::New();
		for (Int32 i = mark; i < _namedStack.Count(); i++) {
			thenNames.Add(_namedStack[i]);
			thenIsReg.Add(_namedIsReg[i]);
		}
		PopNamesTo(mark);

		_emitter.EmitJump(Opcode::JUMP_iABC, afterIf, "jump past else");

		// Place else label
		_emitter.PlaceLabel(elseLabel);

		// Compile "else" body
		CompileBody(node.ElseBody());

		MergeBranchNames(mark, thenNames, thenIsReg,
			EndsAbruptly(node.ThenBody()), EndsAbruptly(node.ElseBody()));
	}

	// Place afterIf label
	_emitter.PlaceLabel(afterIf);

	// If statements don't produce a value
	return -1;
}
Int32 CodeGeneratorStorage::Visit(ForNode node) {
	CodeGenerator _this(std::static_pointer_cast<CodeGeneratorStorage>(shared_from_this()));
	// For loop generates (using NEXT opcode for performance):
	//   [evaluate iterable into listReg]
	//   indexReg = -1  (NEXT increments before checking)
	// loopStart:
	//   NEXT indexReg, listReg  (indexReg++; if indexReg >= len(listReg) skip next)
	//   JUMP afterLoop          (skipped unless we've reached the end)
	//   varReg = listReg[indexReg]
	//   [body statements]
	//   JUMP loopStart
	// afterLoop:
	//
	// At function scope the first NEXT/ITERGET is peeled off into a preheader, so
	// that the loop variable's NAME has somewhere to sit that runs once and only
	// when there is a first element:
	//
	//   NEXT indexReg, listReg
	//   JUMP afterLoop          (zero iterations: the variable never comes to be)
	//   varReg = listReg[indexReg]
	//   NAME varReg, "v"
	//   JUMP bodyStart
	// loopStart:
	//   ... as above ...
	// bodyStart:
	//   [body statements]
	//
	// The NAME has to dominate the body, because the body is the only place the
	// loop variable is assigned; but it must not run when the loop iterates zero
	// times, because NAME is what makes a variable exist -- emitting it ahead of
	// the loop outright left `for j in []` with a defined `j` where MiniScript 1
	// raises Undefined Identifier (bugs.md entry 6).  Peeling satisfies both, at
	// four instructions of code size and nothing per iteration.
	//
	// Global scope keeps the plain layout: top-level names are slots in the
	// Globals table, no NAME is emitted for them, and the zero-iteration case is
	// already right.

	Int32 loopStart = _emitter.CreateLabel();
	Int32 bodyStart = _emitter.CreateLabel();
	Int32 afterLoop = _emitter.CreateLabel();

	// Push labels for break and continue statements
	_loopExitLabels.Add(afterLoop);
	_loopContinueLabels.Add(loopStart);
	BeginLoopNames();

	// Evaluate iterable expression
	Int32 listReg = node.Iterable().Accept(_this);

	// Allocate hidden index register (starts at -1; NEXT will increment to 0)
	Int32 indexReg = AllocReg();
	_emitter.EmitAB(Opcode::LOAD_rA_iBC, indexReg, -1, "for loop index = -1");

	// Register listReg and indexReg as internal variables so that
	// ResetTempRegisters (called before each body statement) won't free them.
	String idxName = "__" + node.Variable() + "_idx";
	String listName = "__" + node.Variable() + "_list";
	_variableRegs[idxName] = indexReg;
	_variableRegs[listName] = listReg;

	// Get or create register for loop variable.  At global scope the loop
	// variable is a global like any other top-level name, so the register is
	// only where ITERGET drops each element on its way to the slot; it is
	// parked under an internal key so the body's ResetTempRegisters leaves it
	// alone, and it is never findable by the user's name.
	// A spilled loop variable works the same way as a global one: the register
	// is only where ITERGET drops each element on its way to the frame's
	// variable map, and it is parked under the internal key so the body cannot
	// find it by the user's name.
	Int32 varReg;
	Boolean spilledVar = Boolean(false);
	if (_globalScope) {
		varReg = AllocReg();
		_variableRegs[LoopVarRegKey(node.Variable())] = varReg;
	} else if (_variableRegs.TryGetValue(node.Variable(), &varReg)) {
		// Variable already exists
	} else if (IsSpilled(node.Variable())) {
		spilledVar = Boolean(true);
	} else {
		varReg = TakeVarReg(node.Variable());
		if (varReg < 0) {
			MarkSpilled(node.Variable());
			spilledVar = Boolean(true);
		} else {
			_variableRegs[node.Variable()] = varReg;
		}
	}
	if (spilledVar) {
		varReg = AllocReg();
		_variableRegs[LoopVarRegKey(node.Variable())] = varReg;
	}

	// Give the body's new variables their registers before compiling the body,
	// so that nothing the body frees and re-allocates can land on one of them.
	// A `for` has no condition to re-run, but its body still has a back edge:
	// an `if` inside it frees its condition temp before the arms are compiled,
	// and a variable created in an arm would otherwise be handed that same
	// register -- whereupon the next iteration's condition test overwrites the
	// value the previous iteration stored.  See ReserveBodyVarRegs.
	List<String> reserved = ReserveBodyVarRegs(node.Body());

	// Peel the first iteration's NEXT/ITERGET when the loop variable still needs
	// a NAME, so the NAME lands on a path taken only when the body will run.  If
	// a NAME already dominates -- the variable existed before the loop -- there
	// is nothing to place and the plain layout is smaller.
	Int32 nameMark = _namedStack.Count();
	// A spilled loop variable needs no peel: there is no NAME op to place, and a
	// zero-iteration loop simply never stores it, which leaves it undefined
	// afterwards exactly as the peel does for a register-bound one.
	Boolean peelFirst = !_globalScope && !spilledVar && !IsRegisterNamed(node.Variable());
	if (peelFirst) {
		_emitter.EmitABC(Opcode::NEXT_rA_rB, indexReg, listReg, 0, "index++; skip next if done");
		_emitter.EmitJump(Opcode::JUMP_iABC, afterLoop, "no iterations: leave the loop variable undefined");
		_emitter.EmitABC(Opcode::ITERGET_rA_rB_rC, varReg, listReg, indexReg,
			Interp("{} = iterget(container, index)", node.Variable()));
		EnsureNamed(node.Variable(), varReg);
		_emitter.EmitJump(Opcode::JUMP_iABC, bodyStart, "enter the body");
	}

	// Place loopStart label
	_emitter.PlaceLabel(loopStart);

	// NEXT: increment index, skip next if done
	_emitter.EmitABC(Opcode::NEXT_rA_rB, indexReg, listReg, 0, "index++; skip next if done");
	_emitter.EmitJump(Opcode::JUMP_iABC, afterLoop, "exit loop");

	// Get current element by position: varReg = iterget(listReg, indexReg)
	// For lists/strings this is the same as INDEX; for maps it returns {"key":k, "value":v}
	_emitter.EmitABC(Opcode::ITERGET_rA_rB_rC, varReg, listReg, indexReg, Interp("{} = iterget(container, index)", node.Variable()));

	// At global scope, publish the element as a global before running the body;
	// a spilled loop variable is published to the frame's variable map instead.
	if (_globalScope) EmitGlobalStore(node.Variable(), varReg);
	else if (spilledVar) EmitSpilledStore(node.Variable(), varReg);

	// Compile body statements
	_emitter.PlaceLabel(bodyStart);
	CompileConditionalBody(node.Body());

	// Jump back to loopStart
	_emitter.EmitJump(Opcode::JUMP_iABC, loopStart, "loop back");

	ReleaseBodyVarRegs(reserved);

	// Place afterLoop label
	_emitter.PlaceLabel(afterLoop);

	// The loop variable's NAME sits in the peeled first iteration, which a
	// zero-iteration loop jumps straight past, so it is not definitely assigned
	// out here -- exactly as for the names a `while` preheader binds.  Forgetting
	// it is what makes a later `d = 99` emit its own NAME instead of assuming the
	// peel's; without that, the store lands in a register no name points at and
	// the next read fails as undefined (bugs.md entry 9).
	PopNamesTo(nameMark);

	// Pop labels.  A `for` may iterate zero times, so its breaks establish
	// nothing about the code after it.
	_loopExitLabels.RemoveAt(_loopExitLabels.Count() - 1);
	_loopContinueLabels.RemoveAt(_loopContinueLabels.Count() - 1);
	EndLoopNames(Boolean(false));

	// Remove internal variable names and free the registers
	_variableRegs.Remove(idxName);
	_variableRegs.Remove(listName);
	if (_globalScope || spilledVar) {
		_variableRegs.Remove(LoopVarRegKey(node.Variable()));
		FreeReg(varReg);
	}
	FreeReg(indexReg);
	FreeReg(listReg);

	// For loops don't produce a value
	return -1;
}
Int32 CodeGeneratorStorage::Visit(BreakNode node) {
	// Break jumps to the innermost loop's exit label
	if (_loopExitLabels.Count() == 0) {
		if (Error.IsNull()) Error = ErrorTypes::CompilerError("'break' without open loop block", FileName, _emitter.CurrentLine());
		_emitter.Emit(Opcode::NOOP, "break outside loop (error)");
	} else {
		Int32 exitLabel = _loopExitLabels[_loopExitLabels.Count() - 1];
		_emitter.EmitJump(Opcode::JUMP_iABC, exitLabel, "break");
		NoteBreak();  // this path reaches the code after the loop; record what it assigns
	}
	return -1;
}
Int32 CodeGeneratorStorage::Visit(ContinueNode node) {
	// Continue jumps to the innermost loop's continue label (loop start)
	if (_loopContinueLabels.Count() == 0) {
		if (Error.IsNull()) Error = ErrorTypes::CompilerError("'continue' without open loop block", FileName, _emitter.CurrentLine());
		_emitter.Emit(Opcode::NOOP, "continue outside loop (error)");
	} else {
		Int32 continueLabel = _loopContinueLabels[_loopContinueLabels.Count() - 1];
		_emitter.EmitJump(Opcode::JUMP_iABC, continueLabel, "continue");
	}
	return -1;
}
Boolean CodeGeneratorStorage::TryEvaluateConstant(ASTNode node,Value* result) {
	*result = Value::Null;
	NumberNode numNode = As<NumberNode, NumberNodeStorage>(node);
	if (!IsNull(numNode)) {
		*result = Value(numNode.Value());
		return Boolean(true);
	}
	StringNode strNode = As<StringNode, StringNodeStorage>(node);
	if (!IsNull(strNode)) {
		*result = Value::make_string(strNode.Value());
		return Boolean(true);
	}
	IdentifierNode idNode = As<IdentifierNode, IdentifierNodeStorage>(node);
	if (!IsNull(idNode)) {
		if (idNode.Name() == "null") { *result = Value::Null; return Boolean(true); }
		if (idNode.Name() == "true") { *result = Value(1); return Boolean(true); }
		if (idNode.Name() == "false") { *result = Value(0); return Boolean(true); }
		return Boolean(false);
	}
	UnaryOpNode unaryNode = As<UnaryOpNode, UnaryOpNodeStorage>(node);
	if (!IsNull(unaryNode) && unaryNode.Op() == Op::MINUS) {
		NumberNode innerNum = As<NumberNode, NumberNodeStorage>(unaryNode.Operand());
		if (!IsNull(innerNum)) {
			*result = Value(-innerNum.Value());
			return Boolean(true);
		}
		return Boolean(false);
	}
	Value list;
	Value elemVal;
	ListNode listNode = As<ListNode, ListNodeStorage>(node);
	if (!IsNull(listNode)) {
		list = Value::make_list(listNode.Elements().Count());
		for (Int32 i = 0; i < listNode.Elements().Count(); i++) {
			if (!TryEvaluateConstant(listNode.Elements()[i], &elemVal)) return Boolean(false);
			list.Push(elemVal);
		}
		list.Freeze();
		*result = list;
		return Boolean(true);
	}
	Value map;
	Value keyVal;
	Value valVal;
	MapNode mapNode = As<MapNode, MapNodeStorage>(node);
	if (!IsNull(mapNode)) {
		map = Value::make_map(mapNode.Keys().Count());
		for (Int32 i = 0; i < mapNode.Keys().Count(); i++) {
			if (!TryEvaluateConstant(mapNode.Keys()[i], &keyVal)) return Boolean(false);
			if (!TryEvaluateConstant(mapNode.Values()[i], &valVal)) return Boolean(false);
			map.MapSet(keyVal, valVal);
		}
		map.Freeze();
		*result = map;
		return Boolean(true);
	}
	return Boolean(false);
}
Int32 CodeGeneratorStorage::Visit(FunctionNode node) {
	Int32 resultReg = GetTargetOrAlloc();

	// Reserve an index for this function in the shared list
	Int32 funcIndex = _functions.Count();
	_functions.Add(nullptr);  // placeholder

	// Create a new CodeGenerator for the inner function
	BytecodeEmitter innerEmitter =  BytecodeEmitter::New();
	CodeGenerator innerGen =  CodeGenerator::New(innerEmitter);
	innerGen.set__functions(_functions);  // share the function registry
	innerGen.set_FileName(FileName);      // share the source file name

	// Reserve r0 for return value, then set up param registers (r1, r2, ...).
	// Parameters cannot spill the way other named variables can: the caller
	// places them in registers, so there is nowhere else for them to be.
	if (node.ParamNames().Count() > MaxVarRegIndex && Error.IsNull()) {
		Error = ErrorTypes::CompilerError("too many parameters", FileName, _emitter.CurrentLine());
	}
	innerGen.AllocReg();  // r0 reserved for return value
	for (Int32 i = 0; i < node.ParamNames().Count(); i++) {
		Int32 paramReg = innerGen.AllocReg();  // r1, r2, ...
		String name = node.ParamNames()[i];
		innerGen._variableRegs()[name] = paramReg;
		Int32 nameIdx = innerEmitter.AddConstant(Value::make_string(name));
		innerEmitter.EmitAB(Opcode::NAME_rA_kBC, paramReg, nameIdx, Interp("param {}", name));
		// Params are named unconditionally at function entry, so reassigning
		// one in the body needn't re-emit NAME.
		innerGen.PushName(name, Boolean(true));
	}

	// Check for a docstring: if the first body statement is a string literal,
	// store it as the Note and skip compiling it (it's a no-op at runtime).
	String noteText = "";
	List<ASTNode> bodyToCompile = node.Body();
	if (node.Body().Count() > 0) {
		StringNode firstStmt = As<StringNode, StringNodeStorage>(node.Body()[0].Simplify());
		if (!IsNull(firstStmt)) {
			noteText = firstStmt.Value();
			bodyToCompile.RemoveAt(0);
		}
	}

	// Reserve self/super registers before compiling the body, so they
	// can't collide with recycled temporary registers.
	innerGen.ReserveSelfSuperRegs(bodyToCompile);

	// Compile the function body
	innerGen.CompileBody(bodyToCompile);
	if (Error.IsNull() && !innerGen.Error().IsNull()) Error = innerGen.Error();

	// Emit implicit RETURN at end of body
	innerEmitter.Emit(Opcode::RETURN, nullptr);

	// Finalize the inner function
	String funcName = StringUtils::Format("@f{0}", funcIndex);
	FuncDef funcDef = innerEmitter.Finalize(funcName);

	// Set the note (docstring), file name, and source location.  SourceLoc
	// uses the same "{file} line {n}" form as a stack trace entry, with the
	// same stand-in for source that has no file name of its own.
	funcDef.set_Note(noteText);
	funcDef.set_FileName(FileName);
	String sourceFile = FileName;
	if (sourceFile == "") sourceFile = "(current program)";
	funcDef.set_SourceLoc(StringUtils::Format("{0} line {1}", sourceFile, node.Line()));

	// Set parameter info on the FuncDef
	Value defaultVal;
	for (Int32 i = 0; i < node.ParamNames().Count(); i++) {
		funcDef.ParamNames().Add(Value::make_string(node.ParamNames()[i]));
		ASTNode defaultNode = node.ParamDefaults()[i];
		if (!IsNull(defaultNode)) {
			if (TryEvaluateConstant(defaultNode, &defaultVal)) {
				funcDef.ParamDefaults().Add(defaultVal);
			} else {
				if (Error.IsNull()) Error = ErrorTypes::CompilerError(StringUtils::Format("Default value for parameter '{0}' must be a constant", node.ParamNames()[i]), FileName, _emitter.CurrentLine());
				funcDef.ParamDefaults().Add(Value::Null);
			}
		} else {
			funcDef.ParamDefaults().Add(Value::Null);
		}
	}

	// If the inner function uses self/super, ensure the outer function also
	// allocates those registers so ApplyPendingContext can populate them
	// and FUNCREF can capture them for the closure.
	if (funcDef.SelfReg() >= 0) GetSelfReg();
	if (funcDef.SuperReg() >= 0) GetSuperReg();

	// Store in the compile-time function registry
	_functions[funcIndex] = funcDef;

	// Store a template funcref (no captured outer vars) in this function's
	// constant pool, and emit FUNCREF to bind it into a closure at runtime.
	Value funcTemplate = Value::make_funcref(funcDef, Value::Null);
	Int32 templateConst = _emitter.AddConstant(funcTemplate);
	_emitter.EmitAB(Opcode::FUNCREF_iA_iBC, resultReg, templateConst,
		Interp("r{} = funcref {}", resultReg, funcName));

	return resultReg;
}
Int32 CodeGeneratorStorage::GetSelfReg() {
	FuncDef fd = _emitter.PendingFunc();
	if (fd.SelfReg() >= 0) return fd.SelfReg();
	Int32 reg = AllocReg();
	_variableRegs["self"] = reg;
	// Don't emit NAME here — ApplyPendingContext sets the name at runtime
	// when called as a method. If not called as a method, the name stays
	// empty so LOADV/LOADC will fall through to outer scope lookup (closures).
	fd.set_SelfReg((Int16)reg);
	return reg;
}
Int32 CodeGeneratorStorage::GetSuperReg() {
	FuncDef fd = _emitter.PendingFunc();
	if (fd.SuperReg() >= 0) return fd.SuperReg();
	Int32 reg = AllocReg();
	_variableRegs["super"] = reg;
	// Don't emit NAME here — see GetSelfReg comment.
	fd.set_SuperReg((Int16)reg);
	return reg;
}
void CodeGeneratorStorage::ReserveSelfSuperRegs(List<ASTNode> body) {
	_scanUsesSelf = Boolean(false);
	_scanUsesSuper = Boolean(false);
	ScanNodeList(body);
	if (_scanUsesSelf) GetSelfReg();
	if (_scanUsesSuper) GetSuperReg();
}
void CodeGeneratorStorage::ScanNodeList(List<ASTNode> nodes) {
	for (Int32 i = 0; i < nodes.Count(); i++) {
		ScanNode(nodes[i]);
	}
}
void CodeGeneratorStorage::ScanNode(ASTNode node) {
	if (IsNull(node)) return;
	if (_scanUsesSuper) return;  // already found everything worth finding

	SuperNode superN = As<SuperNode, SuperNodeStorage>(node);
	if (!IsNull(superN)) {
		// A super reference also needs the self register (SETSELF preserves
		// the current self across the super call).
		_scanUsesSelf = Boolean(true);
		_scanUsesSuper = Boolean(true);
		return;
	}
	SelfNode selfN = As<SelfNode, SelfNodeStorage>(node);
	if (!IsNull(selfN)) { _scanUsesSelf = Boolean(true); return; }

	// Do not descend into nested function definitions.
	FunctionNode funcN = As<FunctionNode, FunctionNodeStorage>(node);
	if (!IsNull(funcN)) return;

	AssignmentNode assignN = As<AssignmentNode, AssignmentNodeStorage>(node);
	if (!IsNull(assignN)) { ScanNode(assignN.Value()); return; }

	IndexedAssignmentNode idxAssignN = As<IndexedAssignmentNode, IndexedAssignmentNodeStorage>(node);
	if (!IsNull(idxAssignN)) {
		ScanNode(idxAssignN.Target());
		ScanNode(idxAssignN.Index());
		ScanNode(idxAssignN.Value());
		return;
	}

	UnaryOpNode unaryN = As<UnaryOpNode, UnaryOpNodeStorage>(node);
	if (!IsNull(unaryN)) { ScanNode(unaryN.Operand()); return; }

	BinaryOpNode binN = As<BinaryOpNode, BinaryOpNodeStorage>(node);
	if (!IsNull(binN)) { ScanNode(binN.Left()); ScanNode(binN.Right()); return; }

	ComparisonChainNode cmpN = As<ComparisonChainNode, ComparisonChainNodeStorage>(node);
	if (!IsNull(cmpN)) { ScanNodeList(cmpN.Operands()); return; }

	CallNode callN = As<CallNode, CallNodeStorage>(node);
	if (!IsNull(callN)) { ScanNodeList(callN.Arguments()); return; }

	GroupNode groupN = As<GroupNode, GroupNodeStorage>(node);
	if (!IsNull(groupN)) { ScanNode(groupN.Expression()); return; }

	ListNode listN = As<ListNode, ListNodeStorage>(node);
	if (!IsNull(listN)) { ScanNodeList(listN.Elements()); return; }

	MapNode mapN = As<MapNode, MapNodeStorage>(node);
	if (!IsNull(mapN)) { ScanNodeList(mapN.Keys()); ScanNodeList(mapN.Values()); return; }

	IndexNode indexN = As<IndexNode, IndexNodeStorage>(node);
	if (!IsNull(indexN)) { ScanNode(indexN.Target()); ScanNode(indexN.Index()); return; }

	SliceNode sliceN = As<SliceNode, SliceNodeStorage>(node);
	if (!IsNull(sliceN)) {
		ScanNode(sliceN.Target());
		ScanNode(sliceN.StartIndex());
		ScanNode(sliceN.EndIndex());
		return;
	}

	MemberNode memberN = As<MemberNode, MemberNodeStorage>(node);
	if (!IsNull(memberN)) { ScanNode(memberN.Target()); return; }

	MethodCallNode methN = As<MethodCallNode, MethodCallNodeStorage>(node);
	if (!IsNull(methN)) { ScanNode(methN.Target()); ScanNodeList(methN.Arguments()); return; }

	ExprCallNode exprCallN = As<ExprCallNode, ExprCallNodeStorage>(node);
	if (!IsNull(exprCallN)) { ScanNode(exprCallN.Function()); ScanNodeList(exprCallN.Arguments()); return; }

	WhileNode whileN = As<WhileNode, WhileNodeStorage>(node);
	if (!IsNull(whileN)) { ScanNode(whileN.Condition()); ScanNodeList(whileN.Body()); return; }

	IfNode ifN = As<IfNode, IfNodeStorage>(node);
	if (!IsNull(ifN)) {
		ScanNode(ifN.Condition());
		ScanNodeList(ifN.ThenBody());
		ScanNodeList(ifN.ElseBody());
		return;
	}

	ForNode forN = As<ForNode, ForNodeStorage>(node);
	if (!IsNull(forN)) { ScanNode(forN.Iterable()); ScanNodeList(forN.Body()); return; }

	ReturnNode returnN = As<ReturnNode, ReturnNodeStorage>(node);
	if (!IsNull(returnN)) { ScanNode(returnN.Value()); return; }
}
Int32 CodeGeneratorStorage::Visit(SelfNode node) {
	Int32 resultReg = GetTargetOrAlloc();
	Int32 selfReg = GetSelfReg();
	EmitNamedLoad(Boolean(true), resultReg, selfReg, Value::selfString,
		Interp("r{} = self", resultReg));
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(SuperNode node) {
	Int32 resultReg = GetTargetOrAlloc();
	Int32 superReg = GetSuperReg();
	EmitNamedLoad(Boolean(true), resultReg, superReg, Value::superString,
		Interp("r{} = super", resultReg));
	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(ScopeNode node) {
	Int32 resultReg = GetTargetOrAlloc();
	if (node.Scope() == ScopeType::Outer) {
		_emitter.EmitA(Opcode::OUTER_rA, resultReg, Interp("r{} = outer", resultReg));
	} else if (node.Scope() == ScopeType::Globals) {
		_emitter.EmitA(Opcode::GLOBALS_rA, resultReg, Interp("r{} = globals", resultReg));
	} else {
		_emitter.EmitA(Opcode::LOCALS_rA, resultReg, Interp("r{} = locals", resultReg));
	}
	return resultReg;
}
Int32 CodeGeneratorStorage::EmitMethodCall(Int32 receiverReg,String methodKey,List<ASTNode> arguments,bool preserveSelf) {
	Int32 explicitTarget = _targetReg;
	_targetReg = -1;

	// Compile arguments first.  Evaluating an argument expression may emit
	// its own METHFIND (e.g. a member access like `self.name`), which would
	// clobber the pending self/super context.  By compiling args before the
	// method lookup, nothing comes between METHFIND and CALL to disturb it.
	List<Int32> argRegs = CompileArguments(arguments);

	// Look up the method using METHFIND (walks __isa chain, sets pending self/super)
	Int32 keyReg = AllocReg();
	Int32 constIdx = _emitter.AddConstant(Value::make_string(methodKey));
	_emitter.EmitAB(Opcode::LOAD_rA_kBC, keyReg, constIdx, Interp("r{} = \"{}\"", keyReg, methodKey));
	Int32 funcReg = AllocReg();
	_emitter.EmitABC(Opcode::METHFIND_rA_rB_rC, funcReg, receiverReg, keyReg,
		Interp("r{} = {} (method lookup)", funcReg, methodKey));
	FreeReg(keyReg);

	// For super.method() calls, override pendingSelf with the current self
	if (preserveSelf) {
		Int32 selfReg = GetSelfReg();
		_emitter.EmitA(Opcode::SETSELF_rA, selfReg, Interp("preserve self for super call"));
	}
	Int32 resultReg = EmitCallSequence(funcReg, argRegs, explicitTarget, Interp("method call {}", methodKey));
	FreeReg(funcReg);

	return resultReg;
}
Int32 CodeGeneratorStorage::Visit(ReturnNode node) {
	// Compile return value into r0, then emit RETURN
	if (!IsNull(node.Value())) {
		CompileInto(node.Value(), 0);
	}
	_emitter.Emit(Opcode::RETURN, nullptr);
	return -1;
}

} // end of namespace MiniScript
