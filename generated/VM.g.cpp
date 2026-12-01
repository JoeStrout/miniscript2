// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: VM.cs

#include "VM.g.h"
#include "value_list.h"
#include "value_string.h"
#include "Bytecode.g.h"
#include "Intrinsic.g.h"
#include "CoreIntrinsics.g.h"
#include "IOHelper.g.h"
#include "Disassembler.g.h"
#include "StringUtils.g.h"
#include "CS_value_util.h"
#include "dispatch_macros.h"
#include "vm_error.h"
#include "Interpreter.g.h"
#include "cstr_arena.h"
#include <chrono>
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif

namespace MiniScript {

CallInfo::CallInfo(Int32 returnPC,Int32 returnBase,FuncDef returnFunc,Int32 copyToReg) {
	ReturnPC = returnPC;
	ReturnBase = returnBase;
	ReturnFunc = returnFunc;
	CopyResultToReg = copyToReg;
	LocalVarMap = Value::Null;
	OuterVarMap = Value::Null;
}
CallInfo::CallInfo(Int32 returnPC,Int32 returnBase,FuncDef returnFunc,Int32 copyToReg,Value outerVars) {
	ReturnPC = returnPC;
	ReturnBase = returnBase;
	ReturnFunc = returnFunc;
	CopyResultToReg = copyToReg;
	LocalVarMap = Value::Null;
	OuterVarMap = outerVars;
}
Value CallInfo::GetLocalVarMap(List<Value> registers,List<Value> names,int baseIdx,int regCount) {
	if (LocalVarMap.IsNull()) {
		// Create a new VarMap with references to VM's stack and names arrays
		if (regCount == 0) {
			// We have no local vars at all!  Make an ordinary map.
			LocalVarMap = Value::make_map(4);	// This is safe, right?
		} else {
			LocalVarMap = Value::make_varmap(registers, names, baseIdx, regCount);
		}
	}
	return LocalVarMap;
}

PendingCallState::PendingCallState(NativeCallbackDelegate callback,FuncDef callee,Int32 calleeBase,Int32 argCount,Int32 resultIndex,Boolean ownsSavedState,Boolean hasManual,Int32 manualDepth,Value manualResult) {
	Callback = callback;
	Callee = callee;
	CalleeBase = calleeBase;
	ArgCount = argCount;
	ResultIndex = resultIndex;
	OwnsSavedState = ownsSavedState;
	HasManual = hasManual;
	ManualDepth = manualDepth;
	ManualResult = manualResult;
}

void VM::SetInterpreter(Interpreter interp) const { return get()->SetInterpreter(interp); } // NO_INLINE
void VMStorage::SetInterpreter(Interpreter interp) { // NO_INLINE
	interpreter = interp.get_storage();
}
Interpreter VM::GetInterpreter() const { return get()->GetInterpreter(); } // NO_INLINE
Interpreter VMStorage::GetInterpreter() { // NO_INLINE
	return Interpreter(interpreter);
}
const Int32 VMStorage::DefaultMaxCallDepth = 100000;
const Int32 VMStorage::MaxStackSlots = 64 * 1024 * 1024;
Globals VMStorage::GetGlobals() {
	return _globals;
}
void VMStorage::SetGlobals(Globals globals) {
	_globals = globals;
	_globalsId = (!IsNull(globals)) ? globals.Id() : 0;
}
Value VMStorage::ListType() {
	if (IsNull(_globals)) return CoreIntrinsics::ListType();
	return CoreIntrinsics::ListTypeIn(_globals);
}
Value VMStorage::StringType() {
	if (IsNull(_globals)) return CoreIntrinsics::StringType();
	return CoreIntrinsics::StringTypeIn(_globals);
}
Value VMStorage::MapType() {
	if (IsNull(_globals)) return CoreIntrinsics::MapType();
	return CoreIntrinsics::MapTypeIn(_globals);
}
Value VMStorage::NumberType() {
	if (IsNull(_globals)) return CoreIntrinsics::NumberType();
	return CoreIntrinsics::NumberTypeIn(_globals);
}
Value VMStorage::FunctionType() {
	if (IsNull(_globals)) return CoreIntrinsics::FunctionType();
	return CoreIntrinsics::FunctionTypeIn(_globals);
}
Value VMStorage::ErrorType() {
	if (IsNull(_globals)) return CoreIntrinsics::ErrorType();
	return CoreIntrinsics::ErrorTypeIn(_globals);
}
Value VMStorage::IntrinsicsMap() {
	if (_intrinsicsMap.IsNull()) {
		if (IsNull(_intrinsicSet)) SetIntrinsicSet(IntrinsicSet::Default());
		_intrinsicsMap = _intrinsicSet.MakeMap();
	}
	return _intrinsicsMap;
}
void VMStorage::SetIntrinsics(IntrinsicSet set) {
	_intrinsicSetChosen = (!IsNull(set));
	if (IsNull(set)) set = IntrinsicSet::Default();
	set.Freeze();
	SetIntrinsicSet(set);
}
IntrinsicSet VMStorage::GetIntrinsics() {
	return _intrinsicSet;
}
void VMStorage::SetIntrinsicSet(IntrinsicSet set) {
	_intrinsicSet = set;
	_intrinsics = set.Table();
	_intrinsicsMap = Value::Null;
}
void VMStorage::RequestYield() {
	yielding = Boolean(true);
	_safePointYield = Boolean(false);
}
void VMStorage::RequestSafePoint() {
	VM vm = _activeVM;
	if (!IsNull(vm)) vm.StopForSafePoint();
}
void VMStorage::StopForSafePoint() {
	if (yielding) return;	// stopping anyway, and Run checks on the way out
	yielding = Boolean(true);
	_safePointYield = Boolean(true);
}
Int64 VMStorage::MemoryHeadroom() {
	if (MemoryLimit <= 0) return Int64MaxValue;
	Int64 headroom = MemoryLimit - MemoryUsed;
	Int64 minHeadroom = MemoryLimit / 8;
	if (headroom < minHeadroom) headroom = minHeadroom;
	return headroom;
}
void VMStorage::RaiseOutOfMemory() {
	_memoryExceeded = Boolean(false);
	RaiseRuntimeError(StringUtils::Format("Out of memory: this script is using about {0} bytes, over its limit of {1}",
		MemoryUsed, MemoryLimit));
	SaveState(PC, BaseIndex, CurrentFunction);
}
double VMStorage::ElapsedTime() {
	#ifdef __APPLE__
	static double secondsPerTick = [] {
		mach_timebase_info_data_t tb;
		mach_timebase_info(&tb);
		return (double)tb.numer / tb.denom * 1e-9;
	}();
	return (double)(mach_absolute_time() - _startTicks) * secondsPerTick;
	#else
	auto now = std::chrono::steady_clock::now();
	return std::chrono::duration<double>(now - _startTime).count();
	#endif
}
	thread_local VM VMStorage::_activeVM;
VM VMStorage::ActiveVM() {
	return _activeVM;
}
Int32 VMStorage::StackSize() {
	return stack.Count();
}
List<Value> VMStorage::GetStack() {
	return stack;
}
List<Value> VMStorage::GetNames() {
	return names;
}
Int32 VMStorage::CallStackDepth() {
	return callStackTop;
}
Int32 VMStorage::GetMaxCallDepth() {
	return _maxCallDepth;
}
void VMStorage::SetMaxCallDepth(Int32 depth) {
	if (depth < 1) depth = 1;
	_maxCallDepth = depth;
	Int32 keep = depth > callStackTop ? depth : callStackTop;
	if (callStack.Count() > keep) callStack.RemoveRange(keep, callStack.Count() - keep);
}
Value VMStorage::GetStackValue(Int32 index) {
	if (index < 0 || index >= stack.Count()) return Value::Null;
	return stack[index];
}
Value VMStorage::GetStackName(Int32 index) {
	if (index < 0 || index >= names.Count()) return Value::Null;
	return names[index];
}
CallInfo VMStorage::GetCallStackFrame(Int32 index) {
	if (index < 0 || index >= callStackTop) return CallInfo(0, 0, nullptr);
	return callStack[index];
}
String VMStorage::FindShortName(Value v) {
	// Walk the global slot table directly — allocation-free and GC-safe.
	// (This used to scan @main's named registers, which is where globals
	// lived before notes/GLOBALS.md.)
	if (!IsNull(_globals)) {
		Int32 slotCount = _globals.SlotCount();
		for (Int32 i = 0; i < slotCount; i++) {
			if (!_globals.ValueAtSlot(i).RefEquals(v)) continue;
			Value slotName = _globals.NameAtSlot(i);
			if (slotName.RefEquals(v)) continue;
			String name = slotName.ToString(nullptr);
			// Skip `_` (the REPL's most recent result), as MiniScript 1.x does.
			if (name == "_") continue;
			return name;
		}
	}
	// This program's PerProgram values (type maps, modules) display by
	// their registered names, as `list`, `string`, `file`, etc.
	if (!IsNull(_globals)) {
		String ppName = _globals.PerProgramName(v);
		if (!IsNull(ppName)) return ppName;
	}
	// Fall back to the intrinsic short-name registry (host-registered names, etc.)
	return Intrinsic::GetShortName(v);
}
VMStorage::VMStorage(Int32 stackSlots,Int32 callSlots) {
	InitVM(stackSlots, callSlots);
}
void VMStorage::InitVM(Int32 stackSlots,Int32 callSlots) {
	stack =  List<Value>::New();
	names =  List<Value>::New();
	callStack =  List<CallInfo>::New();
	callStackTop = 0;
	_globals = nullptr;   // created (or adopted) at Reset
	_globalsId = 0;
	_intrinsicsMap = Value::Null;
	_pendingCallStack =  List<PendingCallState>::New();
	Error = Value::Null;

	// Initialize stack with null values
	for (Int32 i = 0; i < stackSlots; i++) {
		stack.Add(Value::Null);
		names.Add(Value::Null);		// No variable name initially
	}
	
	
	// Pre-allocate call stack capacity
	for (Int32 i = 0; i < callSlots; i++) {
		callStack.Add(CallInfo(0, 0, nullptr));
	}
	
	// Register as a source of roots for the GC system.
	_markSlot = GCManager::RegisterMarkCallback(VMStorage::MarkRoots, this);

	// Ensure that runtime errors are routed through the active VM
	vm_error_set_callback([](const char* msg) {
		VM vm = VMStorage::ActiveVM();
		if (!IsNull(vm)) vm.RaiseRuntimeError(String(msg));
	});

	// Wire code_form's short-name hook to this VM's FindShortName. The
	// hook lives in value.cpp (layer 2A) and takes a void* vm so it can
	// stay free of the VM layer; we cast back here.
	set_short_name_lookup([](void* vm_ptr, Value v) -> Value {
		String s = static_cast<VMStorage*>(vm_ptr)->FindShortName(v);
		if (s.Length() == 0) return Value::Null;
		return Value::make_string(s.c_str());
	});

	// Wire value.cpp's runtime-error constructor hook (layer 2A) to the
	// active VM's MakeRuntimeError, so errors created from operator* and
	// friends carry the runtime __isa *and* an accurate stack trace, matching
	// the C# side.  Falls back to a bare error if there is no active VM.
	set_runtime_error_maker([](const char* msg) -> Value {
		VM vm = VMStorage::ActiveVM();
		if (IsNull(vm)) return Value::make_error(Value::make_string(msg), Value::Null, Value::Null, Value::Null);
		return vm.MakeRuntimeError(String(msg));
	});

	// Wire value.cpp's stack-trace hook (layer 2A) to the active VM, so
	// ErrorTypes.RuntimeError can attach an accurate stack trace to every
	// runtime error value it creates.
	set_stack_trace_hook([]() -> Value {
		VM vm = VMStorage::ActiveVM();
		if (IsNull(vm)) return Value::Null;
		return vm.CurrentStackTrace();
	});
}
void VMStorage::CleanupVM() {
	GCManager::UnregisterMarkCallbackSlot(_markSlot);
	_markSlot = -1;
}
void VMStorage::MarkRoots(object user_data) {
	VM vm(static_cast<VMStorage*>(user_data)->shared_from_this());
	// Memory use is whatever this marking reaches first (see MemoryUsed).
	Int64 heapBytesBefore = GCManager::MarkedHeapBytes();
	Int64 internedBytesBefore = GCManager::InternedStrings.MarkedBytes();
	Int32 liveTop = (!IsNull(vm.CurrentFunction())) ? vm.BaseIndex() + vm.CurrentFunction().MaxRegs() : 0;
	for (Int32 i = 0; i < liveTop; i++) {
		GCManager::Mark(vm.stack()[i]);
		GCManager::Mark(vm.names()[i]);
	}
	// Intrinsic funcrefs are permanent GC roots (added via GCManager.AddRoot in
	// Intrinsic.EnsureBuilt), so they don't need to be marked here.
	// Mark compile-time constants of every function on the call chain.
	// Marking a function's constants reaches its nested-function templates
	// (themselves funcrefs), which cascade through GCFunction.MarkChildren —
	// so this transitively keeps the whole reachable FuncDef graph alive.
	vm.MarkFuncConstants(vm.CurrentFunction());
	// Mark LocalVarMap and OuterVarMap stored in CallInfo structs, plus the
	// caller FuncDef recorded in each frame.  These are not reachable from
	// the stack scan and must be marked explicitly.
	for (Int32 ci = 0; ci < vm.callStackTop(); ci++) {
		GCManager::Mark(vm.callStack()[ci].LocalVarMap);
		GCManager::Mark(vm.callStack()[ci].OuterVarMap);
		vm.MarkFuncConstants(vm.callStack()[ci].ReturnFunc);
	}
	GCManager::Mark(vm.ManualCallResult());
	// The error that stopped the VM, if any, so a host can still read it
	// after later collections.
	GCManager::Mark(vm.Error());
	// The global namespace is not on the register stack, so mark it here.
	// (Globals.AttachMap also roots the map directly, which covers a Globals
	// that no VM has adopted yet; this mark is what keeps it alive for a VM
	// that outlives its creator.)
	if (!IsNull(vm._globals())) GCManager::Mark(vm._globals().AsMap());
	GCManager::Mark(vm._intrinsicsMap());
	// Manual-call results saved on the pending-call stack (nested imports).
	for (Int32 pi = 0; pi < vm._pendingCallStack().Count(); pi++) {
		GCManager::Mark(vm._pendingCallStack()[pi].ManualResult);
	}

	if (GCManager::IsFullCollection()) {
		vm.set__internedBytes(GCManager::InternedStrings.MarkedBytes() - internedBytesBefore);
	}
	vm.set_MemoryUsed(GCManager::MarkedHeapBytes() - heapBytesBefore + vm._internedBytes());
	if (vm.MemoryLimit() > 0 && vm.MemoryUsed() > vm.MemoryLimit() && vm.IsRunning()) {
		// Can't raise the error here, in the middle of a collection (and
		// perhaps of an intrinsic call); stop at the next instruction instead.
		vm.set__memoryExceeded(Boolean(true));
		vm.StopForSafePoint();
	}
}
void VMStorage::MarkFuncConstants(FuncDef func) {
	if (IsNull(func)) return;
	List<Value> consts = func.Constants();
	for (Int32 i = 0; i < consts.Count(); i++) GCManager::Mark(consts[i]);
	// Global-reference names are not in the constant pool -- GSTORE and the
	// GLOAD pair carry a reference index instead -- so they need marking of
	// their own.  Names long enough to be heap strings would otherwise be
	// swept out from under a function that has not run yet.
	List<Value> gnames = func.GlobalNames();
	for (Int32 i = 0; i < gnames.Count(); i++) GCManager::Mark(gnames[i]);
}
void VMStorage::ManuallyPushCall(Int32 intrinsicCalleeBase,FuncDef importMain) {
	// Module frame sits just above the import intrinsic's 2-register frame (r0 + libname).
	Int32 calleeBase = intrinsicCalleeBase + 2;
	if (!EnsureFrame(calleeBase, importMain.MaxRegs())) return;

	// (The import intrinsic's own "libname" register name, which would
	// otherwise leak into the caller's locals, was already erased by
	// InvokeNativeCallback, as for every intrinsic.)
	for (Int32 i = 0; i < importMain.MaxRegs(); i++) {
		stack[calleeBase + i] = Value::Null;
		names[calleeBase + i] = Value::Null;
	}

	if (callStackTop >= callStack.Count() && !GrowCallStack()) return;
	callStack[callStackTop] = CallInfo(PC, BaseIndex, CurrentFunction);
	callStackTop++;

	BaseIndex = calleeBase;
	CurrentFunction = importMain;
	PC = 0;

	// Overwriting the manual-call fields is safe: InvokeNativeCallback saved
	// the outer values before invoking the intrinsic that calls us, and
	// pushes them on _pendingCallStack when that intrinsic goes pending.
	_hasPendingManualCall = Boolean(true);
	_pendingManualCallDepth = callStackTop;
	ManualCallResult = Value::Null;
}
Boolean VMStorage::PushCall(Value funcRef,List<Value> args) {
	return PushCallWithContext(funcRef, args, Value::Null, Value::Null, Boolean(true));
}
Boolean VMStorage::PushCall(Value funcRef,List<Value> args,Value selfVal) {
	return PushCallWithContext(funcRef, args, selfVal, Value::Null, Boolean(true));
}
Boolean VMStorage::PushCall(Value funcRef,List<Value> args,Value selfVal,Value superVal) {
	return PushCallWithContext(funcRef, args, selfVal, superVal, Boolean(true));
}
Boolean VMStorage::PushMethodCall(Value obj,String methodName,List<Value> args) {
	if (!CanPushCall()) return Boolean(false);
	Value found;
	Value superVal;
	Int32 kind = LookupMember(obj, Value::make_string(methodName), &found, &superVal);
	if (kind == MemberMissing) return Boolean(false);	// (error already raised)
	if (!found.IsFuncRef()) {
		ManualCallResult = found;
		_pushedCallDone = Boolean(true);
		return Boolean(true);
	}
	if (kind == MemberMethod) return PushCallWithContext(found, args, obj, superVal, Boolean(false));
	return PushCallWithContext(found, args, Value::Null, Value::Null, Boolean(false));
}
Value VMStorage::SuperForMethod(Value obj,Value funcRef) {
	Value current = obj;
	Value iterVal;
	for (Int32 depth = 0; depth < 256 && current.IsMap(); depth++) {
		MapIterator iter = current.Iterator();
		while (map_iterator_next(&iter, nullptr, &iterVal)) {
			if (iterVal.RefEquals(funcRef)) return current.MapGet(Value::magicIsA);
		}
		current = current.MapGet(Value::magicIsA);
	}
	return obj.MapGet(Value::magicIsA);
}
Boolean VMStorage::CanPushCall() {
	if (_nativeFrameTop == 0) {
		RaiseRuntimeError("PushCall: must be called from inside an intrinsic");
		return Boolean(false);
	}
	if (callStackTop != _nativeCallStackTop || _pushedCallDone) {
		RaiseRuntimeError("PushCall: only one call may be pushed per invocation of an intrinsic");
		return Boolean(false);
	}
	return Boolean(true);
}
Boolean VMStorage::PushCallWithContext(Value funcRef,List<Value> args,Value selfVal,Value superVal,Boolean defaultSuper) {
	if (!CanPushCall()) return Boolean(false);
	if (!funcRef.IsFuncRef()) {
		RaiseRuntimeError("PushCall: value is not a function reference");
		return Boolean(false);
	}
	FuncDef callee = funcRef.FunctionDef();
	if (IsNull(callee)) {
		RaiseRuntimeError("PushCall: invalid function reference");
		return Boolean(false);
	}
	Boolean hasSelf = !selfVal.IsNull();
	Value superArg = superVal;
	if (hasSelf && defaultSuper && superArg.IsNull()) superArg = SuperForMethod(selfVal, funcRef);
	Int32 argCount = (IsNull(args)) ? 0 : args.Count();
	Int32 paramCount = callee.ParamNames().Count();
	// As in a dot-call, self is passed as the first argument to a callee
	// whose first parameter is named "self".
	Int32 selfParam = (hasSelf && paramCount > 0 && callee.ParamNames()[0] == Value::selfString) ? 1 : 0;

	// An intrinsic callee has no bytecode to push; just call it, and have
	// InvokeNativeCallback re-invoke our caller at once with the result.
	if (!IsNull(callee.NativeCallback())) {
		List<Value> callArgs =  List<Value>::New();
		if (selfParam > 0) callArgs.Add(selfVal);
		for (Int32 i = 0; i < argCount; i++) callArgs.Add(args[i]);
		Value result = RunFunction(funcRef, callArgs);
		if (!IsRunning) return Boolean(false);	// (it raised an error)
		ManualCallResult = result;
		_pushedCallDone = Boolean(true);
		return Boolean(true);
	}

	if (argCount + selfParam > paramCount) {
		RaiseRuntimeError(StringUtils::Format(
			"PushCall: too many arguments: got {0}, expected {1}", argCount + selfParam, paramCount));
		return Boolean(false);
	}
	if (callStackTop >= callStack.Count() && !GrowCallStack()) return Boolean(false);
	// The callee's frame goes just above the calling intrinsic's frame, so
	// the intrinsic's arguments are intact when it is re-invoked.
	Int32 calleeBase = _nativeFrameTop;
	if (!EnsureFrame(calleeBase, callee.MaxRegs())) return Boolean(false);

	// Set up the callee frame, as CALL does (ProcessArguments, SetupCallFrame,
	// then the self/super registers).
	for (Int32 i = 0; i < argCount; i++) {
		stack[calleeBase + 1 + selfParam + i] = args[i];
		names[calleeBase + 1 + selfParam + i] = callee.ParamNames()[selfParam + i];
	}
	SetupCallFrame(argCount, selfParam, calleeBase, callee);
	if (selfParam > 0) {
		stack[calleeBase + 1] = selfVal;
		names[calleeBase + 1] = Value::selfString;
	}
	if (hasSelf && callee.SelfReg() >= 0) {
		stack[calleeBase + callee.SelfReg()] = selfVal;
		names[calleeBase + callee.SelfReg()] = Value::selfString;
	}
	if (hasSelf && callee.SuperReg() >= 0) {
		stack[calleeBase + callee.SuperReg()] = superArg;
		names[calleeBase + callee.SuperReg()] = Value::superString;
	}

	// Push a frame that returns to the intrinsic's caller (where execution
	// stands now) and writes no register; the result goes to
	// ManualCallResult instead, via the manual-call sentinel, which also
	// stops RunInner on return so that Run re-invokes the intrinsic.
	callStack[callStackTop] = CallInfo(PC, BaseIndex, CurrentFunction, -1, funcRef.OuterVars());
	callStackTop++;
	BaseIndex = calleeBase;
	CurrentFunction = callee;
	PC = 0;
	_hasPendingManualCall = Boolean(true);
	_pendingManualCallDepth = callStackTop;
	ManualCallResult = Value::Null;
	return Boolean(true);
}
void VMStorage::SetVar(String varName,Value value) {
	Value targetMap = GetCurrentLocalVarMap(BaseIndex, CurrentFunction.MaxRegs());
	targetMap.MapSet(varName, value);
}
Value VMStorage::RunFunction(Value funcRef,List<Value> args) {
	VM _this(std::static_pointer_cast<VMStorage>(shared_from_this()));
	if (!funcRef.IsFuncRef()) {
		RaiseRuntimeError("RunFunction: value is not a function reference");
		return Value::Null;
	}
	FuncDef callee = funcRef.FunctionDef();
	if (IsNull(callee)) {
		RaiseRuntimeError("RunFunction: invalid function reference");
		return Value::Null;
	}
	Int32 argCount = args.Count();
	Int32 paramCount = callee.ParamNames().Count();
	if (argCount > paramCount) {
		RaiseRuntimeError(StringUtils::Format(
			"RunFunction: too many arguments: got {0}, expected {1}", argCount, paramCount));
		return Value::Null;
	}

	// Choose a callee base above every currently-live register.  During a
	// native callback, _nativeFrameTop is the top of the calling intrinsic's
	// frame; between top-level Run batches it is 0, so we also consider the
	// current frame's top.  The max is safe in both situations.
	Int32 safeTop = BaseIndex + (!IsNull(CurrentFunction) ? CurrentFunction.MaxRegs() : 0);
	Int32 calleeBase = _nativeFrameTop > safeTop ? _nativeFrameTop : safeTop;
	if (!EnsureFrame(calleeBase, callee.MaxRegs())) return Value::Null;
	// (The push slot is at least 1, allowing for the phantom @main frame below.)
	Int32 pushSlot = callStackTop < 1 ? 1 : callStackTop;
	if (pushSlot >= callStack.Count() && !GrowCallStack()) return Value::Null;

	// Set up the callee frame, writing each register exactly once (mirrors
	// ProcessArguments + SetupCallFrame).  r0 is the return register; the
	// parameters occupy r1..rParamCount (bound args first, then defaults for
	// any missing); registers beyond the parameters are cleared.
	stack[calleeBase] = Value::Null;
	names[calleeBase] = Value::Null;
	for (Int32 i = 0; i < argCount; i++) {
		stack[calleeBase + 1 + i] = args[i];
		names[calleeBase + 1 + i] = callee.ParamNames()[i];
	}
	for (Int32 i = argCount; i < paramCount; i++) {
		stack[calleeBase + 1 + i] = callee.ParamDefaults()[i];
		names[calleeBase + 1 + i] = callee.ParamNames()[i];
	}
	for (Int32 i = paramCount + 1; i < callee.MaxRegs(); i++) {
		stack[calleeBase + i] = Value::Null;
		names[calleeBase + i] = Value::Null;
	}

	// The callee must not yield (there is no later to come back in), so we
	// watch the yielding flag -- but it may already be set by the outer
	// script, e.g. if the host calls us between frames after a yield.  So
	// we clear it just before running the callee (below), and restore it
	// when we are done.
	Boolean savedYielding = yielding;

	// A native intrinsic has no bytecode to run, so it needs none of the
	// state-saving and RunInner driving below: its arguments are already in
	// place, and invoking the callback IS the call.  This mirrors what CALL
	// does for an intrinsic (see AutoInvokeFuncRef), minus the frame push --
	// there is nothing for the callback to return *to*.
	if (!IsNull(callee.NativeCallback())) {
		ClearNames(calleeBase, callee.MaxRegs());	// (see InvokeNativeCallback)
		Value refused = RefusedErrorArg(callee, calleeBase);
		if (!refused.IsNull()) {
			if (!callee.AffectsState()) return refused;
			RaiseUncaughtError(refused);
			return Value::Null;
		}
		Context context = Context(
			*this,
			stack,
			calleeBase,
			argCount,
			callee.ParamNames());
		// Record this intrinsic's frame, exactly as InvokeNativeCallback does,
		// so a RunFunction or PushCall made from within this callback in turn
		// lands above it.
		Int32 savedNativeTop = _nativeFrameTop;
		Int32 savedNativeCallStackTop = _nativeCallStackTop;
		_nativeFrameTop = calleeBase + callee.MaxRegs();
		_nativeCallStackTop = callStackTop;
		Int32 callStackTopBefore = callStackTop;
		Boolean outerHasManual = _hasPendingManualCall;
		Int32 outerManualDepth = _pendingManualCallDepth;
		Value outerManualResult = ManualCallResult;
		CStrArena::Mark _cstrArenaMark = CStrArena::GetMark();
		yielding = Boolean(false);
		_pushedCallDone = Boolean(false);
		IntrinsicResult ir = callee.NativeCallback()(context, IntrinsicResult::Null);
		while (!ir.done && _pushedCallDone) {	// (see InvokeNativeCallback)
			_pushedCallDone = Boolean(false);
			ir = callee.NativeCallback()(context, IntrinsicResult(ir.result, Boolean(false)));
		}
		_pushedCallDone = Boolean(false);
		CStrArena::Reset(_cstrArenaMark);
		_nativeFrameTop = savedNativeTop;
		_nativeCallStackTop = savedNativeCallStackTop;
		// A not-done result means "invoke me again later", which the normal
		// CALL path services from Run's continuation loop.  There is no later
		// here: the host is blocked waiting for this value.  Say so, rather
		// than spinning (which would hang on an intrinsic like import, whose
		// continuation needs bytecode to run in between).
		if (!ir.done) {
			yielding = savedYielding;
			UndoManualPush(callStackTopBefore, outerHasManual, outerManualDepth, outerManualResult);
			RaiseRuntimeError(StringUtils::Format(
				"{0} can't be used inside a synchronous callback (RunFunction), since it needs to wait",
				callee.Name()));
			return Value::Null;
		}
		if (yielding) {
			yielding = savedYielding;
			RaiseRuntimeError("can't yield inside a synchronous callback (RunFunction)");
			return Value::Null;
		}
		yielding = savedYielding;
		return ir.result;
	}

	// Save the outer execution state that the nested run will overwrite.
	Int32 savedPC = PC;
	Int32 savedBase = BaseIndex;
	FuncDef savedFunc = CurrentFunction;
	Boolean savedRunning = IsRunning;
	Int32 savedCallStackTop = callStackTop;
	Boolean savedHasManual = _hasPendingManualCall;
	Int32 savedManualDepth = _pendingManualCallDepth;
	Value savedManualResult = ManualCallResult;
	Value savedError = Error;
	Value savedSelf = pendingSelf;
	Value savedSuper = pendingSuper;
	Boolean savedHasCtx = hasPendingContext;

	// Push a return frame carrying the funcref's closure context, then switch
	// instance execution state to the callee.  The pushed CallInfo records the
	// outer state and uses CopyResultToReg = -1, so RETURN restores us without
	// writing a result into any outer register (we read ManualCallResult).
	// If @main has already returned, callStackTop is 0; pushing there would
	// put the callee in @main's slot, where it would run as top-level code
	// (locals == globals, no shadowing checks).  So stand in a phantom @main
	// frame underneath it -- the same shape as calling in while @main is
	// paused at a yield.  callStackTop is restored from savedCallStackTop
	// below.  Issue #52.
	callStackTop = pushSlot;
	callStack[callStackTop] = CallInfo(savedPC, savedBase, savedFunc, -1, funcRef.OuterVars());
	callStackTop++;
	Int32 runDepth = callStackTop;

	BaseIndex = calleeBase;
	CurrentFunction = callee;
	PC = 0;
	IsRunning = Boolean(true);
	pendingSelf = Value::Null;
	pendingSuper = Value::Null;
	hasPendingContext = Boolean(false);

	// Arm the manual-call sentinel so RETURN stops RunInner when THIS frame
	// returns (callStackTop == _pendingManualCallDepth - 1) instead of
	// continuing into the outer program.
	_hasPendingManualCall = Boolean(true);
	_pendingManualCallDepth = runDepth;
	ManualCallResult = Value::Null;

	// Drive the VM until our pushed call completes.  Normally one RunInner is
	// enough (the sentinel exits the instant our frame returns); the loop is
	// belt-and-suspenders should RunInner exit early for any other reason.
	// The one early exit we must catch is a yield: RunInner stops at the
	// next instruction and would keep stopping there, so looping again would
	// hang.  An intrinsic going pending is caught in InvokeNativeCallback
	// (see _runFunctionDepth).
	VM previousVM = _activeVM;
	_activeVM = _this;
	_runFunctionDepth++;
	yielding = Boolean(false);
	while (_hasPendingManualCall && IsRunning) {
		RunInner(0, 0);
		if (_safePointYield) {
			// Stopped for a safe point, not a yield.  Collecting here isn't safe
			// (the calling intrinsic may hold Values the GC can't see), so leave
			// any collection to the outer Run; just check the memory limit.
			_safePointYield = Boolean(false);
			yielding = Boolean(false);
			if (_memoryExceeded) RaiseOutOfMemory();
			continue;
		}
		if (yielding && IsRunning) {
			RaiseRuntimeError("can't yield inside a synchronous callback (RunFunction)");
			// Attach the stack trace now, at the yield point; RunInner has
			// already saved its state, so no later SaveState would do it
			// before we restore the outer state below.
			SaveState(PC, BaseIndex, CurrentFunction);
		}
	}
	_runFunctionDepth--;
	_activeVM = previousVM;
	yielding = savedYielding;

	Value result = ManualCallResult;
	Value callError = Error;

	// Restore the interrupted outer execution state.
	PC = savedPC;
	BaseIndex = savedBase;
	CurrentFunction = savedFunc;
	IsRunning = savedRunning;
	callStackTop = savedCallStackTop;
	_hasPendingManualCall = savedHasManual;
	_pendingManualCallDepth = savedManualDepth;
	ManualCallResult = savedManualResult;
	pendingSelf = savedSelf;
	pendingSuper = savedSuper;
	hasPendingContext = savedHasCtx;

	// If the nested call raised a runtime error, surface it on the outer run
	// (so RunUntilDone reports it and stops); otherwise keep the outer error.
	if (callError.IsError()) {
		Error = callError;
		IsRunning = Boolean(false);
	} else {
		Error = savedError;
	}

	return result;
}
void VMStorage::Reset(List<FuncDef> allFunctions) {
	Reset(allFunctions, nullptr);
}
void VMStorage::Reset(List<FuncDef> allFunctions,Globals globals) {
	if (!IsNull(globals)) _globals = globals;
	if (IsNull(_globals)) _globals = Globals::Create();
	_globalsId = _globals.Id();

	// Locate @main.  All other functions are reachable from @main via its
	// constant pool (nested-function templates), so the VM keeps no
	// functions list — it just needs the entry point.
	FuncDef mainFunc = nullptr;
	for (Int32 i = 0; i < allFunctions.Count(); i++) {
		if (allFunctions[i].Name() == "@main") mainFunc = allFunctions[i];
	}

	// Intrinsics: the host's set, or else the default (shared, and rebuilt
	// only when intrinsics are registered).
	if (!_intrinsicSetChosen) SetIntrinsicSet(IntrinsicSet::Default());

	// Basic validation
	if (IsNull(mainFunc)) {
		IOHelper::Print("ERROR: No @main function found in VM.Reset");
		return;
	}

	if (mainFunc.Code().Count() == 0) {
		IOHelper::Print("Entry function has no code");
		return;
	}

	// Initialize execution state
	BaseIndex = 0;			  // entry executes at stack base
	PC = 0;				 // start at entry code
	CurrentFunction = mainFunc;
	IsRunning = Boolean(true);
	callStackTop = 0;
	// Push @main's own execution-context frame at callStack[0], so that real
	// function calls start at callStack[1], callStack[2], etc. and depth 0 is
	// recognizable as top level.  ReturnFunc is set to @main by convention for
	// this slot (it has no caller to record).
	callStack[0] = CallInfo(0, 0, mainFunc);
	callStackTop = 1;
	Error = Value::Null;
	ExitRequested = Boolean(false);
	ExitCode = 0;
	CyclesExecuted = 0;
	MemoryUsed = 0;
	_internedBytes = 0;
	_memoryExceeded = Boolean(false);
	_safePointYield = Boolean(false);
	pendingSelf = Value::Null;
	pendingSuper = Value::Null;
	hasPendingContext = Boolean(false);

	// Clear any pending intrinsic/manual-call state left over from an aborted run.
	_pendingCallback = nullptr;
	_hasPendingManualCall = Boolean(false);
	_pendingOwnsSavedState = Boolean(false);
	_pendingCallStack.Clear();

	EnsureFrame(BaseIndex, CurrentFunction.MaxRegs());

	// Start the run timer (e.g. for the `time` intrinsic)
	_startTime = std::chrono::steady_clock::now();
	#ifdef __APPLE__
	_startTicks = mach_absolute_time();
	#endif

	if (DebugMode) {
		IOHelper::Print(StringUtils::Format("VM Reset: Executing {0}", mainFunc.Name()));
	}
}
void VMStorage::Stop() {
	IsRunning = Boolean(false);
}
void VMStorage::RequestExit(Int32 resultCode) {
	ExitRequested = Boolean(true);
	ExitCode = resultCode;
	IsRunning = Boolean(false);
}
void VMStorage::ClearExitRequest() {
	ExitRequested = Boolean(false);
	ExitCode = 0;
}
void VMStorage::RaiseRuntimeError(String message) {
	Error = ErrorTypes::RuntimeError(message);
	_errorStackPending = Boolean(true);
	IsRunning = Boolean(false);
}
void VMStorage::RaiseRuntimeError(String format,Value arg) {
	RaiseRuntimeError(StringUtils::Format(format, arg));
}
void VMStorage::FinalizeErrorStackTrace() {
	_errorStackPending = Boolean(false);
	if (!Error.IsError()) return;
	Value stack = CurrentFunction ? BuildStackTrace() : Value::Null;
	Int32 idx = Error.ItemIndex();
	GCError ge = GCManager::Errors.Get(idx);
	GCManager::Errors.SetFields(idx, ge.Message, ge.Inner, stack, ge.Isa);
}
void VMStorage::RaiseRuntimeError(Value error) {
	Error = error;
	IsRunning = Boolean(false);
}
Value VMStorage::CurrentStackTrace() {
	if (!CurrentFunction) return Value::Null;
	return BuildStackTrace();
}
Value VMStorage::MakeRuntimeError(String message) {
	return ErrorTypes::RuntimeError(message);
}
IntrinsicResult VMStorage::RaiseUncaughtError(Value error) {
	String msg = StringUtils::Format("Uncaught {0}", error.Message());
	RaiseRuntimeError(msg);
	return IntrinsicResult::Null;
}
bool VMStorage::ReportRuntimeError() {
	if (Error.IsNull()) return Boolean(false);
	IOHelper::Print(ErrorTypes::DescribeError(Error));
	return Boolean(true);
}
Value VMStorage::BuildStackTrace() {
	Value result = Value::make_list(8);
	Int32 callSitePC = PC - 1;
	if (callSitePC < 0) callSitePC = 0;
	String curFile = CurrentFunction.FileName();
	if (curFile == "") curFile = "(current program)";
	result.Push(Value::make_string(StringUtils::Format("{0} line {1}", curFile, CurrentFunction.GetLineNumber(callSitePC))));
	// callStack[0] is @main's own frame (not a caller), so stop at i=1.
	for (Int32 i = CallStackDepth() - 1; i >= 1; i--) {
		CallInfo ci = GetCallStackFrame(i);
		FuncDef callerFunc = ci.ReturnFunc;
		Int32 callerPC = ci.ReturnPC - 1;
		if (callerPC < 0) callerPC = 0;
		String callerFile = callerFunc.FileName();
		if (callerFile == "") callerFile = "(current program)";
		result.Push(Value::make_string(StringUtils::Format("{0} line {1}", callerFile, callerFunc.GetLineNumber(callerPC))));
	}
	result.Freeze();
	return result;
}
List<FuncDef> VMStorage::GetFunctions() {
	List<FuncDef> result =  List<FuncDef>::New();
	CollectFunctions(CurrentFunction, result);
	return result;
}
void VMStorage::CollectFunctions(FuncDef func,List<FuncDef> outList) {
	if (IsNull(func)) return;
	for (Int32 i = 0; i < outList.Count(); i++) {
		if (outList[i].Name() == func.Name()) return;  // already collected
	}
	outList.Add(func);
	List<Value> consts = func.Constants();
	for (Int32 i = 0; i < consts.Count(); i++) {
		if (consts[i].IsFuncRef()) CollectFunctions(consts[i].FunctionDef(), outList);
	}
}
Int32 VMStorage::SelfParamOffset(const FuncDef& callee) {
	if (hasPendingContext && callee.ParamNames().Count() > 0 && callee.ParamNames()[0] == Value::selfString) {
		return 1;
	}
	return 0;
}
Int32 VMStorage::ProcessArguments(Int32 argCount,Int32 selfParam,Int32 startPC,Int32 callerBase,Int32 calleeBase,const FuncDef& callee,const List<UInt32>& code) {
	Int32 paramCount = callee.ParamNames().Count();

	// Step 1: Validate argument count (selfParam accounts for the injected self)
	if (argCount + selfParam > paramCount) {
		RaiseRuntimeError(StringUtils::Format("Too many arguments: got {0}, expected {1}",
						  argCount + selfParam, paramCount));
		return -1;
	}

	// Step 2-3: Process ARG instructions, copying values to parameter registers
	// Note: Parameters start at r1 (r0 is reserved for return value)
	// selfParam offsets explicit args so they go after the injected self parameter
	Int32 currentPC = startPC;
	Value argValue = Value::Null;  // Declared outside loop for GC safety
	for (Int32 i = 0; i < argCount; i++) {
		UInt32 argInstruction = code[currentPC];
		Opcode argOp = (Opcode)BytecodeUtil::OP(argInstruction);

		argValue = Value::Null;
		if (argOp == Opcode::ARG_rA) {
			// Argument from register
			Byte srcReg = BytecodeUtil::Au(argInstruction);
			argValue = stack[callerBase + srcReg];
		} else if (argOp == Opcode::ARG_iABC) {
			// Argument immediate value
			Int32 immediate = BytecodeUtil::ABCs(argInstruction);
			argValue = Value(immediate);
		} else {
			RaiseRuntimeError("Expected ARG opcode in ARGBLK");
			return -1;
		}

		// Copy argument value to callee's parameter register and assign name
		// Parameters start at r1, so offset by 1, plus selfParam
		stack[calleeBase + 1 + selfParam + i] = argValue;
		names[calleeBase + 1 + selfParam + i] = callee.ParamNames()[selfParam + i];

		currentPC++;
	}

	return currentPC + 1; // Return PC after the CALL instruction
}
void VMStorage::ApplyPendingContext(Int32 calleeBase,const FuncDef& callee) {
	if (!hasPendingContext) return;
	if (callee.SelfReg() >= 0) {
		stack[calleeBase + callee.SelfReg()] = pendingSelf;
		names[calleeBase + callee.SelfReg()] = Value::selfString;
	}
	if (callee.SuperReg() >= 0) {
		stack[calleeBase + callee.SuperReg()] = pendingSuper;
		names[calleeBase + callee.SuperReg()] = Value::superString;
	}
	pendingSelf = Value::Null;
	pendingSuper = Value::Null;
	hasPendingContext = Boolean(false);
}
void VMStorage::SetupCallFrame(Int32 argCount,Int32 selfParam,Int32 calleeBase,const FuncDef& callee) {
	Int32 paramCount = callee.ParamNames().Count();

	// Step 4: Set up remaining parameters with default values
	// Parameters start at r1, so offset by 1
	for (Int32 i = argCount + selfParam; i < paramCount; i++) {
		stack[calleeBase + 1 + i] = callee.ParamDefaults()[i];
		names[calleeBase + 1 + i] = callee.ParamNames()[i];
	}

	// Step 5: Clear remaining registers (r0, and any beyond parameters)
	stack[calleeBase] = Value::Null;
	names[calleeBase] = Value::Null;
	for (Int32 i = paramCount + 1; i < callee.MaxRegs(); i++) {
		stack[calleeBase + i] = Value::Null;
		names[calleeBase + i] = Value::Null;
	}

	// Step 6 is handled by the caller (pushing CallInfo, switching frame, etc.)
}
Int32 VMStorage::AutoInvokeFuncRef(Value funcRefVal,Int32 resultReg,Int32 returnPC,Int32 baseIndex,FuncDef currentFunc,FuncDef* calleeOut) {
	FuncDef callee = funcRefVal.FunctionDef();
	if (IsNull(callee)) {
		RaiseRuntimeError("Auto-invoke: Invalid function reference");
		return -1;
	}

	Value outerVars = funcRefVal.OuterVars();

	Int32 calleeBase = baseIndex + currentFunc.MaxRegs();

	Int32 selfParam = SelfParamOffset(callee);

	// Bounds-check the callee frame BEFORE writing into it (covers both the
	// native and user-function paths below).
	if (!EnsureFrame(calleeBase, callee.MaxRegs())) return -1;

	// Native intrinsic: invoke callback directly, no frame push
	if (!IsNull(callee.NativeCallback())) {
		SetupCallFrame(0, selfParam, calleeBase, callee);
		if (selfParam > 0) {
			stack[calleeBase + 1] = pendingSelf;
			names[calleeBase + 1] = Value::selfString;
		}
		// Always consume the pending context, even if this intrinsic takes no
		// self; otherwise it leaks into the next self-taking call.
		ApplyPendingContext(calleeBase, callee);
		SaveState(returnPC, baseIndex, currentFunc);
		if (InvokeNativeCallback(callee.NativeCallback(), callee, calleeBase, selfParam, IntrinsicResult::Null, baseIndex + resultReg)) {
			return -1;  // done
		}
		return -2;  // pending
	}

	// User function: push CallInfo and set up callee frame
	if (callStackTop >= callStack.Count() && !GrowCallStack()) return -1;
	callStack[callStackTop] = CallInfo(returnPC, baseIndex, currentFunc, resultReg, outerVars);
	callStackTop++;

	if (selfParam > 0) {
		stack[calleeBase + 1] = pendingSelf;
		names[calleeBase + 1] = Value::selfString;
	}
	SetupCallFrame(0, selfParam, calleeBase, callee);
	ApplyPendingContext(calleeBase, callee);
	*calleeOut = callee;
	return 0;
}
Value VMStorage::RefusedErrorArg(const FuncDef& callee,Int32 calleeBase) {
	Int32 count = callee.ParamNames().Count();
	for (Int32 i = 0; i < count; i++) {
		Value arg = stack[calleeBase + 1 + i];
		if (!arg.IsError()) continue;
		if (i < 32 && (callee.AcceptsErrorMask() & (1u << i)) != 0) continue;
		return arg;
	}
	return Value::Null;
}
void VMStorage::ClearNames(Int32 baseIndex,Int32 count) {
	for (Int32 i = 0; i < count; i++) names[baseIndex + i] = Value::Null;
}
void VMStorage::UndoManualPush(Int32 callStackTopBefore,Boolean outerHasManual,Int32 outerManualDepth,Value outerManualResult) {
	if (callStackTop > callStackTopBefore) {
		CallInfo pushed = callStack[callStackTopBefore];
		PC = pushed.ReturnPC;
		BaseIndex = pushed.ReturnBase;
		CurrentFunction = pushed.ReturnFunc;
		callStackTop = callStackTopBefore;
	}
	_hasPendingManualCall = outerHasManual;
	_pendingManualCallDepth = outerManualDepth;
	ManualCallResult = outerManualResult;
}
bool VMStorage::InvokeNativeCallback(const NativeCallbackDelegate& callback,const FuncDef& callee,Int32 calleeBase,Int32 argCount,const IntrinsicResult& partialResult,Int32 absoluteResultIndex) {
	if (partialResult.done) {
		// A first call, not a continuation.  Erase the register names that
		// argument setup gave the intrinsic's frame: an intrinsic pushes no
		// call frame, so its registers commonly lie within the calling
		// script frame, whose locals VarMap scans names[] over that whole
		// frame -- and would pick these up as variables (`print locals`
		// showing a `delimiter` left by an earlier print).  Nothing needs
		// them: Context reads arguments by position, and GetVar by the
		// intrinsic's declared parameter names.
		ClearNames(calleeBase, callee.MaxRegs());
		// Refuse any unwanted error argument.
		Value refused = RefusedErrorArg(callee, calleeBase);
		if (!refused.IsNull()) {
			stack[absoluteResultIndex] = callee.AffectsState() ? Value::Null : refused;
			if (callee.AffectsState()) RaiseUncaughtError(refused);
			return Boolean(true);
		}
	}
	Context context = Context(
		*this,
		stack,
		calleeBase,
		argCount,
		callee.ParamNames());
	// Record this intrinsic's frame so a re-entrant RunFunction or PushCall
	// made from within the callback lands above it.  Save/restore for nested
	// callbacks.
	Int32 savedNativeTop = _nativeFrameTop;
	Int32 savedNativeCallStackTop = _nativeCallStackTop;
	_nativeFrameTop = calleeBase + callee.MaxRegs();
	_nativeCallStackTop = callStackTop;
	// Bracket the callback with a CStrArena mark/reset so any Value::c_str()
	// the intrinsic makes is freed when it returns (C++ only; see cstr_arena.h).
	CStrArena::Mark _cstrArenaMark = CStrArena::GetMark();
	// On a first call, save the outer pending state's manual-call fields,
	// which the callback may overwrite via ManuallyPushCall.  (The other
	// _pending* fields are not touched until after the callback returns.)
	Boolean firstCall = partialResult.done;
	Boolean outerOwnsSavedState = _pendingOwnsSavedState;
	Boolean outerHasManual = _hasPendingManualCall;
	Int32 outerManualDepth = _pendingManualCallDepth;
	Value outerManualResult = ManualCallResult;
	Int32 callStackTopBefore = callStackTop;
	_pushedCallDone = Boolean(false);
	IntrinsicResult ir = callback(context, partialResult);
	// If the callback's PushCall finished on the spot (a native callee, whose
	// result is already in ManualCallResult), there is nothing to wait for:
	// re-invoke it right away, as Run would have done later.
	while (!ir.done && _pushedCallDone) {
		_pushedCallDone = Boolean(false);
		stack[absoluteResultIndex] = ir.result;	// (keep it where the GC can see it)
		ir = callback(context, IntrinsicResult(ir.result, Boolean(false)));
	}
	_pushedCallDone = Boolean(false);
	CStrArena::Reset(_cstrArenaMark);
	_nativeFrameTop = savedNativeTop;
	_nativeCallStackTop = savedNativeCallStackTop;
	stack[absoluteResultIndex] = ir.result;
	if (ir.done) {
		// A callback that pushed a call must return not-done, so as to be
		// re-invoked with its result; returning done would orphan the frame.
		// (If an error was already raised, e.g. by a failed second PushCall,
		// just undo the push and let that error stand.)
		if (callStackTop > callStackTopBefore) {
			UndoManualPush(callStackTopBefore, outerHasManual, outerManualDepth, outerManualResult);
			stack[absoluteResultIndex] = Value::Null;
			if (IsRunning) RaiseRuntimeError(StringUtils::Format(
				"{0} pushed a call (PushCall) but then returned a done result", callee.Name()));
		}
		return Boolean(true);
	}
	if (_runFunctionDepth > 0) {
		// Inside RunFunction, nothing will ever resume this continuation (see
		// _runFunctionDepth).  Undo any manual call the callback pushed (e.g.
		// import's module frame, or a PushCall), record no pending state, and
		// stop with an error.  Returning true sends the caller down its
		// ordinary completed-call path, which then sees the VM is no longer
		// running.
		UndoManualPush(callStackTopBefore, outerHasManual, outerManualDepth, outerManualResult);
		stack[absoluteResultIndex] = Value::Null;
		RaiseRuntimeError(StringUtils::Format(
			"{0} can't be used inside a synchronous callback (RunFunction), since it needs to wait",
			callee.Name()));
		return Boolean(true);
	}
	if (firstCall) {
		// A first call going pending: push the outer pending state, so that
		// completing this continuation restores it (see Run).
		_pendingCallStack.Add(PendingCallState(
			_pendingCallback, _pendingCallee, _pendingCalleeBase, _pendingArgCount,
			_pendingResultIndex, outerOwnsSavedState,
			outerHasManual, outerManualDepth, outerManualResult));
		_pendingOwnsSavedState = Boolean(true);
		// If the callback did not push a manual call of its own (e.g. `wait`)
		// but the outer state is an import whose module is running inline,
		// this call is nested inside that module: stop treating the module as
		// runnable until this call completes.  (With no outer callback, a set
		// _hasPendingManualCall is RunFunction's sentinel; leave it alone.)
		if (callStackTop == callStackTopBefore && !IsNull(_pendingCallback)) {
			_hasPendingManualCall = Boolean(false);
		}
	}
	_pendingCallback = callback;
	_pendingCallee = callee;
	_pendingCalleeBase = calleeBase;
	_pendingArgCount = argCount;
	_pendingResultIndex = absoluteResultIndex;
	// A partial result means "nothing to do until later" (e.g. `wait`, or
	// `exec` with its process still running), so yield: this ends the slice
	// at the next dispatch, and lets the host sleep rather than spin calling
	// Run() until its time slice expires.  The exception is a callback that
	// pushed a manual call (e.g. `import`): that code is meant to run inline,
	// right now.  (A set _hasPendingManualCall here is either that, or
	// RunFunction's sentinel, which also must not yield.)
	// (Inside RunFunction, where _hasPendingManualCall is also set as its
	// sentinel, we never get here; see above.)
	if (!_hasPendingManualCall) RequestYield();
	return Boolean(false);
}
Value VMStorage::Execute(FuncDef entry) {
	return Execute(entry, 0);
}
Value VMStorage::Execute(FuncDef entry,UInt32 maxCycles) {
	// Legacy method - convert to Reset + Run pattern
	List<FuncDef> singleFunc =  List<FuncDef>::New();
	singleFunc.Add(entry);
	Reset(singleFunc);
	return Run(maxCycles);
}
Value VMStorage::Run(UInt32 maxCycles,double maxSeconds) {
	VM _this(std::static_pointer_cast<VMStorage>(shared_from_this()));
	if (!IsRunning || !CurrentFunction) {
		return Value::Null;
	}
	// (The deadline starts now, so it covers a pending continuation below.)
	double deadline = 0;
	if (maxSeconds > 0) deadline = ElapsedTime() + maxSeconds;

	// Set thread-local active VM (save/restore for nested calls)
	VM previousVM = _activeVM;
	_activeVM = _this;

	// A collection since our last run may have found us over our memory limit.
	if (_memoryExceeded) {
		RaiseOutOfMemory();
		_activeVM = previousVM;
		return Value::Null;
	}
	Int64 prevHeadroom = GCManager::SetRunHeadroom(MemoryHeadroom());
	Int64 startCycles = CyclesExecuted;

	// If we have a pending intrinsic continuation, handle it.
	if (!IsNull(_pendingCallback)) {
		if (_hasPendingManualCall) {
			// A manually-pushed call (e.g. from the import intrinsic) is still
			// running.  Fall through to RunInner so the module code can execute.
		} else {
			// Normal case: re-invoke the pending intrinsic callback.
			IntrinsicResult partialResult = IntrinsicResult(stack[_pendingResultIndex], Boolean(false));
			// Pass copies, not the _pending* fields themselves: InvokeNativeCallback
			// takes these by reference, and it (or the callback) may reassign
			// the fields while still using the callback and callee.
			NativeCallbackDelegate pendingCallback = _pendingCallback;
			FuncDef pendingCallee = _pendingCallee;
			if (!InvokeNativeCallback(pendingCallback, pendingCallee, _pendingCalleeBase, _pendingArgCount, partialResult, _pendingResultIndex)) {
				// Still not done.  If it pushed another call (PushCall, e.g.
				// an intrinsic calling a callback once per list element), run
				// that now; otherwise return without running any bytecode.
				if (!_hasPendingManualCall) {
					GCManager::SetRunHeadroom(prevHeadroom);
					_activeVM = previousVM;
					return Value::Null;
				}
			} else {
				// The continuation completed.  Restore the outer pending state we
				// saved when its first call went pending, so that if this call was
				// nested inside an import, the outer import resumes (its module
				// keeps running, then its own continuation fires).  Otherwise
				// (nothing was saved), just clear.
				if (_pendingOwnsSavedState && _pendingCallStack.Count() > 0) {
					PendingCallState saved = _pendingCallStack[_pendingCallStack.Count() - 1];
					_pendingCallStack.RemoveAt(_pendingCallStack.Count() - 1);
					_pendingCallback = saved.Callback;
					_pendingCallee = saved.Callee;
					_pendingCalleeBase = saved.CalleeBase;
					_pendingArgCount = saved.ArgCount;
					_pendingResultIndex = saved.ResultIndex;
					_pendingOwnsSavedState = saved.OwnsSavedState;
					_hasPendingManualCall = saved.HasManual;
					_pendingManualCallDepth = saved.ManualDepth;
					ManualCallResult = saved.ManualResult;
				} else {
					_pendingCallback = nullptr;
					_pendingOwnsSavedState = Boolean(false);
				}
			}
		}
	}

	Value runResult = RunInner(maxCycles, deadline);

	// Safe-point work.  RunInner may have stopped only so that we could get
	// here (_safePointYield), or have stopped for its own reasons while a
	// collection is due.  Collect only in an outermost Run: a Run nested in
	// another VM's intrinsic may have that intrinsic's Values in host locals,
	// which the GC can't see, so there we leave the collection for later.
	while (_safePointYield || _memoryExceeded || (GCManager::CollectRequested() && IsNull(previousVM))) {
		Boolean resume = _safePointYield;
		if (_safePointYield) {
			_safePointYield = Boolean(false);
			yielding = Boolean(false);
		}
		if (GCManager::CollectRequested() && IsNull(previousVM)) {
			GCManager::CollectGarbage();
			GCManager::SetRunHeadroom(MemoryHeadroom());
		}
		if (_memoryExceeded) {
			RaiseOutOfMemory();
			break;
		}
		if (!resume || !IsRunning) break;

		// Carry on with what is left of this slice.
		UInt32 cyclesLeft = 0;  // (0: no limit)
		if (maxCycles > 0) {
			Int64 used = CyclesExecuted - startCycles;
			if (used >= maxCycles) break;
			cyclesLeft = (UInt32)(maxCycles - used);
		}
		if (deadline > 0 && ElapsedTime() >= deadline) break;
		runResult = RunInner(cyclesLeft, deadline);
	}

	GCManager::SetRunHeadroom(prevHeadroom);
	_activeVM = previousVM;
	return runResult;
}
const UInt32 VMStorage::TimeCheckInterval = 4096;
Value VMStorage::RunInner(UInt32 maxCycles,double deadline) {
	// Copy instance variables to locals for performance
	Int32 pc = PC;
	Int32 baseIndex = BaseIndex;
	FuncDef currentFunc = CurrentFunction;

	// localStack (below) gives direct access to the current frame's registers.
	// It is a Span (C#) or raw pointer (C++) into the register stack, so it
	// goes stale whenever the stack grows (see EnsureFrame).  SwitchFrame
	// re-derives it, and so must every path that may have grown the stack
	// without switching frames -- in practice, any native callback, which
	// can run nested script via RunFunction.  See RefreshLocalStack.
	// Note: CollectionsMarshal.AsSpan requires .NET 5+; not compatible with Mono.
	
	// Variables reflecting the current call frame:
	FuncDefStorage* curFuncRaw = nullptr;
	Int32 codeCount = 0;
	UInt32* curCode = nullptr;
	Value* curConstants = nullptr;
	Value* localStack = nullptr;
	
	SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);

	UInt32 cyclesLeft = maxCycles;
	if (maxCycles == 0) cyclesLeft--;  // wraps to MAX_UINT32
	// What this run may still execute, before cyclesLeft counts down.  Every
	// exit adds (cycleBudget - cyclesLeft) to CyclesExecuted.  A site that stops
	// the run early by zeroing cyclesLeft first subtracts what was left from
	// cycleBudget, so the count stays exact without any per-instruction cost.
	UInt32 cycleBudget = cyclesLeft;

	// With a time limit, the cycles are taken in chunks of TimeCheckInterval:
	// cyclesLeft counts down the current chunk, cyclesBeyond holds the rest of
	// maxCycles, and the clock is read as each chunk runs out (see the top of
	// the loop).  Without one, there is a single chunk and cyclesBeyond is 0, so
	// the loop runs exactly as if there were no chunks.  A site that stops the
	// run early zeroes cyclesBeyond along with cyclesLeft.
	Boolean timeLimited = (deadline > 0);
	UInt32 cyclesBeyond = 0;
	if (timeLimited && cyclesLeft > TimeCheckInterval) {
		cyclesBeyond = cyclesLeft - TimeCheckInterval;
		cyclesLeft = TimeCheckInterval;
		cycleBudget = cyclesLeft;
	}

	// Reusable Value variables (declared outside loop for GC safety in C++)
	// ToDo: see if we can reduce these to a more reasonable number.
	Value val;
	Value valA;
	Value valB;
	Value valC;
	Value valD;
	Value typeMap;

#if VM_USE_COMPUTED_GOTO
	static void* const vm_labels[(int)Opcode::OP__COUNT] = { VM_OPCODES(VM_LABEL_LIST) };
	if (DebugMode) IOHelper::Print("(Running with computed-goto dispatch)");
#else
	if (DebugMode) IOHelper::Print("(Running with switch-based dispatch)");
#endif

	while (IsRunning) {
		VM_DISPATCH_TOP();
		// If an intrinsic (e.g. yield) asked us to pause, stop here -- between
		// instructions, with pc pointing at the next one to run.  Every opcode
		// returns to this point (switch: break; computed-goto: goto
		// vm_dispatch_top), so this catches a yield set by any call path.
		// RunUntilDone sees vm.yielding and returns to the host; a later Run()
		// resumes right here.  Without this, yielding was only noticed after the
		// full maxCycles batch, so execution paused at an arbitrary point rather
		// than at the yield -- visible on single-buffered web builds as a canvas
		// composited mid-frame.
		if (yielding) {
			SaveState(pc, baseIndex, currentFunc);
			CyclesExecuted += cycleBudget - cyclesLeft;
			return Value::Null;
		}
		if (cyclesLeft == 0) {
			CyclesExecuted += cycleBudget;   // (the whole chunk ran: cyclesLeft is 0)
			if (cyclesBeyond == 0 || ElapsedTime() >= deadline) {
				SaveState(pc, baseIndex, currentFunc);
				return Value::Null;
			}
			// Time remains: start the next chunk.
			cyclesLeft = cyclesBeyond < TimeCheckInterval ? cyclesBeyond : TimeCheckInterval;
			cyclesBeyond -= cyclesLeft;
			cycleBudget = cyclesLeft;
		}
		cyclesLeft--;

		if (pc >= codeCount) {
			IsRunning = Boolean(false);
			SaveState(pc, baseIndex, currentFunc);
			// (Not an instruction: give back the cycle we just took for it.)
			CyclesExecuted += cycleBudget - cyclesLeft - 1;
			return Value::Null;
		}

		UInt32 instruction = curCode[pc++];

		// Keep the PC field current (one store per instruction) so that any
		// code which builds a stack trace mid-instruction -- e.g. operator*
		// calling MakeRuntimeError -- sees an accurate location.  pc is already
		// post-incremented here, matching BuildStackTrace's `PC - 1` convention.
		// CurrentFunction and BaseIndex are kept current in SwitchFrame.
		PC = pc;

		if (DebugMode) {
			IOHelper::Print(StringUtils::Format("{0} {1}: {2}     r0:{3}, r1:{4}, r2:{5}",
				curFuncRaw->Name,
				StringUtils::ZeroPad(pc-1, 4),
				Disassembler::ToString(instruction),
				localStack[0], localStack[1], localStack[2]));
		}

		Opcode opcode = (Opcode)BytecodeUtil::OP(instruction);
		
		VM_DISPATCH_BEGIN();
		
			VM_CASE(NOOP) {
				// No operation
				VM_NEXT();
			}

			VM_CASE(LOAD_rA_rB) {
				// R[A] = R[B] (equivalent to MOVE)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				localStack[a] = localStack[b];
				VM_NEXT();
			}

			VM_CASE(LOAD_rA_iBC) {
				// R[A] = BC (signed 16-bit immediate as integer)
				Byte a = BytecodeUtil::Au(instruction);
				short bc = BytecodeUtil::BCs(instruction);
				localStack[a] = Value(bc);
				VM_NEXT();
			}

			VM_CASE(LOAD_rA_kBC) {
				// R[A] = constants[BC]
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);
				localStack[a] = curConstants[constIdx];
				VM_NEXT();
			}

			VM_CASE(LOADNULL_rA) {
				// R[A] = null
				Byte a = BytecodeUtil::Au(instruction);
				localStack[a] = Value::Null;
				VM_NEXT();
			}

			VM_CASE(LOADV_rA_rB_kC) {
				// R[A] = R[B], but verify that register B has name matching constants[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				// Check if the source register has the expected name
				valC = curConstants[c];  // expected name
				valB = names[baseIndex + b];  // actual name
				if (valC.RefEquals(valB)) {
					localStack[a] = localStack[b];
				} else {
					// Variable not found in current scope, look in outer context
					localStack[a] = LookupVariable(valC);
				}
				VM_NEXT();
			}

			VM_CASE(LOADC_rA_rB_kC) {
				// R[A] = R[B], but verify that register B has name matching constants[C]
				// and call the function if the value is a function reference
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				// Check if the source register has the expected name
				valC = curConstants[c];  // expected name
				valB = names[baseIndex + b];  // actual name
				if (valC.RefEquals(valB)) {
					valB = localStack[b];
				} else {
					// Variable not found in current scope, look in outer context
					valB = LookupVariable(valC);
				}

				if (!valB.IsFuncRef()) {
					// Simple case: value is not a funcref, so just copy it
					localStack[a] = valB;
				} else {
					// Value is a funcref — auto-invoke with zero args
					FuncDef autoCallee = nullptr;
					Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, &autoCallee);
					// (The callee may have grown the stack -- e.g. a native callback
					// that ran script via RunFunction -- so re-derive localStack.)
					localStack = &stack[0] + baseIndex;
					// An intrinsic ran (its cost can be anything), so check the time limit.
					if (timeLimited && status != 0 && ElapsedTime() >= deadline) {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
					if (status == -2) {
						// Native callback pending.  If it pushed a call (PushCall), resync
						// to the pushed frame and run it inline; otherwise exit RunInner.
						if (_hasPendingManualCall) {
							pc = PC;
							baseIndex = BaseIndex;
							currentFunc = CurrentFunction;
							SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					} else if (status == 0) {
						// Frame was pushed — switch to callee
						baseIndex += curFuncRaw->MaxRegs;
						pc = 0;
						currentFunc = autoCallee;
						SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					}
				}
				VM_NEXT();
			}

			VM_CASE(LOADV_rA_rB_rC) {
				// R[A] = R[B], but verify that register B has name matching R[C].
				// Same as LOADV_rA_rB_kC, except the expected name comes from a
				// register instead of the constant pool.  The code generator uses
				// this form when the name's constant index exceeds 255 (which the
				// 8-bit C field of the kC form cannot hold); a preceding
				// LOAD_rA_kBC, whose constant index is 16-bit, puts the name in
				// R[C].
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				// Check if the source register has the expected name
				valC = localStack[c];  // expected name
				valB = names[baseIndex + b];  // actual name
				if (valC.RefEquals(valB)) {
					localStack[a] = localStack[b];
				} else {
					// Variable not found in current scope, look in outer context
					localStack[a] = LookupVariable(valC);
				}
				VM_NEXT();
			}

			VM_CASE(LOADC_rA_rB_rC) {
				// R[A] = R[B], but verify that register B has name matching R[C],
				// and call the function if the value is a function reference.
				// Register-name counterpart of LOADC_rA_rB_kC; see LOADV_rA_rB_rC.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				// Check if the source register has the expected name
				valC = localStack[c];  // expected name
				valB = names[baseIndex + b];  // actual name
				if (valC.RefEquals(valB)) {
					valB = localStack[b];
				} else {
					// Variable not found in current scope, look in outer context
					valB = LookupVariable(valC);
				}

				if (!valB.IsFuncRef()) {
					// Simple case: value is not a funcref, so just copy it
					localStack[a] = valB;
				} else {
					// Value is a funcref — auto-invoke with zero args
					FuncDef autoCallee = nullptr;
					Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, &autoCallee);
					// (The callee may have grown the stack -- e.g. a native callback
					// that ran script via RunFunction -- so re-derive localStack.)
					localStack = &stack[0] + baseIndex;
					// An intrinsic ran (its cost can be anything), so check the time limit.
					if (timeLimited && status != 0 && ElapsedTime() >= deadline) {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
					if (status == -2) {
						// Native callback pending.  If it pushed a call (PushCall), resync
						// to the pushed frame and run it inline; otherwise exit RunInner.
						if (_hasPendingManualCall) {
							pc = PC;
							baseIndex = BaseIndex;
							currentFunc = CurrentFunction;
							SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					} else if (status == 0) {
						// Frame was pushed — switch to callee
						baseIndex += curFuncRaw->MaxRegs;
						pc = 0;
						currentFunc = autoCallee;
						SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					}
				}
				VM_NEXT();
			}

			VM_CASE(FUNCREF_iA_iBC) {
				// R[A] := a closure: the FuncDef from the template funcref at
				// constants[BC], bound with our locals as the closure context.
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);
				FuncDef func = curConstants[constIdx].FunctionDef();

				// Create function reference with our locals as the closure context
				val = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
				localStack[a] = Value::make_funcref(func, val);
				VM_NEXT();
			}

			VM_CASE(ASSIGN_rA_rB_kC) {
				// R[A] = R[B] and names[baseIndex + A] = constants[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b];
				valC = curConstants[c];
				names[baseIndex + a] = valC;
				VM_NEXT();
			}

			VM_CASE(NAME_rA_kBC) {
				// names[baseIndex + A] = constants[BC] (without changing R[A])
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);
				valC = curConstants[constIdx];
				names[baseIndex + a] = valC;
				// Keep any live VarMap for this scope in sync with the new
				// variable: the current frame's LocalVarMap, if one has already
				// been created (e.g. by a FUNCREF closure capture or a `locals`
				// reference earlier in the function).  Without this, variables
				// declared after the first closure/`locals` use would be missing
				// from the locals map.
				//
				// Global scope needs nothing here: top-level named variables are
				// slots in the Globals table, not registers, so @main emits no
				// NAME for them (see notes/GLOBALS.md).  A hand-written .msa can
				// still name a register at base 0, but that is a register name,
				// not a global.
				CallInfo nameFrame = callStack[callStackTop - 1];
				if (!nameFrame.LocalVarMap.IsNull()) {
					nameFrame.LocalVarMap.MapToRegister(valC,
						stack,
						baseIndex + a);
				}
				VM_NEXT();
			}

			VM_CASE(CHKNAME_rA_kBC) {
				// Require that register A currently holds the variable named by
				// constants[BC], and raise Undefined Local Identifier if it does
				// not.  Emitted ahead of a read whose only legitimate meaning is
				// the local this function assigns unqualified -- see the
				// sibling-branch case in CodeGenerator.VisitIdentifier.  The point
				// is to *not* fall back the way LOADC does: reaching past the
				// unassigned local to a nonlocal of the same name is exactly what
				// the compile-time check forbids where it can see the answer.
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);
				valC = curConstants[constIdx];
				if (!valC.RefEquals(names[baseIndex + a])) {
					// The register is not it, but `locals.x = ...` makes a local
					// without binding one, so the frame's map is the other place a
					// local can be.  The load that follows reaches it the same way
					// LOADC's fallback does; all we ask here is that it exists.
					Boolean chkFound = Boolean(false);
					CallInfo chkFrame = callStack[callStackTop - 1];
					if (!chkFrame.LocalVarMap.IsNull()) {
						Value chkValue;
						chkFound = chkFrame.LocalVarMap.TryGet(valC, &chkValue);
					}
					if (!chkFound) {
						RaiseRuntimeError("Undefined Local Identifier: '{0}' is not yet assigned in this scope", valC);
					}
				}
				VM_NEXT();
			}

			VM_CASE(ADD_rA_rB_rC) {
				// R[A] = R[B] + R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b].Add(localStack[c]);
				VM_NEXT();
			}

			VM_CASE(SUB_rA_rB_rC) {
				// R[A] = R[B] - R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b] - localStack[c];
				VM_NEXT();
			}

			VM_CASE(MUL_rA_rB_rC) {
				// R[A] = R[B] * R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b] * localStack[c];
				VM_NEXT();
			}

			VM_CASE(DIV_rA_rB_rC) {
				// R[A] = R[B] * R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b] / localStack[c];
				VM_NEXT();
			}

			VM_CASE(MOD_rA_rB_rC) {
				// R[A] = R[B] % R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b] % localStack[c];
				VM_NEXT();
			}

			VM_CASE(POW_rA_rB_rC) {
				// R[A] = R[B] ^ R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b].Pow(localStack[c]);
				VM_NEXT();
			}

			VM_CASE(AND_rA_rB_rC) {
				// R[A] = R[B] and R[C] (fuzzy logic: AbsClamp01(a * b))
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b].And(localStack[c]);
				VM_NEXT();
			}

			VM_CASE(OR_rA_rB_rC) {
				// R[A] = R[B] or R[C] (fuzzy logic: AbsClamp01(a + b - a*b))
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = localStack[b].Or(localStack[c]);
				VM_NEXT();
			}

			VM_CASE(NOT_rA_rB) {
				// R[A] = not R[B] (fuzzy logic: 1 - AbsClamp01(b))
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				localStack[a] = !localStack[b];
				VM_NEXT();
			}

			VM_CASE(LIST_rA_iBC) {
				// R[A] = make_list(BC)
				Byte a = BytecodeUtil::Au(instruction);
				Int16 capacity = BytecodeUtil::BCs(instruction);
				localStack[a] = Value::make_list(capacity);
				VM_NEXT();
			}

			VM_CASE(MAP_rA_iBC) {
				// R[A] = make_map(BC)
				Byte a = BytecodeUtil::Au(instruction);
				Int16 capacity = BytecodeUtil::BCs(instruction);
				localStack[a] = Value::make_map(capacity);
				VM_NEXT();
			}

			VM_CASE(PUSH_rA_rB) {
				// R[A].Push(R[B])
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				localStack[a].Push(localStack[b]);
				VM_NEXT();
			}

			VM_CASE(INDEX_rA_rB_rC) {
				// R[A] = @R[B].R[C]: dot access without auto-invoke.  Same lookup as
				// METHFIND, but leaves no pending self/super behind, since no call
				// follows to consume them.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				LookupMember(localStack[b], localStack[c], &val, &valD);
				localStack[a] = val;
				VM_NEXT();
			}

			VM_CASE(IDXSET_rA_rB_rC) {
				// R[A][R[B]] = R[C] (supports both lists and maps)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valA = localStack[a];  // container
				valB = localStack[b];  // index
				valC = localStack[c];  // value

				if (valA.IsError()) {
					RaiseRuntimeError("Cannot assign into an error value");
					VM_NEXT();
				}
				if (valA.IsList()) {
					if (CheckListIndex(valA, valB)) valA.ListSet(valB.IntValue(), valC);
				} else if (valA.IsMap()) {
					// An __isa assignment that closes a loop in the chain is
					// refused outright.  This is the only way a cycle can be
					// made (`new` always allocates a fresh map), so guarding
					// it here keeps every __isa chain in the system acyclic.
					if (valB.IsIsaKey() && WouldFormIsaCycle(valA, valC)) {
						RaiseRuntimeError("Assignment to __isa would form a cycle in the __isa chain");
						VM_NEXT();
					}
					// Storing __isa rewires the chain a setter is looked up
					// along, which can change the answer SETRFIND caches.
					// (Storing a setter key can too; MapSet notes that one,
					// so that a native store declares itself the same way.)
					if (valB.IsIsaKey()) GCManager::NoteSetterChange();
					valA.MapSet(valB, valC);
				} else {
					RaiseRuntimeError("Can't set indexed value in {0}", valA);
				}
				VM_NEXT();
			}

			VM_CASE(SLICE_rA_rB_rC) {
				// R[A] = R[B][R[C]:R[C+1]] (slice; end index in adjacent register)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valB = localStack[b];
				valC = localStack[c];
				valD = localStack[c + 1];

				if (valB.IsError()) {
					RaiseUncaughtError(valB);
					localStack[a] = Value::Null;
					VM_NEXT();
				}
				if (valC.IsError()) {
					RaiseUncaughtError(valC);
					localStack[a] = Value::Null;
					VM_NEXT();
				}
				if (valD.IsError()) {
					RaiseUncaughtError(valD);
					localStack[a] = Value::Null;
					VM_NEXT();
				}

				if (valB.IsString()) {
					Int32 len = valB.Length();
					Int32 startIdx = valC.IsNull() ? 0 : valC.IntValue();
					Int32 endIdx = valD.IsNull() ? len : valD.IntValue();
					localStack[a] = valB.StringSlice(startIdx, endIdx);
				} else if (valB.IsList()) {
					Int32 len = valB.ListCount();
					Int32 startIdx = valC.IsNull() ? 0 : valC.IntValue();
					Int32 endIdx = valD.IsNull() ? len : valD.IntValue();
					localStack[a] = valB.ListSlice(startIdx, endIdx);
				} else {
					RaiseRuntimeError("Can't slice {0}", valB);
					localStack[a] = Value::Null;
				}
				VM_NEXT();
			}

			VM_CASE(LOCALS_rA) {
				// Create VarMap for local variables and store in R[A].
				// Temporarily clear this register's name while building the VarMap, so that
				// the destination register does not appear as a self-referential entry (e.g.,
				// "locals" pointing to the VarMap itself).  Restore afterward so that if the
				// user wrote `myLocals = locals`, the name "myLocals" remains findable.
				Byte a = BytecodeUtil::Au(instruction);
				val = names[baseIndex + a];  // saved name
				names[baseIndex + a] = Value::Null;   // temporarily clear it
				localStack[a] = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
				names[baseIndex + a] = val;  // restore name
				VM_NEXT();
			}

			VM_CASE(OUTER_rA) {
				// Return VarMap for outer scope; fall back to globals if none.
				// Same temporary-clear pattern as LOCALS_rA (see above).
				Byte a = BytecodeUtil::Au(instruction);
				val = names[baseIndex + a];  // saved name
				names[baseIndex + a] = Value::Null;   // temporarily clear it
				if (callStackTop > 0 && callStack[callStackTop - 1].OuterVarMap != Value::Null) {
					localStack[a] = callStack[callStackTop - 1].OuterVarMap;
				} else {
					// No enclosing scope or at global scope: outer == globals
					localStack[a] = GetGlobalsVarMap();
				}
				names[baseIndex + a] = val;   // restore name
				VM_NEXT();
			}

			VM_CASE(GLOBALS_rA) {
				// Return VarMap for global variables.
				// Same temporary-clear pattern as LOCALS_rA (see above).
				Byte a = BytecodeUtil::Au(instruction);
				val = names[baseIndex + a];  // saved name
				names[baseIndex + a] = Value::Null;   // temporarily clear it
				localStack[a] = GetGlobalsVarMap();
				names[baseIndex + a] = val;  // restore name
				VM_NEXT();
			}

			VM_CASE(GLOADC_rA_iBC) {
				// R[A] = the global named by reference BC, invoking it with no
				// arguments if it turns out to be a function.  The globals
				// counterpart of LOADC: one guarded array index instead of a walk
				// out through LookupVariable.
				//
				// Emitted for any free name -- one with no register in the current
				// function -- at top level or inside a function.  Inside a function
				// such a name can still turn out to be an enclosing local or a
				// dynamically-created one, both of which outrank a global, so the
				// slot path is taken only when this frame has neither (see
				// GlobalFastPath).  @main has neither by construction, and the
				// `callStackTop > 1` test short-circuits there, so top level pays
				// one integer compare for this.
				Byte a = BytecodeUtil::Au(instruction);
				Int32 refIdx = BytecodeUtil::BCu(instruction);
				if (callStackTop > 1 && !GlobalFastPath()) {
					valB = LookupVariable(currentFunc.GlobalNames()[refIdx]);
				} else {
					Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
					valB = _globals.ValueAtSlot(slot);
					if (valB.IsUnassigned()) {
						// No such global (or it was removed): it may still be an
						// intrinsic, which is the one branch that leaves this path.
						valB = GlobalMiss(currentFunc, refIdx);
					}
				}

				if (!valB.IsFuncRef()) {
					localStack[a] = valB;
				} else {
					FuncDef autoCallee = nullptr;
					Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, &autoCallee);
					// (The callee may have grown the stack -- e.g. a native callback
					// that ran script via RunFunction -- so re-derive localStack.)
					localStack = &stack[0] + baseIndex;
					// An intrinsic ran (its cost can be anything), so check the time limit.
					if (timeLimited && status != 0 && ElapsedTime() >= deadline) {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
					if (status == -2) {
						// Native callback pending.  If it pushed a call (PushCall), resync
						// to the pushed frame and run it inline; otherwise exit RunInner.
						if (_hasPendingManualCall) {
							pc = PC;
							baseIndex = BaseIndex;
							currentFunc = CurrentFunction;
							SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					} else if (status == 0) {
						// Frame was pushed — switch to callee
						baseIndex += curFuncRaw->MaxRegs;
						pc = 0;
						currentFunc = autoCallee;
						SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					}
				}
				VM_NEXT();
			}

			VM_CASE(GLOADV_rA_iBC) {
				// R[A] = the global named by reference BC, as stored -- no
				// auto-invoke.  This is the `@name` form, and also how a call
				// site fetches the funcref it is about to call.  Same frame guard
				// as GLOADC above.
				Byte a = BytecodeUtil::Au(instruction);
				Int32 refIdx = BytecodeUtil::BCu(instruction);
				if (callStackTop > 1 && !GlobalFastPath()) {
					localStack[a] = LookupVariable(currentFunc.GlobalNames()[refIdx]);
					VM_NEXT();
				}
				Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
				val = _globals.ValueAtSlot(slot);
				if (val.IsUnassigned()) val = GlobalMiss(currentFunc, refIdx);
				localStack[a] = val;
				VM_NEXT();
			}

			VM_CASE(GSTORE_rA_iBC) {
				// The global named by reference BC = R[A].  Creates the global if
				// this is its first assignment; the slot itself already exists,
				// since resolving the reference made one.
				Byte a = BytecodeUtil::Au(instruction);
				Int32 refIdx = BytecodeUtil::BCu(instruction);
				Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
				if (_globals.AsMap().IsFrozen()) {
					RaiseRuntimeError("Attempt to modify a frozen map");
					VM_NEXT();
				}
				_globals.SetSlot(slot, localStack[a]);
				VM_NEXT();
			}

			VM_CASE(LSTORE_rA_kBC) {
				// The local named by constants[BC] = R[A], stored in this frame's
				// variable map rather than in a register.  This is where a named
				// local goes when the function has more of them than the 8-bit
				// register fields can address; see CodeGenerator's spill path and
				// bugs.md entry 18.  Reads of such a name need no new opcode: with
				// no register to check, they compile to GLOADC/GLOADV, whose
				// run-time search looks in this same map first.
				//
				// GetCurrentLocalVarMap creates the map on first use, which is
				// exactly the same object `locals`, a closure capture, and an
				// imported module's result already see -- so a spilled local shows
				// up in all three without further ceremony.
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);
				val = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
				val.MapSet(curConstants[constIdx], localStack[a]);
				VM_NEXT();
			}

			VM_CASE(JUMP_iABC) {
				// Jump by signed 24-bit ABC offset from current PC
				Int32 offset = BytecodeUtil::ABCs(instruction);
				pc += offset;
				VM_NEXT();
			}

			VM_CASE(LT_rA_rB_rC) {
				// if R[A] = R[B] < R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				// Fast path first: every loop test runs through here, and the
				// error and type checks below measurably slow tight loops.
				if (localStack[b].IsNumber() && localStack[c].IsNumber()) {
					localStack[a] = Value::Truth(localStack[b].AsDouble() < localStack[c].AsDouble());
					VM_NEXT();
				}
				if (localStack[b].IsError()) {
					localStack[a] = localStack[b];
					VM_NEXT();
				}
				if (localStack[c].IsError()) {
					localStack[a] = localStack[c];
					VM_NEXT();
				}
				if (!CanOrder(localStack[b], localStack[c])) {
					localStack[a] = OrderTypeError(localStack[b], localStack[c]);
					VM_NEXT();
				}
				localStack[a] = Value::Truth(localStack[b] < localStack[c]);
				VM_NEXT();
			}

			VM_CASE(LT_rA_rB_iC) {
				// if R[A] = R[B] < C (immediate)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				SByte c = BytecodeUtil::Cs(instruction);
				if (localStack[b].IsNumber()) {
					localStack[a] = Value::Truth(localStack[b].AsDouble() < c);
					VM_NEXT();
				}
				if (localStack[b].IsError()) {
					localStack[a] = localStack[b];
					VM_NEXT();
				}
				if (!localStack[b].IsNumber()) {
					localStack[a] = OrderTypeError(localStack[b], Value(c));
					VM_NEXT();
				}
				localStack[a] = Value::Truth(localStack[b] < Value(c));
				VM_NEXT();
			}

			VM_CASE(LE_rA_rB_rC) {
				// if R[A] = R[B] <= R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				// Fast path first (see LT_rA_rB_rC).
				if (localStack[b].IsNumber() && localStack[c].IsNumber()) {
					localStack[a] = Value::Truth(localStack[b].AsDouble() <= localStack[c].AsDouble());
					VM_NEXT();
				}
				if (localStack[b].IsError()) {
					localStack[a] = localStack[b];
					VM_NEXT();
				}
				if (localStack[c].IsError()) {
					localStack[a] = localStack[c];
					VM_NEXT();
				}
				if (!CanOrder(localStack[b], localStack[c])) {
					localStack[a] = OrderTypeError(localStack[b], localStack[c]);
					VM_NEXT();
				}
				localStack[a] = Value::Truth(localStack[b] <= localStack[c]);
				VM_NEXT();
			}

			VM_CASE(LE_rA_rB_iC) {
				// if R[A] = R[B] <= C (immediate)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				SByte c = BytecodeUtil::Cs(instruction);
				if (localStack[b].IsNumber()) {
					localStack[a] = Value::Truth(localStack[b].AsDouble() <= c);
					VM_NEXT();
				}
				if (localStack[b].IsError()) {
					localStack[a] = localStack[b];
					VM_NEXT();
				}
				if (!localStack[b].IsNumber()) {
					localStack[a] = OrderTypeError(localStack[b], Value(c));
					VM_NEXT();
				}
				localStack[a] = Value::Truth(localStack[b] <= Value(c));
				VM_NEXT();
			}

			VM_CASE(EQ_rA_rB_rC) {
				// if R[A] = R[B] == R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				localStack[a] = Value::Truth(localStack[b] == localStack[c]);
				VM_NEXT();
			}

			VM_CASE(EQ_rA_rB_iC) {
				// if R[A] = R[B] == C (immediate)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				SByte c = BytecodeUtil::Cs(instruction);
				
				localStack[a] = Value::Truth(localStack[b] == Value(c));
				VM_NEXT();
			}

			VM_CASE(NE_rA_rB_rC) {
				// if R[A] = R[B] != R[C]
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				localStack[a] = Value::Truth(localStack[b] != localStack[c]);
				VM_NEXT();
			}

			VM_CASE(NE_rA_rB_iC) {
				// if R[A] = R[B] != C (immediate)
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				SByte c = BytecodeUtil::Cs(instruction);
				
				localStack[a] = Value::Truth(localStack[b] != Value(c));
				VM_NEXT();
			}

			VM_CASE(BRTRUE_rA_iBC) {
				Byte a = BytecodeUtil::Au(instruction);
				Int32 offset = BytecodeUtil::BCs(instruction);
				if (localStack[a].IsError()) {
					RaiseRuntimeError("Error used in conditional: {0}", localStack[a]);
					VM_NEXT();
				}
				if (localStack[a].BoolValue()){
					pc += offset;
				}
				VM_NEXT();
			}

			VM_CASE(BRFALSE_rA_iBC) {
				Byte a = BytecodeUtil::Au(instruction);
				Int32 offset = BytecodeUtil::BCs(instruction);
				if (localStack[a].IsError()) {
					RaiseRuntimeError("Error used in conditional: {0}", localStack[a]);
					VM_NEXT();
				}
				if (!localStack[a].BoolValue()){
					pc += offset;
				}
				VM_NEXT();
			}

			VM_CASE(BRERR_rA_iBC) {
				// if R[A] is an error then jump offset BC (no throw).
				// Used for short-circuit 'and'/'or' to peel off the error
				// case before the (throwing) BRTRUE/BRFALSE test.
				Byte a = BytecodeUtil::Au(instruction);
				Int32 offset = BytecodeUtil::BCs(instruction);
				if (localStack[a].IsError()) {
					pc += offset;
				}
				VM_NEXT();
			}

			VM_CASE(NEXT_rA_rB) {
				// Advance iterator R[A] to next entry in collection R[B].
				// If there is a next entry, skip next instruction (the JUMP to end).
				// Iterator values are opaque: for lists/strings they are sequential
				// indices; for maps they encode position via map_iter_next.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Int32 iter = localStack[a].IntValue();
				valB = localStack[b];  // collection
				bool hasMore;
				if (valB.IsList()) {
					iter++;
					hasMore = (iter < valB.ListCount());
				} else if (valB.IsMap()) {
					iter = valB.IterNext(iter);
					hasMore = (iter != Value::MAP_ITER_DONE);
				} else if (valB.IsString()) {
					iter++;
					hasMore = (iter < valB.Length());
				} else {
					hasMore = Boolean(false);
				}
				localStack[a] = Value(iter);
				if (hasMore) {
					pc++; // Skip next instruction (the JUMP to end of loop)
				}
				VM_NEXT();
			}

			VM_CASE(ARGBLK_iABC) {
				// Begin argument block with specified count
				// ABC: number of ARG instructions that follow
				Int32 argCount = BytecodeUtil::ABCs(instruction);

				// Look ahead to find the CALL instruction (argCount instructions ahead)
				Int32 callPC = pc + argCount;
				if (callPC >= codeCount) {
					RaiseRuntimeError("ARGBLK: CALL instruction out of range");
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value::Null;
				}
				UInt32 callInstruction = curCode[callPC];
				Opcode callOp = (Opcode)BytecodeUtil::OP(callInstruction);
				if (callOp != Opcode::CALL_rA_rB_rC) {
					RaiseRuntimeError("ARGBLK must be followed by CALL");
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value::Null;
				}

				// CALL r[A], r[B], r[C]: invoke funcref in r[C], frame at r[B], result to r[A]
				Byte a = BytecodeUtil::Au(callInstruction);
				Byte b = BytecodeUtil::Bu(callInstruction);
				Byte c = BytecodeUtil::Cu(callInstruction);

				valC = localStack[c];  // func ref
				if (!valC.IsFuncRef()) {
					// As in MiniScript 1.x, calling a non-function with no
					// arguments just yields the value; with arguments, it's
					// an error, since only a function can take them.
					if (argCount > 0) {
						RaiseRuntimeError(StringUtils::Format("Can't invoke type '{0}' as a function with arguments",
										  valC.TypeName()));
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value::Null;
					}
					localStack[a] = valC;
					hasPendingContext = Boolean(false);
					pendingSelf = Value::Null;
					pendingSuper = Value::Null;
					pc = callPC + 1;
					VM_NEXT();
				}

				FuncDef callee = valC.FunctionDef();
				if (IsNull(callee)) {
					RaiseRuntimeError("ARGBLK/CALL: Invalid function reference");
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value::Null;
				}
				Int32 calleeBase = baseIndex + b;
				Int32 resultReg = a;

				// Check for self-injection: if pending context and first param is "self",
				// inject pendingSelf as the first argument
				Int32 selfParam = SelfParamOffset(callee);
				// Bounds-check the callee frame BEFORE writing any arguments or
				// defaults into it (otherwise deep recursion writes out of range).
				if (!EnsureFrame(calleeBase, callee.MaxRegs())) {
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value::Null;
				}
				Int32 nextPC = ProcessArguments(argCount, selfParam, pc, baseIndex, calleeBase, callee,
				  curFuncRaw->Code);
				if (nextPC < 0) { // Error already raised
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value::Null;
				}
				if (selfParam > 0) {
					stack[calleeBase + 1] = pendingSelf;
					names[calleeBase + 1] = Value::selfString;
				}

				// Set up call frame using helper
				SetupCallFrame(argCount, selfParam, calleeBase, callee);
				ApplyPendingContext(calleeBase, callee);

				// Native intrinsic: invoke callback directly, no frame push
				if (!IsNull(callee.NativeCallback())) {
					pc = nextPC;
					SaveState(pc, baseIndex, currentFunc);
					if (!InvokeNativeCallback(callee.NativeCallback(), callee, calleeBase, argCount + selfParam, IntrinsicResult::Null, baseIndex + resultReg)) {
						if (_hasPendingManualCall) {
							// The intrinsic pushed a manual call (e.g. import).  Resync
							// local state from the instance variables ManuallyPushCall set,
							// and continue execution — the module code runs inline.
							pc = PC;
							baseIndex = BaseIndex;
							currentFunc = CurrentFunction;
							SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					}
					// (The intrinsic may have grown the stack, e.g. via RunFunction.)
					localStack = &stack[0] + baseIndex;
					// An intrinsic ran (its cost can be anything), so check the time limit.
					if (timeLimited && ElapsedTime() >= deadline) {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
					VM_NEXT();
				}

				// Now execute the CALL (step 6): push CallInfo and switch to callee
				if (callStackTop >= callStack.Count() && !GrowCallStack()) {
					VM_NEXT();
				}

				val = valC.OuterVars();
				callStack[callStackTop] = CallInfo(nextPC, baseIndex, currentFunc, resultReg, val);
				callStackTop++;

				baseIndex = calleeBase;
				currentFunc = callee; // Switch to callee function
				pc = 0; // Start at beginning of callee code
				SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
				VM_NEXT();
			}

			VM_CASE(ARG_rA) {
				// The VM should never encounter this opcode on its own; it will
				// be processed as part of the ARGBLK opcode.  So if we get
				// here, it's an error.
				RaiseRuntimeError("Internal error: ARG without ARGBLK");
				VM_NEXT();
			}

			VM_CASE(ARG_iABC) {
				// The VM should never encounter this opcode on its own; it will
				// be processed as part of the ARGBLK opcode.  So if we get
				// here, it's an error.
				RaiseRuntimeError("Internal error: ARG without ARGBLK");
				VM_NEXT();
			}

			VM_CASE(CALLF_iA_iBC) {
				// A: arg window start (callee executes with base = base + A)
				// BC: constant-pool index of a template funcref for the callee
				Byte a = BytecodeUtil::Au(instruction);
				UInt16 constIdx = BytecodeUtil::BCu(instruction);

				FuncDef callee = curConstants[constIdx].FunctionDef();
				if (IsNull(callee)) {
					RaiseRuntimeError("CALLF: Invalid function reference");
					VM_NEXT();
				}

				// Push return info
				if (callStackTop >= callStack.Count() && !GrowCallStack()) {
					VM_NEXT();
				}
				callStack[callStackTop] = CallInfo(pc, baseIndex, currentFunc);
				callStackTop++;

				// Switch to callee frame: base slides to argument window
				baseIndex += a;
				// Note: ApplyPendingContext skipped for CALLF (only needed for method dispatch via CALL)
				pc = 0; // Start at beginning of callee code
				currentFunc = callee; // Switch to callee function
				// Verify (and grow if needed) the frame BEFORE SwitchFrame, since
				// growing the stack invalidates localStack.  No frame writes happen
				// before the next opcode, so on overflow (which raises and halts)
				// we just fall through.
				EnsureFrame(baseIndex, callee.MaxRegs());
				SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
				VM_NEXT();
			}

			VM_CASE(CALL_rA_rB_rC) {
				// Invoke the FuncRef in R[C], with a stack frame starting at our register B,
				// and upon return, copy the result from r[B] to r[A].
				//
				// A: destination register for result
				// B: stack frame start register for callee
				// C: register containing FuncRef to call
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);

				valC = localStack[c];  // func reference
				if (!valC.IsFuncRef()) {
					// Calling a non-function with no arguments yields the value.
					localStack[a] = valC;
					hasPendingContext = Boolean(false);
					pendingSelf = Value::Null;
					pendingSuper = Value::Null;
					VM_NEXT();
				}

				FuncDef callee = valC.FunctionDef();
				if (IsNull(callee)) {
					RaiseRuntimeError("CALL: Invalid function reference");
					VM_NEXT();
				}
				valD = valC.OuterVars();  // valD: "outer" VarMap of func valC

				// For naked CALL (without ARGBLK): set up parameters with defaults
				Int32 calleeBase = baseIndex + b;
				Int32 selfParam = SelfParamOffset(callee);
				// Bounds-check the callee frame BEFORE writing into it.
				if (!EnsureFrame(calleeBase, callee.MaxRegs())) {
					VM_NEXT();
				}
				SetupCallFrame(0, selfParam, calleeBase, callee);
				if (selfParam > 0) {
					stack[calleeBase + 1] = pendingSelf;
					names[calleeBase + 1] = Value::selfString;
				}
				ApplyPendingContext(calleeBase, callee);

				// Native intrinsic: invoke callback directly, no frame push
				if (!IsNull(callee.NativeCallback())) {
					SaveState(pc, baseIndex, currentFunc);
					if (!InvokeNativeCallback(callee.NativeCallback(), callee, calleeBase, selfParam, IntrinsicResult::Null, baseIndex + a)) {
						if (_hasPendingManualCall) {
							pc = PC;
							baseIndex = BaseIndex;
							currentFunc = CurrentFunction;
							SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					}
					// (The intrinsic may have grown the stack, e.g. via RunFunction.)
					localStack = &stack[0] + baseIndex;
					// An intrinsic ran (its cost can be anything), so check the time limit.
					if (timeLimited && ElapsedTime() >= deadline) {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
					VM_NEXT();
				}

				if (callStackTop >= callStack.Count() && !GrowCallStack()) {
					VM_NEXT();
				}
				callStack[callStackTop] = CallInfo(pc, baseIndex, currentFunc, a, valD);
				callStackTop++;

				// Set up call frame starting at baseIndex + b
				baseIndex = calleeBase;
				pc = 0; // Start at beginning of callee code
				currentFunc = callee; // Switch to callee function
				SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
				VM_NEXT();
			}

			VM_CASE(NEW_rA_rB) {
				// R[A] = new map with __isa set to R[B].  The result can never
				// be part of an __isa cycle: the map is freshly allocated, so
				// nothing can already point at it.  But R[B] must be a map --
				// anything else would leave a chain that lookups can't walk.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				valB = localStack[b];
				if (valB.IsError()) {
					localStack[a] = valB;
					VM_NEXT();
				}
				if (!valB.IsMap()) {
					localStack[a] = MakeRuntimeError(StringUtils::Format(
						"can only use `new` with a map (got {0})", valB.TypeName()));
					VM_NEXT();
				}
				val = Value::make_map(2);
				// No NoteSetterChange here, unlike the __isa store in IDXSET:
				// this map was allocated a moment ago, so nothing else has it
				// in an __isa chain and no cached setter stamp can go stale.
				// (The same reasoning covers ShellIntrinsics, which builds its
				// RawData and FileHandle instances the same way.)
				val.MapSet(Value::magicIsA, valB);
				localStack[a] = val;
				VM_NEXT();
			}

			VM_CASE(ISA_rA_rB_rC) {
				// R[A] = (R[B] isa R[C])
				// True if:
				//   1. both are null
				//   2. R[C] is a built-in type map matching the type of R[B]
				//   3. R[C] appears anywhere in R[B]'s __isa chain
				// A value is not isa itself (as in MiniScript 1.x): a class is
				// not an instance of itself, though `map isa map` is still true
				// by rule 2, since the map type is itself a map.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valB = localStack[b];  // left-hand side
				valC = localStack[c];  // right-hand side
				Int32 isaResult = 0;
				if (valB.IsNull() && valC.IsNull()) {
					isaResult = 1;
				} else if (valB.IsError()) {
					// Error-specific isa rules:
					//   e isa error   -> 1
					//   e1 isa e2     -> 1 if e2 is in e1's __isa chain (not e1 itself)
					if (valC.RefEquals(ErrorType())) {
						isaResult = 1;
					} else if (valC.IsError() && valB.Isa().IsaContains(valC)) {
						isaResult = 1;
					}
					localStack[a] = Value::Truth(isaResult);
					VM_NEXT();
				} else if (valC.IsMap()) {
					// Walk valB's __isa chain looking for valC
					if (valB.IsMap()) {
						val = valB;  // val is "current"; valA (below) is "next" in the __isa chain
						for (Int32 depth = 0; depth < 256; depth++) {
							if (!val.TryGet(Value::magicIsA, &valA)) {
								break; // (break from the loop; do NOT do VM_NEXT()
							}
							if (valA.RefEquals(valC)) {
								isaResult = 1;
								break; // (break from the loop; do NOT do VM_NEXT()
							}
							val = valA;
						}
					}
					// If not found via __isa chain, check built-in type maps
					if (isaResult == 0) {
						if (valB.IsNumber() && valC.RefEquals(NumberType())) {
							isaResult = 1;
						} else if (valB.IsString() && valC.RefEquals(StringType())) {
							isaResult = 1;
						} else if (valB.IsList() && valC.RefEquals(ListType())) {
							isaResult = 1;
						} else if (valB.IsMap() && valC.RefEquals(MapType())) {
							isaResult = 1;
						} else if (valB.IsFuncRef() && valC.RefEquals(FunctionType())) {
							isaResult = 1;
						}
					}
				}
				localStack[a] = Value::Truth(isaResult);
				VM_NEXT();
			}

			VM_CASE(METHFIND_rA_rB_rC) {
				// Method lookup: walk __isa chain of R[B] looking for key R[C]
				// R[A] = the value found
				// Side effects: pendingSelf = R[B], pendingSuper = containing map's __isa
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valB = localStack[b];  // container
				Int32 found = LookupMember(valB, localStack[c], &val, &valD);
				localStack[a] = val;
				if (found == MemberMethod) {
					pendingSelf = valB;
					pendingSuper = valD;
					hasPendingContext = Boolean(true);
				} else if (found == MemberField) {
					hasPendingContext = Boolean(false);
				} else if (found == MemberElement) {
					// pendingSelf is left as it was (long-standing behavior)
					hasPendingContext = Boolean(true);
				}
				VM_NEXT();
			}

			VM_CASE(SETRFIND_rA_rB_rC) {
				// R[A] = the property setter for key R[C] on map R[B], or null
				// if there is none.  This is the write-side twin of METHFIND:
				// the code generator emits it ahead of every map member/index
				// assignment, branches to a plain IDXSET when the result is
				// null, and otherwise calls what it found with the right-hand
				// side as the one argument.  See LANGUAGE_CHANGES.md.
				//
				// Side effects on a hit, exactly as METHFIND: pendingSelf is
				// the map written to (NOT the map the setter was found on),
				// and pendingSuper is that map's __isa, so `super.x = v`
				// inside a setter resumes the search above it.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				localStack[a] = Value::Null;

				valB = localStack[b];  // container
				valC = localStack[c];  // property name
				if (!valB.IsMap() || !valC.IsString()) {
					VM_NEXT();
				}
				// Frozen wins: leave it to the plain store to raise the usual
				// error, so that `freeze` keeps its flat meaning and a setter
				// can never run on an object that is supposed to be immutable.
				if (valB.IsFrozen()) {
					VM_NEXT();
				}
				// A key that already ends in "=" is never intercepted, so that
				// installing a setter does not go looking for "x==".
				if (valC.IsSetterKey()) {
					VM_NEXT();
				}
				// The whole chain is known to hold no setter: no key to build,
				// no lookup to do.  This is the ordinary case for ordinary
				// maps, and after the first assignment it is one compare.
				if (!ChainHasSetter(valB)) {
					VM_NEXT();
				}

				// Only the __isa chain, deliberately not the type maps: an
				// "x=" on the shared `map` type would intercept assignment to
				// every map in the program.  See LANGUAGE_CHANGES.md.
				if (!valB.LookupWithOrigin(valC.SetterKey(), &val, &valD)) {
					VM_NEXT();
				}

				if (val.IsNull()) {
					// A null setter marks the property read-only.  The error is
					// raised here rather than by a stand-in function precisely
					// because we still have the key, and can name it.
					RaiseRuntimeError("Property '{0}' is read-only", valC);
					VM_NEXT();
				}
				if (!val.IsFuncRef()) {
					RaiseRuntimeError("Invalid setter: '{0}=' is not a function", valC);
					VM_NEXT();
				}
				localStack[a] = val;
				pendingSelf = valB;
				pendingSuper = valD;
				hasPendingContext = Boolean(true);
				VM_NEXT();
			}

			VM_CASE(IDXGET_rA_rB_rC) {
				// Bracket-index lookup: R[A] = R[B][R[C]], with type-map fallback,
				// but never auto-invokes a funcRef result.
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valB = localStack[b];  // container
				valC = localStack[c];  // index
				typeMap = Value::Null;

				if (valB.IsError()) {
					// Indexing into an error, as an rvalue, evaluates to the error
					// itself, whatever the index (lvalue use terminates; see IDXSET).
					localStack[a] = valB;
					hasPendingContext = Boolean(false);
					VM_NEXT();
				}
				if (valB.IsMap()) {
					if (valB.LookupWithOrigin(valC, &val, &valD)) {
						localStack[a] = val;
						hasPendingContext = Boolean(false);
						VM_NEXT();
					}
					typeMap = MapType();
				} else if (valB.IsList()) {
					typeMap = ListType();
				} else if (valB.IsString()) {
					typeMap = StringType();
				} else if (valB.IsNumber()) {
					typeMap = NumberType();
				}
				if (typeMap.IsNull()) {
					RaiseRuntimeError("Can't index into {0}", valB);
					localStack[a] = Value::Null;
				} else if (typeMap.TryGet(valC, &val)) {
					localStack[a] = val;
				} else if (valC.IsNumber()) {
					int index = valC.IntValue();
					if (valB.IsList()) {
						localStack[a] = CheckListIndex(valB, valC) ? valB.ListGet(index) : Value::Null;
					} else if (valB.IsString()) {
						localStack[a] = CheckStringIndex(valB, valC) ? valB.Substring(index, 1) : Value::Null;
					} else {
						RaiseRuntimeError("Can't index into {0}", valB);
						localStack[a] = Value::Null;
					}
				} else {
					RaiseRuntimeError("Key Not Found: '{0}' not found in map", valC);
					localStack[a] = Value::Null;
				}
				hasPendingContext = Boolean(false);
				VM_NEXT();
			}

			VM_CASE(SETSELF_rA) {
				// Override pendingSelf with R[A] (used for super.method() calls)
				Byte a = BytecodeUtil::Au(instruction);
				pendingSelf = localStack[a];
				hasPendingContext = Boolean(true);
				VM_NEXT();
			}

			VM_CASE(CALLIFREF_rA) {
				// If R[A] is a funcref and we have pending context, auto-invoke it
				// (like LOADC does for variable references). If not a funcref,
				// just clear pending context.
				Byte a = BytecodeUtil::Au(instruction);
				val = localStack[a];

				if (!val.IsFuncRef() || !hasPendingContext) {
					// Not a funcref or no context — clear pending state and leave value as-is
					hasPendingContext = Boolean(false);
					pendingSelf = Value::Null;
					pendingSuper = Value::Null;
					VM_NEXT();
				}

				// Auto-invoke the funcref with zero args
				FuncDef autoCallee = nullptr;
				Int32 status = AutoInvokeFuncRef(val, a, pc, baseIndex, currentFunc, &autoCallee);
				// (The callee may have grown the stack -- e.g. a native callback
				// that ran script via RunFunction -- so re-derive localStack.)
				localStack = &stack[0] + baseIndex;
				// An intrinsic ran (its cost can be anything), so check the time limit.
				if (timeLimited && status != 0 && ElapsedTime() >= deadline) {
					cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
					cyclesLeft = 0;
					cyclesBeyond = 0;
				}
				if (status == -2) {
					// Native callback pending.  If it pushed a call (PushCall), resync
					// to the pushed frame and run it inline; otherwise exit RunInner.
					if (_hasPendingManualCall) {
						pc = PC;
						baseIndex = BaseIndex;
						currentFunc = CurrentFunction;
						SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					} else {
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}
				} else if (status == 0) {
					// Frame was pushed — switch to callee
					baseIndex += curFuncRaw->MaxRegs;
					pc = 0;
					currentFunc = autoCallee;
					SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
				}
				VM_NEXT();
			}

			VM_CASE(RETURN) {
				// Return value convention: value is in base[0]
				val = stack[baseIndex];

				// Gather the current execution-context frame's locals VarMap if one exists
				// (makes closure values survive beyond the function's lifetime).
				CallInfo frame = callStack[callStackTop - 1];
				if (!frame.LocalVarMap.IsNull()) {
					frame.LocalVarMap.Gather();
					frame.LocalVarMap = Value::Null;
					callStack[callStackTop - 1] = frame;  // write back (CallInfo is a struct)
				}

				// Erase this frame's register names.  A callee's frame base sits
				// past the caller's *in-use* registers, not past its MaxRegs, so
				// these registers commonly overlap the caller's frame (and, more
				// often still, a grandparent's).  Any name left behind here would
				// be picked up by the enclosing frame's VarMapBacking -- which
				// scans names[] over the whole frame -- and bound to what is, for
				// that frame, a scratch register.  The `import` intrinsic's SetVar
				// hit this: a module's top-level `Foo` left names[] tagged inside
				// the importer's temporaries, so binding the module map by name
				// landed in a register the next expression overwrote.  Names must
				// be cleared after the Gather above, which reads them to tell
				// live entries from dead ones.
				// (maxRegs is pulled out so that the `for` line itself needs no
				// C++ override comment: the transpiler does not count the braces
				// on such lines, which throws off its VM_CASE/VM_NEXT tracking.)
				Int32 maxRegs = curFuncRaw->MaxRegs;
				for (Int32 ni = 0; ni < maxRegs; ni++) {
					names[baseIndex + ni] = Value::Null;
				}

				// Pop the current execution-context frame.
				callStackTop--;

				// Detect return from a manually-pushed call (RunFunction, or an
				// import module): save the result and stop RunInner so the
				// pusher gets control back.  This has to be tested BEFORE the
				// empty-stack check below, because a RunFunction made while no
				// program is on the stack -- between runs, or after one has
				// ended -- pushes the bottom frame itself, and popping that is
				// the end of the manual call, not the end of a program.
				if (_hasPendingManualCall && callStackTop == _pendingManualCallDepth - 1) {
					ManualCallResult = val;
					_hasPendingManualCall = Boolean(false);
					cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
					cyclesLeft = 0;
					cyclesBeyond = 0;
				}

				if (callStackTop == 0) {
					// We just popped @main's frame — execution is complete.
					SaveState(pc, baseIndex, currentFunc);
					IsRunning = Boolean(false);
					CyclesExecuted += cycleBudget - cyclesLeft;
					return val;
				}

				// Restore the caller's execution state from its frame.
				CallInfo callInfo = callStack[callStackTop];
				pc = callInfo.ReturnPC;
				baseIndex = callInfo.ReturnBase;
				currentFunc = callInfo.ReturnFunc;
				SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);

				if (callInfo.CopyResultToReg >= 0) {
					stack[baseIndex + callInfo.CopyResultToReg] = val;
				}

				VM_NEXT();
			}

			VM_CASE(ITERGET_rA_rB_rC) {
				// R[A] = entry from R[B] at iterator position R[C]
				// For lists: same as list[index]
				// For strings: same as string[index]
				// For maps: returns {"key":k, "value":v} via map_iter_entry
				Byte a = BytecodeUtil::Au(instruction);
				Byte b = BytecodeUtil::Bu(instruction);
				Byte c = BytecodeUtil::Cu(instruction);
				valB = localStack[b];  // container
				Int32 idx = localStack[c].IntValue();

				if (valB.IsList()) {
					localStack[a] = valB.ListGet(idx);
				} else if (valB.IsMap()) {
					localStack[a] = valB.IterEntry(idx);
				} else if (valB.IsString()) {
					localStack[a] = valB.Substring(idx, 1);
				} else {
					localStack[a] = Value::Null;
				}
				VM_NEXT();
			}

			VM_CASE(ERRCHK_rA) {
				// Halt if R[A] holds an error.  Emitted after any expression
				// compiled as a bare statement: its value goes nowhere, so an
				// error there is one nobody can ever catch.  Assigning the
				// expression to a variable (or passing it along) suppresses
				// this check, which is how a caller "catches" the error.
				Byte a = BytecodeUtil::Au(instruction);
				if (localStack[a].IsError()) RaiseUncaughtError(localStack[a]);
				VM_NEXT();
			}

			VM_DISPATCH_END();
	}
	VM_DISPATCH_BOTTOM();
	
	// Save state after loop exit (e.g. from error condition)
	SaveState(pc, baseIndex, currentFunc);
	CyclesExecuted += cycleBudget - cyclesLeft;
	return Value::Null;
}
bool VMStorage::GrowStack(Int32 neededSlots) {
	if (neededSlots > MaxStackSlots) {
		RaiseRuntimeError("Stack Overflow");
		return Boolean(false);
	}
	Int32 count = stack.Count();
	Int32 newCount = count < 256 ? 256 : count;
	while (newCount < neededSlots) newCount *= 2;
	if (newCount > MaxStackSlots) newCount = MaxStackSlots;
	for (Int32 i = count; i < newCount; i++) {
		stack.Add(Value::Null);
		names.Add(Value::Null);
	}
	return Boolean(true);
}
bool VMStorage::GrowCallStack() {
	Int32 count = callStack.Count();
	if (count >= _maxCallDepth) {
		RaiseRuntimeError("Call stack overflow");
		return Boolean(false);
	}
	Int32 newCount = count < 16 ? 16 : count * 2;
	if (newCount > _maxCallDepth) newCount = _maxCallDepth;
	for (Int32 i = count; i < newCount; i++) {
		callStack.Add(CallInfo(0, 0, nullptr));
	}
	return Boolean(true);
}
void VMStorage::NoteSetterDefined(Value map) {
	if (map.IsMap()) GCManager::Maps.SetSetterStatus(map.ItemIndex(), -1);
	GCManager::NoteSetterChange();
}
void VMStorage::NoteKeyRemoved(Value key) {
	if (key.IsSetterKey() || key.IsIsaKey()) GCManager::NoteSetterChange();
}
Boolean VMStorage::ChainHasSetter(Value map) {
	Int32 gen = GCManager::SetterGeneration;
	Value current = map;
	Value next = Value::Null;
	Int32 toStamp = 0;   // maps from `map` up that this walk proves clean
	for (Int32 depth = 0; depth < 256; depth++) {
		if (!current.IsMap()) break;   // ran off the end of the chain: clean
		Int32 status = GCManager::Maps.GetRef(current.ItemIndex())._setterStatus;
		if (status == -1) return Boolean(true);
		if (status == gen) break;      // already stamped; so is everything above
		toStamp++;                     // clean, if the rest of the walk agrees
		if (!current.TryGet(Value::magicIsA, &next)) break;
		current = next;
	}

	// Clean.  Stamp exactly the maps the walk proved clean, so that the next
	// assignment to any of them is a single compare.
	Value stampAt = map;
	for (Int32 i = 0; i < toStamp; i++) {
		GCManager::Maps.SetSetterStatus(stampAt.ItemIndex(), gen);
		if (!stampAt.TryGet(Value::magicIsA, &next)) break;
		stampAt = next;
	}
	return Boolean(false);
}
Boolean VMStorage::WouldFormIsaCycle(Value target,Value newIsa) {
	Value current = newIsa;
	Value next = Value::Null;
	for (Int32 depth = 0; depth < 256; depth++) {
		if (current.RefEquals(target)) return Boolean(true);
		if (!current.IsMap()) return Boolean(false);
		if (!current.TryGet(Value::magicIsA, &next)) return Boolean(false);
		current = next;
	}
	return Boolean(true);
}
Value VMStorage::OrderTypeError(Value a,Value b) {
	return ErrorTypes::RuntimeError(StringUtils::Format("Type error: can't compare {0} and {1}",
		a.TypeName(), b.TypeName()));
}
const Int32 VMStorage::MemberMissing = 0; // not found; a runtime error was raised
const Int32 VMStorage::MemberMethod = 1; // from the container or its type; self = container
const Int32 VMStorage::MemberField = 2; // an error's own field; no call context
const Int32 VMStorage::MemberElement = 3; // numeric index into a list or string
FORCE_INLINE void VMStorage::SwitchFrame(const FuncDef& currentFunc, Int32 baseIndex,
		FuncDefStorage* &curFuncRaw, Int32 &codeCount,
		UInt32* &curCode, Value* &curConstants,
		Value* &localStack) {
	// Keep the frame-identifying fields current at every frame switch, so
	// BuildStackTrace is accurate at any point (paired with PC = pc in the loop).
	CurrentFunction = currentFunc;
	BaseIndex = baseIndex;
	curFuncRaw = currentFunc.get_storage();
	codeCount = curFuncRaw->Code.Count();
	curCode = &curFuncRaw->Code[0];
	curConstants = curFuncRaw->Constants.Count() > 0 ? &curFuncRaw->Constants[0] : nullptr;
	// (Read the stack base fresh each time; it moves when the stack grows.)
	localStack = &stack[0] + baseIndex;
}
Int32 VMStorage::ResolveGlobalRef(FuncDef func,Int32 refIdx) {
	_globals.ResolveRefs(func);
	return func.GlobalSlots()[refIdx];
}
Value VMStorage::GlobalMiss(FuncDef func,Int32 refIdx) {
	Value name = func.GlobalNames()[refIdx];
	Value result;
	if (_intrinsics.TryGetValue(name, &result)) return result;

	// self/super read as null outside a method, matching LookupVariable.
	if (name == Value::selfString || name == Value::superString) return Value::Null;

	RaiseRuntimeError("Undefined Identifier: '{0}' is unknown in this context", name);
	return Value::Null;
}
Value VMStorage::GetGlobalsVarMap() {
	if (IsNull(_globals)) return Value::Null;
	return _globals.AsMap();
}
Value VMStorage::LookupParamByName(String varName) {
	// Look up a parameter by name in the current frame.  This is provided
	// mainly for compatibility with 1.x; modern code should find parameters
	// by position, which is more efficient than searching by name.
	// Returns the value if found, or null if not found.
	FuncDef func = CurrentFunction;
	Value nameVal = Value::make_string(varName);
	for (Int32 i = 0; i < func.ParamNames().Count(); i++) {
		if (func.ParamNames()[i] == nameVal) {
			return stack[BaseIndex + 1 + i];
		}
	}
	return Value::Null;
}
Value VMStorage::LookupVariable(Value varName) {
	// Look up a variable in outer context (and eventually globals)
	// Returns the value if found, or null if not found
	Value result;		
	if (callStackTop > 0) {
		CallInfo currentFrame = callStack[callStackTop - 1];  // Current frame, not next frame
		// Check locals VarMap for variables set dynamically (e.g. by the import intrinsic).
		// This mirrors what user code "locals[varName] = x" does at runtime.
		if (!currentFrame.LocalVarMap.IsNull()) {
			if (currentFrame.LocalVarMap.TryGet(varName, &result)) {
				return result;
			}
		}
		if (!currentFrame.OuterVarMap.IsNull()) {
			if (currentFrame.OuterVarMap.TryGet(varName, &result)) {
				return result;
			}
		}
	}

	// Check the global namespace.  Unassigned slots (a global that was removed,
	// or one a not-yet-executed reference created) report as absent, so the
	// search falls through to the intrinsics exactly as if the name were new.
	if (!IsNull(_globals)) {
		if (_globals.AsMap().TryGet(varName, &result)) {
			return result;
		}
	}

	// Check intrinsics table
	if (_intrinsics.TryGetValue(varName, &result)) {
		return result;
	}

	// self/super return null when not in a method context
	if (varName == Value::selfString || varName == Value::superString) {
		return Value::Null;
	}

	// Variable not found anywhere — raise an error
	RaiseRuntimeError("Undefined Identifier: '{0}' is unknown in this context", varName);
	return Value::Null;
}

} // end of namespace MiniScript
