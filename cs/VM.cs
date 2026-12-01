using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using static System.Runtime.CompilerServices.MethodImplOptions;
// H: #include "value.h"
// H: #include "FuncDef.g.h"
// H: #include "IntrinsicAPI.g.h"
// H: #include "ErrorTypes.g.h"
// H: #include "value_map.h"
// H: #include <vector>
// H: #include <chrono>
// H: #include "GCManager.g.h"
// H: #include "Globals.g.h"
// H: #include "CoreIntrinsics.g.h"
// CPP: #include "value_list.h"
// CPP: #include "value_string.h"
// CPP: #include "Bytecode.g.h"
// CPP: #include "Intrinsic.g.h"
// H: #include "IntrinsicSet.g.h"
// CPP: #include "CoreIntrinsics.g.h"
// CPP: #include "IOHelper.g.h"
// CPP: #include "Disassembler.g.h"
// CPP: #include "StringUtils.g.h"
// CPP: #include "CS_value_util.h"
// CPP: #include "dispatch_macros.h"
// CPP: #include "vm_error.h"
// CPP: #include "Interpreter.g.h"
// CPP: #include "cstr_arena.h"
// CPP: #include <chrono>
// CPP: #ifdef __APPLE__
// CPP: #include <mach/mach_time.h>
// CPP: #endif


namespace MiniScript {

// Call stack frame (return info)
public struct CallInfo {
	public Int32 ReturnPC;        // where to continue in caller (PC index)
	public Int32 ReturnBase;      // caller's base pointer (stack index)
	public FuncDef ReturnFunc;    // caller's function definition
	public Int32 CopyResultToReg; // register number to copy result to, or -1
	public Value LocalVarMap;     // VarMap representing locals, if any
	public Value OuterVarMap;     // VarMap representing outer variables (closure context)

	public CallInfo(Int32 returnPC, Int32 returnBase, FuncDef returnFunc, Int32 copyToReg=-1) {
		ReturnPC = returnPC;
		ReturnBase = returnBase;
		ReturnFunc = returnFunc;
		CopyResultToReg = copyToReg;
		LocalVarMap = Value.Null;
		OuterVarMap = Value.Null;
	}

	public CallInfo(Int32 returnPC, Int32 returnBase, FuncDef returnFunc, Int32 copyToReg, Value outerVars) {
		ReturnPC = returnPC;
		ReturnBase = returnBase;
		ReturnFunc = returnFunc;
		CopyResultToReg = copyToReg;
		LocalVarMap = Value.Null;
		OuterVarMap = outerVars;
	}

	public Value GetLocalVarMap(List<Value> registers, List<Value> names, int baseIdx, int regCount) {
		if (LocalVarMap.IsNull()) {
			// Create a new VarMap with references to VM's stack and names arrays
			if (regCount == 0) {
				// We have no local vars at all!  Make an ordinary map.
				LocalVarMap = Value.make_map(4);	// This is safe, right?
			} else {
				LocalVarMap = Value.make_varmap(registers, names, baseIdx, regCount);
			}
		}
		return LocalVarMap;
	}
}

// Snapshot of the VM's "pending call" state: a deferred intrinsic continuation
// (callback + where to store its result) plus the manual-call sentinel.  This is
// saved on a stack whenever an intrinsic's first call goes pending (returns
// done=false), so that a pending intrinsic nested inside another one -- an
// import that itself imports, or a `wait` inside an imported module -- can
// restore the outer pending call once the inner one completes.  See
// InvokeNativeCallback and Run.
public struct PendingCallState {
	public NativeCallbackDelegate Callback;  // pending intrinsic continuation (null if none)
	public FuncDef Callee;                   // callee FuncDef, for reconstructing Context
	public Int32 CalleeBase;                 // base index for reconstructing Context
	public Int32 ArgCount;                   // arg count for reconstructing Context
	public Int32 ResultIndex;                // absolute stack index for the (partial) result
	public Boolean OwnsSavedState;           // saved _pendingOwnsSavedState
	public Boolean HasManual;                // saved _hasPendingManualCall
	public Int32 ManualDepth;                // saved _pendingManualCallDepth
	public Value ManualResult;               // saved ManualCallResult

	public PendingCallState(NativeCallbackDelegate callback, FuncDef callee, Int32 calleeBase, Int32 argCount, Int32 resultIndex, Boolean ownsSavedState, Boolean hasManual, Int32 manualDepth, Value manualResult) {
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
}

// VM state
public class VM {
	public Boolean DebugMode = false;
	private List<Value> stack;
	private List<Value> names;		// Variable names parallel to stack (null if unnamed)

	// Reference to the Interpreter that owns this VM (may be null if VM is used standalone).
	// (Note that in C++, this is a raw pointer to the InterpreterStorage, due to annoying
	// circular-header-dependency issues.)  The same Get/Set interface works on both C#/C++.
	private Interpreter interpreter = null; // H: private: InterpreterStorage* interpreter = nullptr;
	public void SetInterpreter(Interpreter interp) { // NO_INLINE
		interpreter = interp; // CPP: interpreter = interp.get_storage();
	}
	// H_WRAPPER: public: void SetInterpreter(InterpreterStorage* p) { get()->interpreter = p; }
	// H_WRAPPER: public: operator void*() { return storage.get(); }
	// H_WRAPPER: // Allows passing a VM where void* vm is expected, same as VMStorage.
	public Interpreter GetInterpreter() { // NO_INLINE
		return interpreter; // CPP: return Interpreter(interpreter);
	}

	// callStack is indexed by execution depth: callStack[0] is always @main's execution
	// context (globals live here), callStack[1] is the first user function call, etc.
	// callStackTop is the index of the next free slot (== current depth + 1).
	// Invariant: callStackTop >= 1 during all execution (set up in Reset).
	// Both callStack and the register stack (stack/names) start small and grow
	// by doubling as needed; see GrowCallStack and EnsureFrame.
	private List<CallInfo> callStack;
	private Int32 callStackTop;

	// Maximum call depth (number of call frames, including @main's).  Calls
	// past this raise "Call stack overflow".  Hosts may change this (via
	// SetMaxCallDepth); it is mainly a guard against runaway recursion, which
	// is a common beginner bug.
	public const Int32 DefaultMaxCallDepth = 100000;
	private Int32 _maxCallDepth = DefaultMaxCallDepth;

	// Hard backstop on the register stack size, in slots.  The call-depth limit
	// is what normally stops runaway recursion; this just keeps the register
	// stack from growing without bound (or overflowing Int32 when doubling).
	private const Int32 MaxStackSlots = 64 * 1024 * 1024;

	private IntrinsicSet _intrinsicSet = null;    // what intrinsics this VM has
	private Boolean _intrinsicSetChosen = false;  // false: IntrinsicSet.Default, as of Reset
	private Dictionary<Value, Value> _intrinsics; // _intrinsicSet's name -> FuncRef table
	private Value _intrinsicsMap;  // the `intrinsics` map for this VM, built lazily

	// GC mark-callback slot, for unregistering.
	private Int32 _markSlot = -1;

	// Execution state (persistent across RunSteps calls)
	public Int32 PC { get; private set; }
	public FuncDef CurrentFunction { get; private set; }
	public Boolean IsRunning { get; private set; }
	public Int32 BaseIndex { get; private set; }
	public Value Error { get; private set; }

	// Total instructions this VM has executed since Reset: in Run, and in any
	// nested RunFunction.  Run(maxCycles) can stop before using its whole slice
	// (a yield, a pending intrinsic, or the end of the program), so a host that
	// time-slices or budgets scripts should read this before and after a Run
	// rather than assume the full slice was used.  The count is kept at the
	// exits of the run loop, so it costs nothing per instruction.
	public Int64 CyclesExecuted { get; private set; }

	// Memory limit for this VM, in estimated bytes (see GCManager's byte
	// accounting), or 0 for no limit.  It is checked at each garbage
	// collection; a VM found over it stops with an "out of memory" runtime
	// error.  So that a limit is checked in time, a running VM with a limit
	// stops at a safe point to collect once it has allocated about the rest of
	// its limit (but at least an eighth of it) since the last collection; Run
	// does that collection itself.  A new limit takes effect at the next Run.
	public Int64 MemoryLimit = 0;

	// Estimated bytes this VM was using as of the last garbage collection: what
	// is reachable from its registers, call frames, globals and so on, except
	// for objects some other VM (or a host root) reached first.  Interned
	// (short) strings are counted as of the last full collection.  Cleared by
	// Reset, and set again by the next collection.
	public Int64 MemoryUsed { get; private set; }

	// The interned-string part of MemoryUsed, as of the last full collection.
	private Int64 _internedBytes = 0;

	// Set by a collection that found this VM over MemoryLimit; the error is
	// raised when the VM next reaches a safe point in Run (see RaiseOutOfMemory).
	private Boolean _memoryExceeded = false;

	// True when `yielding` was set only to stop RunInner at the next
	// instruction so that Run can collect garbage or raise an out-of-memory
	// error there -- not because the script yielded.  Run clears both and
	// carries on.  Anything that really yields clears this (see RequestYield).
	private Boolean _safePointYield = false;

	// Set by the `exit` intrinsic: this run has asked its host to shut down,
	// and with what result code.  Per-VM rather than a host-side static because
	// a process can have several interpreters running at once -- a REPL driving
	// a child program, say -- and only the machine whose code called `exit` is
	// exiting.  Whoever drives that VM decides what exiting means for it: the
	// top-level host ends the process, while a host running a child program
	// just notes that the program is over.  Cleared by Reset, so each program
	// starts out not exiting.
	public Boolean ExitRequested { get; private set; }
	public Int32 ExitCode { get; private set; }

	// True when a runtime error has been raised but its stack trace has not
	// yet been attached.  Errors are often raised mid-instruction, before VM
	// state (PC, CurrentFunction) has been saved; the stack trace is therefore
	// built later, at the next SaveState, when that state is accurate.
	private Boolean _errorStackPending = false;

	// The global namespace.  This is the ONE place a global lives: there is no
	// register copy, no second tier, and no REPL-versus-not distinction.  It
	// outlives any individual compilation, so a REPL line, a chained program, or
	// an embedded interpreter all keep the same object (see notes/GLOBALS.md).
	//
	// The reference is on the VM rather than only on the Interpreter on purpose:
	// a function compiled by interpreter A but called from VM B resolves its
	// globals in B, which is what makes seeding a child interpreter from a parent
	// work.  Normally the owning Interpreter hands one in at Reset; a standalone
	// VM makes its own.
	private Globals _globals;

	// _globals.Id(), kept alongside so the per-access cache guard in GlobalSlot is
	// a bare field compare rather than a walk out to the Globals object.  Must be
	// updated everywhere _globals is.  Zero is never a valid Id, so a VM with no
	// namespace can never validate a stale FuncDef cache.
	private Int64 _globalsId;

	public Globals GetGlobals() {
		return _globals;
	}

	// Run in someone else's global namespace from here on.  Takes effect at once,
	// mid-run included: nothing caches a global anywhere.  The caller keeps
	// ownership of both namespaces -- this does not Release the outgoing one.
	//
	// Compiled code does cache name -> slot resolutions, but those are guarded by
	// the namespace's Id, so switching here invalidates every one of them at a
	// stroke; the next global access re-resolves against the new table.
	public void SetGlobals(Globals globals) {
		_globals = globals;
		_globalsId = (globals != null) ? globals.Id() : 0;
	}

	// The built-in type maps this VM's code sees: its program's own copies (see
	// CoreIntrinsics.ListTypeIn and PerProgram.cs), so changes a script makes to
	// `list`, `string`, etc. stay within that program.  Switching namespaces with
	// SetGlobals switches type maps along with the variables.  A VM with no
	// namespace at all (between SetGlobals(null) and its next Reset) falls back
	// to the shared templates, so that `isa` still works there.
	public Value ListType() {
		if (_globals == null) return CoreIntrinsics.ListType();
		return CoreIntrinsics.ListTypeIn(_globals);
	}

	public Value StringType() {
		if (_globals == null) return CoreIntrinsics.StringType();
		return CoreIntrinsics.StringTypeIn(_globals);
	}

	public Value MapType() {
		if (_globals == null) return CoreIntrinsics.MapType();
		return CoreIntrinsics.MapTypeIn(_globals);
	}

	public Value NumberType() {
		if (_globals == null) return CoreIntrinsics.NumberType();
		return CoreIntrinsics.NumberTypeIn(_globals);
	}

	public Value FunctionType() {
		if (_globals == null) return CoreIntrinsics.FunctionType();
		return CoreIntrinsics.FunctionTypeIn(_globals);
	}

	public Value ErrorType() {
		if (_globals == null) return CoreIntrinsics.ErrorType();
		return CoreIntrinsics.ErrorTypeIn(_globals);
	}

	// The `intrinsics` map: name -> funcref for every intrinsic this VM has,
	// in the order of its IntrinsicSet, frozen.  It lists exactly what this
	// VM's code can reach by name.
	public Value IntrinsicsMap() {
		if (_intrinsicsMap.IsNull()) {
			if (_intrinsicSet == null) SetIntrinsicSet(IntrinsicSet.Default());
			_intrinsicsMap = _intrinsicSet.MakeMap();
		}
		return _intrinsicsMap;
	}

	// Give this VM the intrinsics it should have (see IntrinsicSet).  This
	// freezes the set.  Pass null to go back to the default: every registered
	// intrinsic, as of each Reset.  Takes effect at once, though normally a
	// host calls it before Reset.
	public void SetIntrinsics(IntrinsicSet set) {
		_intrinsicSetChosen = (set != null);
		if (set == null) set = IntrinsicSet.Default();
		set.Freeze();
		SetIntrinsicSet(set);
	}

	// The intrinsics this VM has (null until its first Reset, if not set).
	public IntrinsicSet GetIntrinsics() {
		return _intrinsicSet;
	}

	private void SetIntrinsicSet(IntrinsicSet set) {
		_intrinsicSet = set;
		_intrinsics = set.Table();
		_intrinsicsMap = Value.Null;
	}

	// Pending self/super for method calls, set by METHFIND/SETSELF,
	// consumed by the next CALL instruction
	private Value pendingSelf;
	private Value pendingSuper;
	private bool hasPendingContext;

	// Pending intrinsic continuation: when an intrinsic returns done=false,
	// we store the state here so Run can re-invoke it on the next call.
	// The partial result value is stored in stack[_pendingResultIndex].
	private NativeCallbackDelegate _pendingCallback = null;
	private FuncDef _pendingCallee = null;  // callee FuncDef, for reconstructing Context (param names)
	private Int32 _pendingCalleeBase = 0;   // base index for reconstructing Context
	private Int32 _pendingArgCount = 0;     // arg count for reconstructing Context
	private Int32 _pendingResultIndex = 0;  // absolute stack index for result (and partial result)

	// Support for manually-pushed calls (used by the import intrinsic, and by
	// RunFunction).  When _hasPendingManualCall is true, Run() skips callback
	// re-invocation and runs RunInner so the pushed function can execute first.
	private Boolean _hasPendingManualCall = false;
	private Int32 _pendingManualCallDepth = 0;  // callStackTop value after the push
	public Value ManualCallResult = Value.Null;    // return value of the manually-pushed call

	// True when the current pending continuation (_pendingCallback) owns an
	// entry on _pendingCallStack: the state that was current when its first call
	// went pending.  Used by Run() to decide whether completing that
	// continuation should pop and restore that outer state.
	private Boolean _pendingOwnsSavedState = false;
	// Stack of outer pending-call states, one per pending intrinsic still
	// waiting to complete, so a pending intrinsic nested inside another (an
	// import that imports another module, or a `wait` inside an imported module)
	// doesn't clobber the outer one's continuation.  Pushed by
	// InvokeNativeCallback when an intrinsic's first call goes pending; popped
	// by Run() when that intrinsic's continuation completes.  See
	// PendingCallState.
	private List<PendingCallState> _pendingCallStack;

	// Top of the register stack currently in use by an active native (intrinsic)
	// callback: calleeBase + callee.MaxRegs, set for the duration of each
	// InvokeNativeCallback.  A re-entrant call made from inside a native callback
	// (see RunFunction) must place its frame above this so it doesn't clobber
	// the intrinsic's own argument/working registers.  Zero when no native
	// callback is on the C++ stack.
	private Int32 _nativeFrameTop = 0;
	// ...and the callStackTop when that callback was entered, for PushCall.
	private Int32 _nativeCallStackTop = 0;

	// Set by PushCall when the call it was asked to make finished on the spot
	// (the callee was itself an intrinsic), with the result already in
	// ManualCallResult.  InvokeNativeCallback then re-invokes the calling
	// intrinsic at once instead of treating its not-done result as pending.
	private Boolean _pushedCallDone = false;

	// How many RunFunction calls are currently driving script code.  While this
	// is nonzero, the host is blocked waiting for a result, so there is no
	// "later" in which to resume an intrinsic that goes pending (wait, exec,
	// import) or to come back after a yield; both are runtime errors instead.
	private Int32 _runFunctionDepth = 0;

	// Set by the "yield" intrinsic; host app can check and clear this.
	// To make the VM yield, an intrinsic should call RequestYield rather than set
	// this directly, so the yield can't be mistaken for an internal safe-point
	// stop (see _safePointYield) that happened in the same instruction.
	public bool yielding = false;

	// Yield: stop at the next instruction and return to the host.
	public void RequestYield() {
		yielding = true;
		_safePointYield = false;
	}

	// Ask the running VM on this thread (if any) to stop at its next
	// instruction, so that Run can act at a safe point -- collect garbage, or
	// raise an out-of-memory error.  Unlike a yield, Run then resumes the slice.
	// (GCManager.NoteAlloc calls this when a collection is due.)
	public static void RequestSafePoint() {
		VM vm = _activeVM;
		if (vm != null) vm.StopForSafePoint();
	}

	private void StopForSafePoint() {
		if (yielding) return;	// stopping anyway, and Run checks on the way out
		yielding = true;
		_safePointYield = true;
	}

	// How much more this VM may allocate before Run should collect and check
	// its memory limit: the rest of the limit, but at least an eighth of it, so
	// a script running close to its limit doesn't collect every few
	// instructions.  (So between checks, its live data plus new garbage can
	// reach about 1.125 times its limit.)
	private Int64 MemoryHeadroom() {
		if (MemoryLimit <= 0) return Int64.MaxValue;
		Int64 headroom = MemoryLimit - MemoryUsed;
		Int64 minHeadroom = MemoryLimit / 8;
		if (headroom < minHeadroom) headroom = minHeadroom;
		return headroom;
	}

	// Stop with an out-of-memory runtime error.  Call only between
	// instructions, outside RunInner.
	private void RaiseOutOfMemory() {
		_memoryExceeded = false;
		RaiseRuntimeError(StringUtils.Format("Out of memory: this script is using about {0} bytes, over its limit of {1}",
			MemoryUsed, MemoryLimit));
		SaveState(PC, BaseIndex, CurrentFunction);
	}

	// Wall-clock start time, set in Reset(), used by the "time" intrinsic and
	// by Run's time limit.  On Apple platforms the C++ build reads
	// mach_absolute_time (about 4 ns, vs. 16 for steady_clock, which on macOS
	// reads the same clock), since a time-limited Run reads it after every
	// intrinsic call.
	// OFI: skip that read after intrinsics marked constant-time (abs, len, ...),
	// whose cost doesn't depend on their input; it matters most where the clock
	// is slower (e.g. Linux, ~20 ns).
	//*** BEGIN CS_ONLY ***
	private System.Diagnostics.Stopwatch _stopwatch = new System.Diagnostics.Stopwatch();
	//*** END CS_ONLY ***
	/*** BEGIN H_ONLY ***
	private: std::chrono::steady_clock::time_point _startTime;
	private: uint64_t _startTicks = 0;   // (mach_absolute_time, on Apple)
	*** END H_ONLY ***/

	public double ElapsedTime() {
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
		return _stopwatch.Elapsed.TotalSeconds; // CPP:
	}

	// Thread-local active VM: set during Run(), so value operations
	// (like list_push) can report errors via the VM.
	[ThreadStatic] private static VM _activeVM;
	public static VM ActiveVM() {
		return _activeVM;
	}

	public Int32 StackSize() {
		return stack.Count;
	}
	
	public List<Value> GetStack() {
		return stack;
	}
	
	public List<Value> GetNames() {
		return names;
	}

	public Int32 CallStackDepth() {
		return callStackTop;
	}

	public Int32 GetMaxCallDepth() {
		return _maxCallDepth;
	}

	// Set the maximum call depth.  The limit is checked only when the call
	// stack must grow, so if it already has more slots than the new limit
	// allows, drop the unused ones above that (never any in use).
	public void SetMaxCallDepth(Int32 depth) {
		if (depth < 1) depth = 1;
		_maxCallDepth = depth;
		Int32 keep = depth > callStackTop ? depth : callStackTop;
		if (callStack.Count > keep) callStack.RemoveRange(keep, callStack.Count - keep);
	}

	public Value GetStackValue(Int32 index) {
		if (index < 0 || index >= stack.Count) return Value.Null;
		return stack[index];
	}

	public Value GetStackName(Int32 index) {
		if (index < 0 || index >= names.Count) return Value.Null;
		return names[index];
	}

	public CallInfo GetCallStackFrame(Int32 index) {
		if (index < 0 || index >= callStackTop) return new CallInfo(0, 0, null);
		return callStack[index];
	}

	public String FindShortName(Value v) {
		// Walk the global slot table directly — allocation-free and GC-safe.
		// (This used to scan @main's named registers, which is where globals
		// lived before notes/GLOBALS.md.)
		if (_globals != null) {
			Int32 slotCount = _globals.SlotCount();
			for (Int32 i = 0; i < slotCount; i++) {
				if (!_globals.ValueAtSlot(i).RefEquals(v)) continue;
				Value slotName = _globals.NameAtSlot(i);
				if (slotName.RefEquals(v)) continue;
				String name = slotName.ToString(null);
				// Skip `_` (the REPL's most recent result), as MiniScript 1.x does.
				if (name == "_") continue;
				return name;
			}
		}
		// This program's PerProgram values (type maps, modules) display by
		// their registered names, as `list`, `string`, `file`, etc.
		if (_globals != null) {
			String ppName = _globals.PerProgramName(v);
			if (ppName != null) return ppName;
		}
		// Fall back to the intrinsic short-name registry (host-registered names, etc.)
		return Intrinsic.GetShortName(v);
	}

	// stackSlots and callSlots are the *initial* sizes of the register stack and
	// call stack; both grow as needed (the call stack up to the max call depth).
	// The defaults are small, so a VM costs little memory until it needs more
	// (a VM parked waiting on I/O, say); growing is cheap, and rare.
	public VM(Int32 stackSlots=256, Int32 callSlots=16) {
		InitVM(stackSlots, callSlots);
	}

	private void InitVM(Int32 stackSlots, Int32 callSlots) {
		stack = new List<Value>();
		names = new List<Value>();
		callStack = new List<CallInfo>();
		callStackTop = 0;
		_globals = null;   // created (or adopted) at Reset
		_globalsId = 0;
		_intrinsicsMap = Value.Null;
		_pendingCallStack = new List<PendingCallState>();
		Error = Value.Null;

		// Initialize stack with null values
		for (Int32 i = 0; i < stackSlots; i++) {
			stack.Add(Value.Null);
			names.Add(Value.Null);		// No variable name initially
		}
		
		
		// Pre-allocate call stack capacity
		for (Int32 i = 0; i < callSlots; i++) {
			callStack.Add(new CallInfo(0, 0, null));
		}
		
		// Register as a source of roots for the GC system.
		_markSlot = GCManager.RegisterMarkCallback(MarkRoots, this); // CPP: _markSlot = GCManager::RegisterMarkCallback(VMStorage::MarkRoots, this);

		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private void CleanupVM() {
		GCManager.UnregisterMarkCallbackSlot(_markSlot);
		_markSlot = -1;
	}

	// H: public: ~VMStorage() { CleanupVM(); }
	// H: public: operator void*() { return this; }
	// H: // Allows passing ctx.vm (VMStorage&) where void* vm is expected (e.g. to_string,
	// H: // string_insert, etc.) without explicit casts at every call site.

	// GC mark callback responsible for protecting our stack, names, and
	// intrinsics from collection.
	public static void MarkRoots(object user_data) {
		VM vm = (VM)user_data; // CPP: VM vm(static_cast<VMStorage*>(user_data)->shared_from_this());
		// Memory use is whatever this marking reaches first (see MemoryUsed).
		Int64 heapBytesBefore = GCManager.MarkedHeapBytes();
		Int64 internedBytesBefore = GCManager.InternedStrings.MarkedBytes();
		Int32 liveTop = (vm.CurrentFunction != null) ? vm.BaseIndex + vm.CurrentFunction.MaxRegs : 0;
		for (Int32 i = 0; i < liveTop; i++) {
			GCManager.Mark(vm.stack[i]);
			GCManager.Mark(vm.names[i]);
		}
		// Intrinsic funcrefs are permanent GC roots (added via GCManager.AddRoot in
		// Intrinsic.EnsureBuilt), so they don't need to be marked here.
		// Mark compile-time constants of every function on the call chain.
		// Marking a function's constants reaches its nested-function templates
		// (themselves funcrefs), which cascade through GCFunction.MarkChildren —
		// so this transitively keeps the whole reachable FuncDef graph alive.
		vm.MarkFuncConstants(vm.CurrentFunction);
		// Mark LocalVarMap and OuterVarMap stored in CallInfo structs, plus the
		// caller FuncDef recorded in each frame.  These are not reachable from
		// the stack scan and must be marked explicitly.
		for (Int32 ci = 0; ci < vm.callStackTop; ci++) {
			GCManager.Mark(vm.callStack[ci].LocalVarMap);
			GCManager.Mark(vm.callStack[ci].OuterVarMap);
			vm.MarkFuncConstants(vm.callStack[ci].ReturnFunc);
		}
		GCManager.Mark(vm.ManualCallResult);
		// The error that stopped the VM, if any, so a host can still read it
		// after later collections.
		GCManager.Mark(vm.Error);
		// The global namespace is not on the register stack, so mark it here.
		// (Globals.AttachMap also roots the map directly, which covers a Globals
		// that no VM has adopted yet; this mark is what keeps it alive for a VM
		// that outlives its creator.)
		if (vm._globals != null) GCManager.Mark(vm._globals.AsMap());
		GCManager.Mark(vm._intrinsicsMap);
		// Manual-call results saved on the pending-call stack (nested imports).
		for (Int32 pi = 0; pi < vm._pendingCallStack.Count; pi++) {
			GCManager.Mark(vm._pendingCallStack[pi].ManualResult);
		}

		if (GCManager.IsFullCollection()) {
			vm._internedBytes = GCManager.InternedStrings.MarkedBytes() - internedBytesBefore;
		}
		vm.MemoryUsed = GCManager.MarkedHeapBytes() - heapBytesBefore + vm._internedBytes;
		if (vm.MemoryLimit > 0 && vm.MemoryUsed > vm.MemoryLimit && vm.IsRunning) {
			// Can't raise the error here, in the middle of a collection (and
			// perhaps of an intrinsic call); stop at the next instruction instead.
			vm._memoryExceeded = true;
			vm.StopForSafePoint();
		}
	}

	// Mark a function's compile-time constants (used by the GC root scan).
	// Recursion into nested-function templates happens via GCFunction.MarkChildren.
	private void MarkFuncConstants(FuncDef func) {
		if (func == null) return;
		List<Value> consts = func.Constants;
		for (Int32 i = 0; i < consts.Count; i++) GCManager.Mark(consts[i]);
		// Global-reference names are not in the constant pool -- GSTORE and the
		// GLOAD pair carry a reference index instead -- so they need marking of
		// their own.  Names long enough to be heap strings would otherwise be
		// swept out from under a function that has not run yet.
		List<Value> gnames = func.GlobalNames;
		for (Int32 i = 0; i < gnames.Count; i++) GCManager.Mark(gnames[i]);
	}

	// Push a manually-constructed call to a set of compiled functions (used by import).
	// The first function in importFunctions is treated as @main for the pushed call.
	// After this returns, the VM will run that function before re-invoking the pending
	// intrinsic callback.  The function's return value is placed in ManualCallResult.
	// intrinsicCalleeBase is ctx.baseIndex from the calling intrinsic.
	public void ManuallyPushCall(Int32 intrinsicCalleeBase, FuncDef importMain) {
		// Module frame sits just above the import intrinsic's 2-register frame (r0 + libname).
		Int32 calleeBase = intrinsicCalleeBase + 2;
		if (!EnsureFrame(calleeBase, importMain.MaxRegs)) return;

		// (The import intrinsic's own "libname" register name, which would
		// otherwise leak into the caller's locals, was already erased by
		// InvokeNativeCallback, as for every intrinsic.)
		for (Int32 i = 0; i < importMain.MaxRegs; i++) {
			stack[calleeBase + i] = Value.Null;
			names[calleeBase + i] = Value.Null;
		}

		if (callStackTop >= callStack.Count && !GrowCallStack()) return;
		callStack[callStackTop] = new CallInfo(PC, BaseIndex, CurrentFunction);
		callStackTop++;

		BaseIndex = calleeBase;
		CurrentFunction = importMain;
		PC = 0;

		// Overwriting the manual-call fields is safe: InvokeNativeCallback saved
		// the outer values before invoking the intrinsic that calls us, and
		// pushes them on _pendingCallStack when that intrinsic goes pending.
		_hasPendingManualCall = true;
		_pendingManualCallDepth = callStackTop;
		ManualCallResult = Value.Null;
	}

	// Call a MiniScript function value from inside an intrinsic, asynchronously.
	//
	// This is how an intrinsic that takes a callback (a sort key, a map/filter
	// helper, an event handler) calls it.  PushCall pushes a call to funcRef
	// with the given arguments, above the calling intrinsic's own frame; the
	// intrinsic then returns a not-done result, and once the callee returns, the
	// intrinsic is re-invoked (with that partial result) and finds the callee's
	// return value in ManualCallResult.  It may then push another call (once per
	// list element, say) or finish.  The callee runs as ordinary script code:
	// it may yield, wait, or import, and its instructions count against the
	// host's time slice.
	//
	// Unlike ManuallyPushCall, this takes any function value -- closures keep
	// their outer variables -- with arguments (missing ones take the callee's
	// defaults), and works whatever the calling intrinsic's own parameter
	// count.  If self is given, the callee runs as a method on it: self is
	// bound, and super is too.  When super is not given, it is found as a
	// dot-call would: the __isa of whichever map in self's __isa chain
	// (starting with self itself) holds funcRef.  If
	// funcRef is an intrinsic, it is simply called, and the calling intrinsic
	// re-invoked at once with its result.
	//
	// Push only one call per invocation, and always return not-done after
	// pushing.  Returns true if the call is under way (or already done); false
	// if it could not be made, in which case a runtime error has been raised.
	// Calls made inside RunFunction cannot be resumed, so there a pushed call
	// becomes a runtime error when the intrinsic returns not-done.
	public Boolean PushCall(Value funcRef, List<Value> args) {
		return PushCallWithContext(funcRef, args, Value.Null, Value.Null, true);
	}

	public Boolean PushCall(Value funcRef, List<Value> args, Value selfVal) {
		return PushCallWithContext(funcRef, args, selfVal, Value.Null, true);
	}

	public Boolean PushCall(Value funcRef, List<Value> args, Value selfVal, Value superVal) {
		return PushCallWithContext(funcRef, args, selfVal, superVal, true);
	}

	// Like PushCall, but call the method `methodName` of obj, found exactly as a
	// dot-call (obj.methodName(args)) finds it: up obj's __isa chain, or in the
	// type map for a list, string, number, or plain map.  self and super are
	// bound accordingly.  If the member is not a function, it is not called;
	// its value is the result, as in script.
	public Boolean PushMethodCall(Value obj, String methodName, List<Value> args) {
		if (!CanPushCall()) return false;
		Value found;
		Value superVal;
		Int32 kind = LookupMember(obj, Value.make_string(methodName), out found, out superVal);
		if (kind == MemberMissing) return false;	// (error already raised)
		if (!found.IsFuncRef()) {
			ManualCallResult = found;
			_pushedCallDone = true;
			return true;
		}
		if (kind == MemberMethod) return PushCallWithContext(found, args, obj, superVal, false);
		return PushCallWithContext(found, args, Value.Null, Value.Null, false);
	}

	// Find the super that a dot-call on obj would bind for the method funcRef:
	// the __isa of the map, in obj's __isa chain (starting with obj itself),
	// that holds funcRef.  Funcrefs are compared by identity, which is right
	// for one fetched from the object or its class.  If funcRef is not found
	// there, treat it as a method on obj itself, and return obj.__isa.
	private Value SuperForMethod(Value obj, Value funcRef) {
		Value current = obj;
		// CPP: Value iterVal;
		for (Int32 depth = 0; depth < 256 && current.IsMap(); depth++) {
			MapIterator iter = current.Iterator();
			while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, nullptr, &iterVal)) {
				if (iter.Val.RefEquals(funcRef)) return current.MapGet(Value.magicIsA); // CPP: if (iterVal.RefEquals(funcRef)) return current.MapGet(Value::magicIsA);
			}
			current = current.MapGet(Value.magicIsA);
		}
		return obj.MapGet(Value.magicIsA);
	}

	// Check that PushCall is being called where it can work: from inside an
	// intrinsic, and not a second time in the same invocation.
	private Boolean CanPushCall() {
		if (_nativeFrameTop == 0) {
			RaiseRuntimeError("PushCall: must be called from inside an intrinsic");
			return false;
		}
		if (callStackTop != _nativeCallStackTop || _pushedCallDone) {
			RaiseRuntimeError("PushCall: only one call may be pushed per invocation of an intrinsic");
			return false;
		}
		return true;
	}

	// The body of PushCall/PushMethodCall.  defaultSuper says whether a null
	// superVal (with a self) should be found by SuperForMethod; PushMethodCall
	// passes false, since its lookup has already found the right super (which
	// may be null, e.g. for a method from a type map).
	private Boolean PushCallWithContext(Value funcRef, List<Value> args, Value selfVal, Value superVal, Boolean defaultSuper) {
		if (!CanPushCall()) return false;
		if (!funcRef.IsFuncRef()) {
			RaiseRuntimeError("PushCall: value is not a function reference");
			return false;
		}
		FuncDef callee = funcRef.FunctionDef();
		if (callee == null) {
			RaiseRuntimeError("PushCall: invalid function reference");
			return false;
		}
		Boolean hasSelf = !selfVal.IsNull();
		Value superArg = superVal;
		if (hasSelf && defaultSuper && superArg.IsNull()) superArg = SuperForMethod(selfVal, funcRef);
		Int32 argCount = (args == null) ? 0 : args.Count;
		Int32 paramCount = callee.ParamNames.Count;
		// As in a dot-call, self is passed as the first argument to a callee
		// whose first parameter is named "self".
		Int32 selfParam = (hasSelf && paramCount > 0 && callee.ParamNames[0] == Value.selfString) ? 1 : 0;

		// An intrinsic callee has no bytecode to push; just call it, and have
		// InvokeNativeCallback re-invoke our caller at once with the result.
		if (callee.NativeCallback != null) {
			List<Value> callArgs = new List<Value>();
			if (selfParam > 0) callArgs.Add(selfVal);
			for (Int32 i = 0; i < argCount; i++) callArgs.Add(args[i]);
			Value result = RunFunction(funcRef, callArgs);
			if (!IsRunning) return false;	// (it raised an error)
			ManualCallResult = result;
			_pushedCallDone = true;
			return true;
		}

		if (argCount + selfParam > paramCount) {
			RaiseRuntimeError(StringUtils.Format(
				"PushCall: too many arguments: got {0}, expected {1}", argCount + selfParam, paramCount));
			return false;
		}
		if (callStackTop >= callStack.Count && !GrowCallStack()) return false;
		// The callee's frame goes just above the calling intrinsic's frame, so
		// the intrinsic's arguments are intact when it is re-invoked.
		Int32 calleeBase = _nativeFrameTop;
		if (!EnsureFrame(calleeBase, callee.MaxRegs)) return false;

		// Set up the callee frame, as CALL does (ProcessArguments, SetupCallFrame,
		// then the self/super registers).
		for (Int32 i = 0; i < argCount; i++) {
			stack[calleeBase + 1 + selfParam + i] = args[i];
			names[calleeBase + 1 + selfParam + i] = callee.ParamNames[selfParam + i];
		}
		SetupCallFrame(argCount, selfParam, calleeBase, callee);
		if (selfParam > 0) {
			stack[calleeBase + 1] = selfVal;
			names[calleeBase + 1] = Value.selfString;
		}
		if (hasSelf && callee.SelfReg >= 0) {
			stack[calleeBase + callee.SelfReg] = selfVal;
			names[calleeBase + callee.SelfReg] = Value.selfString;
		}
		if (hasSelf && callee.SuperReg >= 0) {
			stack[calleeBase + callee.SuperReg] = superArg;
			names[calleeBase + callee.SuperReg] = Value.superString;
		}

		// Push a frame that returns to the intrinsic's caller (where execution
		// stands now) and writes no register; the result goes to
		// ManualCallResult instead, via the manual-call sentinel, which also
		// stops RunInner on return so that Run re-invokes the intrinsic.
		callStack[callStackTop] = new CallInfo(PC, BaseIndex, CurrentFunction, -1, funcRef.OuterVars());
		callStackTop++;
		BaseIndex = calleeBase;
		CurrentFunction = callee;
		PC = 0;
		_hasPendingManualCall = true;
		_pendingManualCallDepth = callStackTop;
		ManualCallResult = Value.Null;
		return true;
	}

	// Set a variable by name in the current frame's locals VarMap.
	// Matches the runtime behavior of user code "locals[varName] = value":
	// if varName is already a named register, the value lands there directly;
	// otherwise a plain map entry is created and LookupVariable will find it.
	// At the top level there is no special case: the current frame's locals map
	// simply IS the globals map (see GetCurrentLocalVarMap).
	public void SetVar(String varName, Value value) {
		Value targetMap = GetCurrentLocalVarMap(BaseIndex, CurrentFunction.MaxRegs);
		targetMap.MapSet(varName, value);
	}

	// Synchronously invoke a MiniScript function value with the given arguments,
	// running the VM re-entrantly to completion of that call, and return its
	// result.  This is safe to call from inside a native intrinsic or C callback
	// (e.g. raylib's file-I/O and trace-log hooks), where the host must call back
	// into MiniScript and obtain a result *immediately* -- unlike the import
	// intrinsic, which can defer via a not-done IntrinsicResult, a C callback is
	// stuck mid-operation and cannot unwind.  So instead of deferring, we push a
	// frame for the callee (above the active native frame so we don't clobber the
	// calling intrinsic's registers) and drive RunInner ourselves until that
	// frame returns, then restore the interrupted outer execution state.
	//
	// The run-to-completion stop condition reuses the same manual-call sentinel
	// the import path uses: RETURN halts RunInner as soon as callStackTop falls
	// back to our pushed frame's caller depth.  Arguments are bound positionally;
	// extra args raise an error, missing args take the callee's parameter
	// defaults.  Returns the callee's result, or Value.Null on error (with the
	// error surfaced on the outer run so RunUntilDone reports it).
	//
	// An *intrinsic* funcref (@rnd, @abs, @str) is a function reference like any
	// other, and a host that takes a callback -- list.apply, Matrix.ofSize's
	// function form -- has no way to know it was handed one.  Such a callee has
	// no bytecode, so it takes the short path below: bind the arguments, invoke
	// the native callback, return what it gives back.
	public Value RunFunction(Value funcRef, List<Value> args) {
		if (!funcRef.IsFuncRef()) {
			RaiseRuntimeError("RunFunction: value is not a function reference");
			return Value.Null;
		}
		FuncDef callee = funcRef.FunctionDef();
		if (callee == null) {
			RaiseRuntimeError("RunFunction: invalid function reference");
			return Value.Null;
		}
		Int32 argCount = args.Count;
		Int32 paramCount = callee.ParamNames.Count;
		if (argCount > paramCount) {
			RaiseRuntimeError(StringUtils.Format(
				"RunFunction: too many arguments: got {0}, expected {1}", argCount, paramCount));
			return Value.Null;
		}

		// Choose a callee base above every currently-live register.  During a
		// native callback, _nativeFrameTop is the top of the calling intrinsic's
		// frame; between top-level Run batches it is 0, so we also consider the
		// current frame's top.  The max is safe in both situations.
		Int32 safeTop = BaseIndex + (CurrentFunction != null ? CurrentFunction.MaxRegs : 0);
		Int32 calleeBase = _nativeFrameTop > safeTop ? _nativeFrameTop : safeTop;
		if (!EnsureFrame(calleeBase, callee.MaxRegs)) return Value.Null;
		// (The push slot is at least 1, allowing for the phantom @main frame below.)
		Int32 pushSlot = callStackTop < 1 ? 1 : callStackTop;
		if (pushSlot >= callStack.Count && !GrowCallStack()) return Value.Null;

		// Set up the callee frame, writing each register exactly once (mirrors
		// ProcessArguments + SetupCallFrame).  r0 is the return register; the
		// parameters occupy r1..rParamCount (bound args first, then defaults for
		// any missing); registers beyond the parameters are cleared.
		stack[calleeBase] = Value.Null;
		names[calleeBase] = Value.Null;
		for (Int32 i = 0; i < argCount; i++) {
			stack[calleeBase + 1 + i] = args[i];
			names[calleeBase + 1 + i] = callee.ParamNames[i];
		}
		for (Int32 i = argCount; i < paramCount; i++) {
			stack[calleeBase + 1 + i] = callee.ParamDefaults[i];
			names[calleeBase + 1 + i] = callee.ParamNames[i];
		}
		for (Int32 i = paramCount + 1; i < callee.MaxRegs; i++) {
			stack[calleeBase + i] = Value.Null;
			names[calleeBase + i] = Value.Null;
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
		if (callee.NativeCallback != null) {
			ClearNames(calleeBase, callee.MaxRegs);	// (see InvokeNativeCallback)
			Value refused = RefusedErrorArg(callee, calleeBase);
			if (!refused.IsNull()) {
				if (!callee.AffectsState) return refused;
				RaiseUncaughtError(refused);
				return Value.Null;
			}
			Context context = new Context(
				this, // CPP: *this,
				stack,
				calleeBase,
				argCount,
				callee.ParamNames);
			// Record this intrinsic's frame, exactly as InvokeNativeCallback does,
			// so a RunFunction or PushCall made from within this callback in turn
			// lands above it.
			Int32 savedNativeTop = _nativeFrameTop;
			Int32 savedNativeCallStackTop = _nativeCallStackTop;
			_nativeFrameTop = calleeBase + callee.MaxRegs;
			_nativeCallStackTop = callStackTop;
			Int32 callStackTopBefore = callStackTop;
			Boolean outerHasManual = _hasPendingManualCall;
			Int32 outerManualDepth = _pendingManualCallDepth;
			Value outerManualResult = ManualCallResult;
			// CPP: CStrArena::Mark _cstrArenaMark = CStrArena::GetMark();
			yielding = false;
			_pushedCallDone = false;
			IntrinsicResult ir = callee.NativeCallback(context, IntrinsicResult.Null);
			while (!ir.done && _pushedCallDone) {	// (see InvokeNativeCallback)
				_pushedCallDone = false;
				ir = callee.NativeCallback(context, new IntrinsicResult(ir.result, false));
			}
			_pushedCallDone = false;
			// CPP: CStrArena::Reset(_cstrArenaMark);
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
				RaiseRuntimeError(StringUtils.Format(
					"{0} can't be used inside a synchronous callback (RunFunction), since it needs to wait",
					callee.Name));
				return Value.Null;
			}
			if (yielding) {
				yielding = savedYielding;
				RaiseRuntimeError("can't yield inside a synchronous callback (RunFunction)");
				return Value.Null;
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
		callStack[callStackTop] = new CallInfo(savedPC, savedBase, savedFunc, -1, funcRef.OuterVars());
		callStackTop++;
		Int32 runDepth = callStackTop;

		BaseIndex = calleeBase;
		CurrentFunction = callee;
		PC = 0;
		IsRunning = true;
		pendingSelf = Value.Null;
		pendingSuper = Value.Null;
		hasPendingContext = false;

		// Arm the manual-call sentinel so RETURN stops RunInner when THIS frame
		// returns (callStackTop == _pendingManualCallDepth - 1) instead of
		// continuing into the outer program.
		_hasPendingManualCall = true;
		_pendingManualCallDepth = runDepth;
		ManualCallResult = Value.Null;

		// Drive the VM until our pushed call completes.  Normally one RunInner is
		// enough (the sentinel exits the instant our frame returns); the loop is
		// belt-and-suspenders should RunInner exit early for any other reason.
		// The one early exit we must catch is a yield: RunInner stops at the
		// next instruction and would keep stopping there, so looping again would
		// hang.  An intrinsic going pending is caught in InvokeNativeCallback
		// (see _runFunctionDepth).
		VM previousVM = _activeVM;
		_activeVM = this;
		_runFunctionDepth++;
		yielding = false;
		while (_hasPendingManualCall && IsRunning) {
			RunInner(0, 0);
			if (_safePointYield) {
				// Stopped for a safe point, not a yield.  Collecting here isn't safe
				// (the calling intrinsic may hold Values the GC can't see), so leave
				// any collection to the outer Run; just check the memory limit.
				_safePointYield = false;
				yielding = false;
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
			IsRunning = false;
		} else {
			Error = savedError;
		}

		return result;
	}


	public void Reset(List<FuncDef> allFunctions) {
		Reset(allFunctions, null);
	}

	// Reset to run allFunctions in the given global namespace.  Pass null to keep
	// whatever namespace this VM already has (making one if it has none), which is
	// what a REPL wants: every line is a new @main over the same globals.  A host
	// chaining to a new program hands the outgoing interpreter's Globals to the
	// incoming VM, and the variables in it simply carry over -- there is nothing to
	// gather off registers and nothing to rebind, because globals were never in
	// registers to begin with.
	public void Reset(List<FuncDef> allFunctions, Globals globals) {
		if (globals != null) _globals = globals;
		if (_globals == null) _globals = Globals.Create();
		_globalsId = _globals.Id();

		// Locate @main.  All other functions are reachable from @main via its
		// constant pool (nested-function templates), so the VM keeps no
		// functions list — it just needs the entry point.
		FuncDef mainFunc = null;
		for (Int32 i = 0; i < allFunctions.Count; i++) {
			if (allFunctions[i].Name == "@main") mainFunc = allFunctions[i];
		}

		// Intrinsics: the host's set, or else the default (shared, and rebuilt
		// only when intrinsics are registered).
		if (!_intrinsicSetChosen) SetIntrinsicSet(IntrinsicSet.Default());

		// Basic validation
		if (mainFunc == null) {
			IOHelper.Print("ERROR: No @main function found in VM.Reset");
			return;
		}

		if (mainFunc.Code.Count == 0) {
			IOHelper.Print("Entry function has no code");
			return;
		}

		// Initialize execution state
		BaseIndex = 0;			  // entry executes at stack base
		PC = 0;				 // start at entry code
		CurrentFunction = mainFunc;
		IsRunning = true;
		callStackTop = 0;
		// Push @main's own execution-context frame at callStack[0], so that real
		// function calls start at callStack[1], callStack[2], etc. and depth 0 is
		// recognizable as top level.  ReturnFunc is set to @main by convention for
		// this slot (it has no caller to record).
		callStack[0] = new CallInfo(0, 0, mainFunc);
		callStackTop = 1;
		Error = Value.Null;
		ExitRequested = false;
		ExitCode = 0;
		CyclesExecuted = 0;
		MemoryUsed = 0;
		_internedBytes = 0;
		_memoryExceeded = false;
		_safePointYield = false;
		pendingSelf = Value.Null;
		pendingSuper = Value.Null;
		hasPendingContext = false;

		// Clear any pending intrinsic/manual-call state left over from an aborted run.
		_pendingCallback = null;
		_hasPendingManualCall = false;
		_pendingOwnsSavedState = false;
		_pendingCallStack.Clear();

		EnsureFrame(BaseIndex, CurrentFunction.MaxRegs);

		// Start the run timer (e.g. for the `time` intrinsic)
		_stopwatch.Restart(); // CPP: _startTime = std::chrono::steady_clock::now();
		/*** BEGIN CPP_ONLY ***
		#ifdef __APPLE__
		_startTicks = mach_absolute_time();
		#endif
		*** END CPP_ONLY ***/

		if (DebugMode) {
			IOHelper.Print(StringUtils.Format("VM Reset: Executing {0}", mainFunc.Name));
		}
	}

	public void Stop() {
		IsRunning = false;
	}

	// Stop the VM, recording that its code asked the host to exit and with what
	// result code.  This is what the `exit` intrinsic calls; see ExitRequested
	// above for why the state belongs to the VM rather than to the host.
	public void RequestExit(Int32 resultCode) {
		ExitRequested = true;
		ExitCode = resultCode;
		IsRunning = false;
	}

	// Forget a previous exit request, so a host that carries on after the
	// program exited (e.g. into a REPL, with -i) isn't told to exit again.
	public void ClearExitRequest() {
		ExitRequested = false;
		ExitCode = 0;
	}

	// Stop the VM with a runtime error described by a string message.
	// Creates an error Value and stores it in Error.  The stack trace is
	// attached later (see FinalizeErrorStackTrace), once VM state has been
	// saved and accurately reflects the failing instruction.
	public void RaiseRuntimeError(String message) {
		Error = ErrorTypes.RuntimeError(message);
		_errorStackPending = true;
		IsRunning = false;
	}

	// Same, formatting the message from a format string and one value, so that
	// callers (some of them inline, and compiled where StringUtils is not
	// visible) need not do it themselves.
	public void RaiseRuntimeError(String format, Value arg) {
		RaiseRuntimeError(StringUtils.Format(format, arg));
	}

	// Attach a stack trace to a pending runtime error.  Called from SaveState,
	// so that PC and CurrentFunction reflect the instruction that failed.
	private void FinalizeErrorStackTrace() {
		_errorStackPending = false;
		if (!Error.IsError()) return;
		Value stack = CurrentFunction ? BuildStackTrace() : Value.Null;
		Int32 idx = Error.ItemIndex();
		GCError ge = GCManager.Errors.Get(idx);
		GCManager.Errors.SetFields(idx, ge.Message, ge.Inner, stack, ge.Isa);
	}

	// Stop the VM with a pre-built error value (e.g. an uncaught user error).
	public void RaiseRuntimeError(Value error) {
		Error = error;
		IsRunning = false;
	}

	/*** BEGIN H_ONLY ***
	// Exact-match overload for bare string literals.  Value(const char*) is
	// implicit, so a call like RaiseRuntimeError("boom") could otherwise convert
	// the literal to EITHER String or Value (both overloads above) and be
	// ambiguous in C++.  An exact const char* match beats both user-defined
	// conversions, so this disambiguates without weakening Value's ctor.  It
	// simply forwards to the String (message) form.  (In C# there is no
	// ambiguity, since string IS String, so this overload is C++-only.)
	public: void RaiseRuntimeError(const char* message) { RaiseRuntimeError(String(message)); }
	*** END H_ONLY ***/

	// Return the current call stack as a Value (frozen list of strings), or
	// Value.Null if there is no active function.  Guarded wrapper around
	// BuildStackTrace used by the stack-trace hook and value_current_stack_trace.
	public Value CurrentStackTrace() {
		if (!CurrentFunction) return Value.Null;
		return BuildStackTrace();
	}

	// Build a complete runtime error *value* (runtime __isa + an accurate stack
	// trace) without stopping the VM.  This is the non-halting counterpart to
	// RaiseRuntimeError: core value operations (e.g. operator*) use it to return
	// an error as a value that propagates normally and only terminates the program
	// if the caller misuses it.  The stack trace is attached by ErrorTypes.RuntimeError
	// itself (via value_current_stack_trace), so this just delegates.
	public Value MakeRuntimeError(String message) {
		return ErrorTypes.RuntimeError(message);
	}

	// Called when user code silently ignored an error value and then tried
	// to use it in an operation that doesn't tolerate errors.
	// Returns IntrinsicResult.Null for convenience.
	public IntrinsicResult RaiseUncaughtError(Value error) {
		String msg = StringUtils.Format("Uncaught {0}", error.Message());
		RaiseRuntimeError(msg);
		return IntrinsicResult.Null;
	}

	// Print the current error to stdout (useful for debug/standalone use).
	// Returns false if there is no error.
	public bool ReportRuntimeError() {
		if (Error.IsNull()) return false;
		IOHelper.Print(ErrorTypes.DescribeError(Error));
		return true;
	}

	// Build and return the current call stack as a frozen list of strings,
	// innermost (most recent) frame first.  Each entry has the form
	// "{file} line {lineNum}".  PC is the saved program counter at the
	// point of the call (typically vm.PC - 1 at the call site).
	public Value BuildStackTrace() {
		Value result = Value.make_list(8);
		Int32 callSitePC = PC - 1;
		if (callSitePC < 0) callSitePC = 0;
		String curFile = CurrentFunction.FileName;
		if (curFile == "") curFile = "(current program)";
		result.Push(Value.make_string(StringUtils.Format("{0} line {1}", curFile, CurrentFunction.GetLineNumber(callSitePC))));
		// callStack[0] is @main's own frame (not a caller), so stop at i=1.
		for (Int32 i = CallStackDepth() - 1; i >= 1; i--) {
			CallInfo ci = GetCallStackFrame(i);
			FuncDef callerFunc = ci.ReturnFunc;
			Int32 callerPC = ci.ReturnPC - 1;
			if (callerPC < 0) callerPC = 0;
			String callerFile = callerFunc.FileName;
			if (callerFile == "") callerFile = "(current program)";
			result.Push(Value.make_string(StringUtils.Format("{0} line {1}", callerFile, callerFunc.GetLineNumber(callerPC))));
		}
		result.Freeze();
		return result;
	}

	// Collect every function reachable from @main, by walking constant pools
	// for funcref templates.  Used for disassembly and debug output.
	public List<FuncDef> GetFunctions() {
		List<FuncDef> result = new List<FuncDef>();
		CollectFunctions(CurrentFunction, result);
		return result;
	}

	private static void CollectFunctions(FuncDef func, List<FuncDef> outList) {
		if (func == null) return;
		for (Int32 i = 0; i < outList.Count; i++) {
			if (outList[i].Name == func.Name) return;  // already collected
		}
		outList.Add(func);
		List<Value> consts = func.Constants;
		for (Int32 i = 0; i < consts.Count; i++) {
			if (consts[i].IsFuncRef()) CollectFunctions(consts[i].FunctionDef(), outList);
		}
	}

	// Helper for argument processing (FUNCTION_CALLS.md steps 1-3):
	// Process ARG instructions, validate argument count, and set up parameter registers.
	// Returns the PC after the CALL instruction, or -1 on error.
	// Check whether pendingSelf should be injected as the first parameter.
	// Returns 1 if the callee's first param is named "self" and we have pending context, else 0.
	private Int32 SelfParamOffset(in FuncDef callee) {
		if (hasPendingContext && callee.ParamNames.Count > 0 && callee.ParamNames[0] == Value.selfString) {
			return 1;
		}
		return 0;
	}

	private Int32 ProcessArguments(Int32 argCount, Int32 selfParam, Int32 startPC, Int32 callerBase, Int32 calleeBase, in FuncDef callee, in List<UInt32> code) {
		Int32 paramCount = callee.ParamNames.Count;

		// Step 1: Validate argument count (selfParam accounts for the injected self)
		if (argCount + selfParam > paramCount) {
			RaiseRuntimeError(StringUtils.Format("Too many arguments: got {0}, expected {1}",
							  argCount + selfParam, paramCount));
			return -1;
		}

		// Step 2-3: Process ARG instructions, copying values to parameter registers
		// Note: Parameters start at r1 (r0 is reserved for return value)
		// selfParam offsets explicit args so they go after the injected self parameter
		Int32 currentPC = startPC;
		Value argValue = Value.Null;  // Declared outside loop for GC safety
		for (Int32 i = 0; i < argCount; i++) {
			UInt32 argInstruction = code[currentPC];
			Opcode argOp = (Opcode)BytecodeUtil.OP(argInstruction);

			argValue = Value.Null;
			if (argOp == Opcode.ARG_rA) {
				// Argument from register
				Byte srcReg = BytecodeUtil.Au(argInstruction);
				argValue = stack[callerBase + srcReg];
			} else if (argOp == Opcode.ARG_iABC) {
				// Argument immediate value
				Int32 immediate = BytecodeUtil.ABCs(argInstruction);
				argValue = new Value(immediate);
			} else {
				RaiseRuntimeError("Expected ARG opcode in ARGBLK");
				return -1;
			}

			// Copy argument value to callee's parameter register and assign name
			// Parameters start at r1, so offset by 1, plus selfParam
			stack[calleeBase + 1 + selfParam + i] = argValue;
			names[calleeBase + 1 + selfParam + i] = callee.ParamNames[selfParam + i];

			currentPC++;
		}

		return currentPC + 1; // Return PC after the CALL instruction
	}

	// Apply pending self/super context to a callee's frame, if any.
	// Called after SetupCallFrame to populate the callee's self/super registers.
	private void ApplyPendingContext(Int32 calleeBase, in FuncDef callee) {
		if (!hasPendingContext) return;
		if (callee.SelfReg >= 0) {
			stack[calleeBase + callee.SelfReg] = pendingSelf;
			names[calleeBase + callee.SelfReg] = Value.selfString;
		}
		if (callee.SuperReg >= 0) {
			stack[calleeBase + callee.SuperReg] = pendingSuper;
			names[calleeBase + callee.SuperReg] = Value.superString;
		}
		pendingSelf = Value.Null;
		pendingSuper = Value.Null;
		hasPendingContext = false;
	}

	// Helper for call setup (FUNCTION_CALLS.md steps 4-6):
	// Initialize remaining parameters with defaults and clear callee's registers.
	// Note: Parameters start at r1 (r0 is reserved for return value)
	// selfParam is 1 if pendingSelf was injected as the first arg, else 0.
	private void SetupCallFrame(Int32 argCount, Int32 selfParam, Int32 calleeBase, in FuncDef callee) {
		Int32 paramCount = callee.ParamNames.Count;

		// Step 4: Set up remaining parameters with default values
		// Parameters start at r1, so offset by 1
		for (Int32 i = argCount + selfParam; i < paramCount; i++) {
			stack[calleeBase + 1 + i] = callee.ParamDefaults[i];
			names[calleeBase + 1 + i] = callee.ParamNames[i];
		}

		// Step 5: Clear remaining registers (r0, and any beyond parameters)
		stack[calleeBase] = Value.Null;
		names[calleeBase] = Value.Null;
		for (Int32 i = paramCount + 1; i < callee.MaxRegs; i++) {
			stack[calleeBase + i] = Value.Null;
			names[calleeBase + i] = Value.Null;
		}

		// Step 6 is handled by the caller (pushing CallInfo, switching frame, etc.)
	}

	// Auto-invoke a zero-arg funcref (used by LOADC and CALLIFREF).
	// Resolves the funcref, then either:
	//   - Native callback (done):    stores result, returns -1.
	//   - Native callback (pending): stores pending state, returns -2.
	//   - User function: pushes CallInfo and sets up callee frame, returns 0
	//     and sets calleeOut to the callee FuncDef.  Caller must switch its
	//     local execution state (pc, baseIndex, curFunc, etc.).
	// On error, calls RaiseRuntimeError and returns -1.
	private Int32 AutoInvokeFuncRef(Value funcRefVal, Int32 resultReg, Int32 returnPC, Int32 baseIndex, FuncDef currentFunc, ref FuncDef calleeOut) {
		FuncDef callee = funcRefVal.FunctionDef();
		if (callee == null) {
			RaiseRuntimeError("Auto-invoke: Invalid function reference");
			return -1;
		}

		Value outerVars = funcRefVal.OuterVars();

		Int32 calleeBase = baseIndex + currentFunc.MaxRegs;

		Int32 selfParam = SelfParamOffset(callee);

		// Bounds-check the callee frame BEFORE writing into it (covers both the
		// native and user-function paths below).
		if (!EnsureFrame(calleeBase, callee.MaxRegs)) return -1;

		// Native intrinsic: invoke callback directly, no frame push
		if (callee.NativeCallback != null) {
			SetupCallFrame(0, selfParam, calleeBase, callee);
			if (selfParam > 0) {
				stack[calleeBase + 1] = pendingSelf;
				names[calleeBase + 1] = Value.selfString;
			}
			// Always consume the pending context, even if this intrinsic takes no
			// self; otherwise it leaks into the next self-taking call.
			ApplyPendingContext(calleeBase, callee);
			SaveState(returnPC, baseIndex, currentFunc);
			if (InvokeNativeCallback(callee.NativeCallback, callee, calleeBase, selfParam, IntrinsicResult.Null, baseIndex + resultReg)) {
				return -1;  // done
			}
			return -2;  // pending
		}

		// User function: push CallInfo and set up callee frame
		if (callStackTop >= callStack.Count && !GrowCallStack()) return -1;
		callStack[callStackTop] = new CallInfo(returnPC, baseIndex, currentFunc, resultReg, outerVars);
		callStackTop++;

		if (selfParam > 0) {
			stack[calleeBase + 1] = pendingSelf;
			names[calleeBase + 1] = Value.selfString;
		}
		SetupCallFrame(0, selfParam, calleeBase, callee);
		ApplyPendingContext(calleeBase, callee);
		calleeOut = callee;
		return 0;
	}

	// An intrinsic never swallows an error silently.  Unless a parameter is
	// declared to accept one (Intrinsic.AddParam), an error passed to it means
	// the intrinsic does not run at all: the call evaluates to that error, or
	// terminates if the intrinsic affects state.  This returns the first such
	// error among the arguments in place at calleeBase, or null if there is none.
	private Value RefusedErrorArg(in FuncDef callee, Int32 calleeBase) {
		Int32 count = callee.ParamNames.Count;
		for (Int32 i = 0; i < count; i++) {
			Value arg = stack[calleeBase + 1 + i];
			if (!arg.IsError()) continue;
			if (i < 32 && (callee.AcceptsErrorMask & (1u << i)) != 0) continue;
			return arg;
		}
		return Value.Null;
	}

	// Erase the register names over count registers starting at baseIndex.
	private void ClearNames(Int32 baseIndex, Int32 count) {
		for (Int32 i = 0; i < count; i++) names[baseIndex + i] = Value.Null;
	}

	// Undo a manual call that a native callback pushed (ManuallyPushCall or
	// PushCall), if it pushed one, restoring the caller's execution state; and
	// restore the manual-call fields the push overwrote -- which, inside
	// RunFunction, include its own sentinel.  Used when the call must not go
	// ahead after all (see InvokeNativeCallback).
	private void UndoManualPush(Int32 callStackTopBefore, Boolean outerHasManual, Int32 outerManualDepth, Value outerManualResult) {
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

	// Invoke a native callback and handle the result.  If done, writes the
	// result to stack[absoluteResultIndex] and returns true.  If not done,
	// stores the pending state for re-invocation and returns false.
	private bool InvokeNativeCallback(in NativeCallbackDelegate callback, in FuncDef callee, Int32 calleeBase, Int32 argCount, in IntrinsicResult partialResult, Int32 absoluteResultIndex) {
		if (partialResult.done) {
			// A first call, not a continuation.  Erase the register names that
			// argument setup gave the intrinsic's frame: an intrinsic pushes no
			// call frame, so its registers commonly lie within the calling
			// script frame, whose locals VarMap scans names[] over that whole
			// frame -- and would pick these up as variables (`print locals`
			// showing a `delimiter` left by an earlier print).  Nothing needs
			// them: Context reads arguments by position, and GetVar by the
			// intrinsic's declared parameter names.
			ClearNames(calleeBase, callee.MaxRegs);
			// Refuse any unwanted error argument.
			Value refused = RefusedErrorArg(callee, calleeBase);
			if (!refused.IsNull()) {
				stack[absoluteResultIndex] = callee.AffectsState ? Value.Null : refused;
				if (callee.AffectsState) RaiseUncaughtError(refused);
				return true;
			}
		}
		Context context = new Context(
			this, // CPP: *this,
			stack,
			calleeBase,
			argCount,
			callee.ParamNames);
		// Record this intrinsic's frame so a re-entrant RunFunction or PushCall
		// made from within the callback lands above it.  Save/restore for nested
		// callbacks.
		Int32 savedNativeTop = _nativeFrameTop;
		Int32 savedNativeCallStackTop = _nativeCallStackTop;
		_nativeFrameTop = calleeBase + callee.MaxRegs;
		_nativeCallStackTop = callStackTop;
		// Bracket the callback with a CStrArena mark/reset so any Value::c_str()
		// the intrinsic makes is freed when it returns (C++ only; see cstr_arena.h).
		// CPP: CStrArena::Mark _cstrArenaMark = CStrArena::GetMark();
		// On a first call, save the outer pending state's manual-call fields,
		// which the callback may overwrite via ManuallyPushCall.  (The other
		// _pending* fields are not touched until after the callback returns.)
		Boolean firstCall = partialResult.done;
		Boolean outerOwnsSavedState = _pendingOwnsSavedState;
		Boolean outerHasManual = _hasPendingManualCall;
		Int32 outerManualDepth = _pendingManualCallDepth;
		Value outerManualResult = ManualCallResult;
		Int32 callStackTopBefore = callStackTop;
		_pushedCallDone = false;
		IntrinsicResult ir = callback(context, partialResult);
		// If the callback's PushCall finished on the spot (a native callee, whose
		// result is already in ManualCallResult), there is nothing to wait for:
		// re-invoke it right away, as Run would have done later.
		while (!ir.done && _pushedCallDone) {
			_pushedCallDone = false;
			stack[absoluteResultIndex] = ir.result;	// (keep it where the GC can see it)
			ir = callback(context, new IntrinsicResult(ir.result, false));
		}
		_pushedCallDone = false;
		// CPP: CStrArena::Reset(_cstrArenaMark);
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
				stack[absoluteResultIndex] = Value.Null;
				if (IsRunning) RaiseRuntimeError(StringUtils.Format(
					"{0} pushed a call (PushCall) but then returned a done result", callee.Name));
			}
			return true;
		}
		if (_runFunctionDepth > 0) {
			// Inside RunFunction, nothing will ever resume this continuation (see
			// _runFunctionDepth).  Undo any manual call the callback pushed (e.g.
			// import's module frame, or a PushCall), record no pending state, and
			// stop with an error.  Returning true sends the caller down its
			// ordinary completed-call path, which then sees the VM is no longer
			// running.
			UndoManualPush(callStackTopBefore, outerHasManual, outerManualDepth, outerManualResult);
			stack[absoluteResultIndex] = Value.Null;
			RaiseRuntimeError(StringUtils.Format(
				"{0} can't be used inside a synchronous callback (RunFunction), since it needs to wait",
				callee.Name));
			return true;
		}
		if (firstCall) {
			// A first call going pending: push the outer pending state, so that
			// completing this continuation restores it (see Run).
			_pendingCallStack.Add(new PendingCallState(
				_pendingCallback, _pendingCallee, _pendingCalleeBase, _pendingArgCount,
				_pendingResultIndex, outerOwnsSavedState,
				outerHasManual, outerManualDepth, outerManualResult));
			_pendingOwnsSavedState = true;
			// If the callback did not push a manual call of its own (e.g. `wait`)
			// but the outer state is an import whose module is running inline,
			// this call is nested inside that module: stop treating the module as
			// runnable until this call completes.  (With no outer callback, a set
			// _hasPendingManualCall is RunFunction's sentinel; leave it alone.)
			if (callStackTop == callStackTopBefore && _pendingCallback != null) {
				_hasPendingManualCall = false;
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
		return false;
	}

	public Value Execute(FuncDef entry) {
		return Execute(entry, 0);
	}

	public Value Execute(FuncDef entry, UInt32 maxCycles) {
		// Legacy method - convert to Reset + Run pattern
		List<FuncDef> singleFunc = new List<FuncDef>();
		singleFunc.Add(entry);
		Reset(singleFunc);
		return Run(maxCycles);
	}

	// Run the program for at most maxCycles instructions (0: no limit) and, if
	// maxSeconds > 0, for at most about that much time.  It also stops early at a
	// yield, an intrinsic that goes pending, an error, or the end of the program;
	// CyclesExecuted says how many instructions it ran.
	//
	// The time limit counts everything this Run does, including time spent in
	// intrinsics, so a slice of expensive built-in calls (sort, split, a slow
	// host intrinsic) ends on time just like a slice of plain instructions.  The
	// clock is read after each intrinsic call and every TimeCheckInterval
	// instructions; the run stops at the next instruction boundary, so it can
	// overrun by up to one intrinsic call (which can't be interrupted) or one
	// interval of plain instructions.  Without a time limit, Run reads no clock.
	// Unlike maxCycles, a time limit makes where a slice ends nondeterministic.
	public Value Run(UInt32 maxCycles=0, double maxSeconds=0) {
		if (!IsRunning || !CurrentFunction) {
			return Value.Null;
		}
		// (The deadline starts now, so it covers a pending continuation below.)
		double deadline = 0;
		if (maxSeconds > 0) deadline = ElapsedTime() + maxSeconds;

		// Set thread-local active VM (save/restore for nested calls)
		VM previousVM = _activeVM;
		_activeVM = this;

		// A collection since our last run may have found us over our memory limit.
		if (_memoryExceeded) {
			RaiseOutOfMemory();
			_activeVM = previousVM;
			return Value.Null;
		}
		Int64 prevHeadroom = GCManager.SetRunHeadroom(MemoryHeadroom());
		Int64 startCycles = CyclesExecuted;

		// If we have a pending intrinsic continuation, handle it.
		if (_pendingCallback != null) {
			if (_hasPendingManualCall) {
				// A manually-pushed call (e.g. from the import intrinsic) is still
				// running.  Fall through to RunInner so the module code can execute.
			} else {
				// Normal case: re-invoke the pending intrinsic callback.
				IntrinsicResult partialResult = new IntrinsicResult(stack[_pendingResultIndex], false);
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
						GCManager.SetRunHeadroom(prevHeadroom);
						_activeVM = previousVM;
						return Value.Null;
					}
				} else {
					// The continuation completed.  Restore the outer pending state we
					// saved when its first call went pending, so that if this call was
					// nested inside an import, the outer import resumes (its module
					// keeps running, then its own continuation fires).  Otherwise
					// (nothing was saved), just clear.
					if (_pendingOwnsSavedState && _pendingCallStack.Count > 0) {
						PendingCallState saved = _pendingCallStack[_pendingCallStack.Count - 1];
						_pendingCallStack.RemoveAt(_pendingCallStack.Count - 1);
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
						_pendingCallback = null;
						_pendingOwnsSavedState = false;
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
		while (_safePointYield || _memoryExceeded || (GCManager.CollectRequested() && previousVM == null)) {
			Boolean resume = _safePointYield;
			if (_safePointYield) {
				_safePointYield = false;
				yielding = false;
			}
			if (GCManager.CollectRequested() && previousVM == null) {
				GCManager.CollectGarbage();
				GCManager.SetRunHeadroom(MemoryHeadroom());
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

		GCManager.SetRunHeadroom(prevHeadroom);
		_activeVM = previousVM;
		return runResult;
	}

	// How many instructions a time-limited run executes between clock reads
	// (besides the read after each intrinsic call).  At a few ns per instruction
	// this is a few tens of microseconds, making the clock read's cost negligible.
	private const UInt32 TimeCheckInterval = 4096;

	// deadline: the ElapsedTime() at which to stop, or 0 for no time limit.
	private Value RunInner(UInt32 maxCycles, double deadline) {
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
		FuncDef curFunc = null; // CPP: FuncDefStorage* curFuncRaw = nullptr;
		Int32 codeCount = 0;
		List<UInt32> curCode = null; // CPP: UInt32* curCode = nullptr;
		List<Value> curConstants = null; // CPP: Value* curConstants = nullptr;
		Span<Value> localStack = default; // CPP: Value* localStack = nullptr;
		
		SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
		// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);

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

/*** BEGIN CPP_ONLY ***
#if VM_USE_COMPUTED_GOTO
		static void* const vm_labels[(int)Opcode::OP__COUNT] = { VM_OPCODES(VM_LABEL_LIST) };
		if (DebugMode) IOHelper::Print("(Running with computed-goto dispatch)");
#else
		if (DebugMode) IOHelper::Print("(Running with switch-based dispatch)");
#endif
*** END CPP_ONLY ***/

		while (IsRunning) {
			// CPP: VM_DISPATCH_TOP();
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
				return Value.Null;
			}
			if (cyclesLeft == 0) {
				CyclesExecuted += cycleBudget;   // (the whole chunk ran: cyclesLeft is 0)
				if (cyclesBeyond == 0 || ElapsedTime() >= deadline) {
					SaveState(pc, baseIndex, currentFunc);
					return Value.Null;
				}
				// Time remains: start the next chunk.
				cyclesLeft = cyclesBeyond < TimeCheckInterval ? cyclesBeyond : TimeCheckInterval;
				cyclesBeyond -= cyclesLeft;
				cycleBudget = cyclesLeft;
			}
			cyclesLeft--;

			if (pc >= codeCount) {
				IsRunning = false;
				SaveState(pc, baseIndex, currentFunc);
				// (Not an instruction: give back the cycle we just took for it.)
				CyclesExecuted += cycleBudget - cyclesLeft - 1;
				return Value.Null;
			}

			UInt32 instruction = curCode[pc++];

			// Keep the PC field current (one store per instruction) so that any
			// code which builds a stack trace mid-instruction -- e.g. operator*
			// calling MakeRuntimeError -- sees an accurate location.  pc is already
			// post-incremented here, matching BuildStackTrace's `PC - 1` convention.
			// CurrentFunction and BaseIndex are kept current in SwitchFrame.
			PC = pc;

			if (DebugMode) {
				IOHelper.Print(StringUtils.Format("{0} {1}: {2}     r0:{3}, r1:{4}, r2:{5}",
					curFunc.Name, // CPP: curFuncRaw->Name,
					StringUtils.ZeroPad(pc-1, 4),
					Disassembler.ToString(instruction),
					localStack[0], localStack[1], localStack[2]));
			}

			Opcode opcode = (Opcode)BytecodeUtil.OP(instruction);
			
			switch (opcode) { // CPP: VM_DISPATCH_BEGIN();
			
				case Opcode.NOOP: {
					// No operation
					break;
				}

				case Opcode.LOAD_rA_rB: {
					// R[A] = R[B] (equivalent to MOVE)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					localStack[a] = localStack[b];
					break;
				}

				case Opcode.LOAD_rA_iBC: {
					// R[A] = BC (signed 16-bit immediate as integer)
					Byte a = BytecodeUtil.Au(instruction);
					short bc = BytecodeUtil.BCs(instruction);
					localStack[a] = new Value(bc);
					break;
				}

				case Opcode.LOAD_rA_kBC: {
					// R[A] = constants[BC]
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);
					localStack[a] = curConstants[constIdx];
					break;
				}

				case Opcode.LOADNULL_rA: {
					// R[A] = null
					Byte a = BytecodeUtil.Au(instruction);
					localStack[a] = Value.Null;
					break;
				}

				case Opcode.LOADV_rA_rB_kC: {
					// R[A] = R[B], but verify that register B has name matching constants[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

					// Check if the source register has the expected name
					valC = curConstants[c];  // expected name
					valB = names[baseIndex + b];  // actual name
					if (valC.RefEquals(valB)) {
						localStack[a] = localStack[b];
					} else {
						// Variable not found in current scope, look in outer context
						localStack[a] = LookupVariable(valC);
					}
					break;
				}

				case Opcode.LOADC_rA_rB_kC: {
					// R[A] = R[B], but verify that register B has name matching constants[C]
					// and call the function if the value is a function reference
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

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
						FuncDef autoCallee = null;
						Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, ref autoCallee);
						// (The callee may have grown the stack -- e.g. a native callback
						// that ran script via RunFunction -- so re-derive localStack.)
						RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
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
								SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
								// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
							} else {
								cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
								cyclesLeft = 0;
								cyclesBeyond = 0;
							}
						} else if (status == 0) {
							// Frame was pushed — switch to callee
							baseIndex += curFunc.MaxRegs; // CPP: baseIndex += curFuncRaw->MaxRegs;
							pc = 0;
							currentFunc = autoCallee;
							SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
							// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						}
					}
					break;
				}

				case Opcode.LOADV_rA_rB_rC: {
					// R[A] = R[B], but verify that register B has name matching R[C].
					// Same as LOADV_rA_rB_kC, except the expected name comes from a
					// register instead of the constant pool.  The code generator uses
					// this form when the name's constant index exceeds 255 (which the
					// 8-bit C field of the kC form cannot hold); a preceding
					// LOAD_rA_kBC, whose constant index is 16-bit, puts the name in
					// R[C].
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

					// Check if the source register has the expected name
					valC = localStack[c];  // expected name
					valB = names[baseIndex + b];  // actual name
					if (valC.RefEquals(valB)) {
						localStack[a] = localStack[b];
					} else {
						// Variable not found in current scope, look in outer context
						localStack[a] = LookupVariable(valC);
					}
					break;
				}

				case Opcode.LOADC_rA_rB_rC: {
					// R[A] = R[B], but verify that register B has name matching R[C],
					// and call the function if the value is a function reference.
					// Register-name counterpart of LOADC_rA_rB_kC; see LOADV_rA_rB_rC.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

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
						FuncDef autoCallee = null;
						Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, ref autoCallee);
						// (The callee may have grown the stack -- e.g. a native callback
						// that ran script via RunFunction -- so re-derive localStack.)
						RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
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
								SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
								// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
							} else {
								cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
								cyclesLeft = 0;
								cyclesBeyond = 0;
							}
						} else if (status == 0) {
							// Frame was pushed — switch to callee
							baseIndex += curFunc.MaxRegs; // CPP: baseIndex += curFuncRaw->MaxRegs;
							pc = 0;
							currentFunc = autoCallee;
							SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
							// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						}
					}
					break;
				}

				case Opcode.FUNCREF_iA_iBC: {
					// R[A] := a closure: the FuncDef from the template funcref at
					// constants[BC], bound with our locals as the closure context.
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);
					FuncDef func = curConstants[constIdx].FunctionDef();

					// Create function reference with our locals as the closure context
					val = GetCurrentLocalVarMap(baseIndex, curFunc.MaxRegs); // CPP: val = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
					localStack[a] = Value.make_funcref(func, val);
					break;
				}

				case Opcode.ASSIGN_rA_rB_kC: {
					// R[A] = R[B] and names[baseIndex + A] = constants[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b];
					valC = curConstants[c];
					names[baseIndex + a] = valC;
					break;
				}

				case Opcode.NAME_rA_kBC: {
					// names[baseIndex + A] = constants[BC] (without changing R[A])
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);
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
					break;
				}

				case Opcode.CHKNAME_rA_kBC: {
					// Require that register A currently holds the variable named by
					// constants[BC], and raise Undefined Local Identifier if it does
					// not.  Emitted ahead of a read whose only legitimate meaning is
					// the local this function assigns unqualified -- see the
					// sibling-branch case in CodeGenerator.VisitIdentifier.  The point
					// is to *not* fall back the way LOADC does: reaching past the
					// unassigned local to a nonlocal of the same name is exactly what
					// the compile-time check forbids where it can see the answer.
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);
					valC = curConstants[constIdx];
					if (!valC.RefEquals(names[baseIndex + a])) {
						// The register is not it, but `locals.x = ...` makes a local
						// without binding one, so the frame's map is the other place a
						// local can be.  The load that follows reaches it the same way
						// LOADC's fallback does; all we ask here is that it exists.
						Boolean chkFound = false;
						CallInfo chkFrame = callStack[callStackTop - 1];
						if (!chkFrame.LocalVarMap.IsNull()) {
							Value chkValue;
							chkFound = chkFrame.LocalVarMap.TryGet(valC, out chkValue);
						}
						if (!chkFound) {
							RaiseRuntimeError("Undefined Local Identifier: '{0}' is not yet assigned in this scope", valC);
						}
					}
					break;
				}

				case Opcode.ADD_rA_rB_rC: {
					// R[A] = R[B] + R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b].Add(localStack[c]);
					break;
				}

				case Opcode.SUB_rA_rB_rC: {
					// R[A] = R[B] - R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b] - localStack[c];
					break;
				}

				case Opcode.MUL_rA_rB_rC: {
					// R[A] = R[B] * R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b] * localStack[c];
					break;
				}

				case Opcode.DIV_rA_rB_rC: {
					// R[A] = R[B] * R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b] / localStack[c];
					break;
				}

				case Opcode.MOD_rA_rB_rC: {
					// R[A] = R[B] % R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b] % localStack[c];
					break;
				}

				case Opcode.POW_rA_rB_rC: {
					// R[A] = R[B] ^ R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b].Pow(localStack[c]);
					break;
				}

				case Opcode.AND_rA_rB_rC: {
					// R[A] = R[B] and R[C] (fuzzy logic: AbsClamp01(a * b))
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b].And(localStack[c]);
					break;
				}

				case Opcode.OR_rA_rB_rC: {
					// R[A] = R[B] or R[C] (fuzzy logic: AbsClamp01(a + b - a*b))
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = localStack[b].Or(localStack[c]);
					break;
				}

				case Opcode.NOT_rA_rB: {
					// R[A] = not R[B] (fuzzy logic: 1 - AbsClamp01(b))
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					localStack[a] = !localStack[b];
					break;
				}

				case Opcode.LIST_rA_iBC: {
					// R[A] = make_list(BC)
					Byte a = BytecodeUtil.Au(instruction);
					Int16 capacity = BytecodeUtil.BCs(instruction);
					localStack[a] = Value.make_list(capacity);
					break;
				}

				case Opcode.MAP_rA_iBC: {
					// R[A] = make_map(BC)
					Byte a = BytecodeUtil.Au(instruction);
					Int16 capacity = BytecodeUtil.BCs(instruction);
					localStack[a] = Value.make_map(capacity);
					break;
				}

				case Opcode.PUSH_rA_rB: {
					// R[A].Push(R[B])
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					localStack[a].Push(localStack[b]);
					break;
				}

				case Opcode.INDEX_rA_rB_rC: {
					// R[A] = @R[B].R[C]: dot access without auto-invoke.  Same lookup as
					// METHFIND, but leaves no pending self/super behind, since no call
					// follows to consume them.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					LookupMember(localStack[b], localStack[c], out val, out valD);
					localStack[a] = val;
					break;
				}

				case Opcode.IDXSET_rA_rB_rC: {
					// R[A][R[B]] = R[C] (supports both lists and maps)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					valA = localStack[a];  // container
					valB = localStack[b];  // index
					valC = localStack[c];  // value

					if (valA.IsError()) {
						RaiseRuntimeError("Cannot assign into an error value");
						break;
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
							break;
						}
						// Storing __isa rewires the chain a setter is looked up
						// along, which can change the answer SETRFIND caches.
						// (Storing a setter key can too; MapSet notes that one,
						// so that a native store declares itself the same way.)
						if (valB.IsIsaKey()) GCManager.NoteSetterChange();
						valA.MapSet(valB, valC);
					} else {
						RaiseRuntimeError("Can't set indexed value in {0}", valA);
					}
					break;
				}

				case Opcode.SLICE_rA_rB_rC: {
					// R[A] = R[B][R[C]:R[C+1]] (slice; end index in adjacent register)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					valB = localStack[b];
					valC = localStack[c];
					valD = localStack[c + 1];

					if (valB.IsError()) {
						RaiseUncaughtError(valB);
						localStack[a] = Value.Null;
						break;
					}
					if (valC.IsError()) {
						RaiseUncaughtError(valC);
						localStack[a] = Value.Null;
						break;
					}
					if (valD.IsError()) {
						RaiseUncaughtError(valD);
						localStack[a] = Value.Null;
						break;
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
						localStack[a] = Value.Null;
					}
					break;
				}

				case Opcode.LOCALS_rA: {
					// Create VarMap for local variables and store in R[A].
					// Temporarily clear this register's name while building the VarMap, so that
					// the destination register does not appear as a self-referential entry (e.g.,
					// "locals" pointing to the VarMap itself).  Restore afterward so that if the
					// user wrote `myLocals = locals`, the name "myLocals" remains findable.
					Byte a = BytecodeUtil.Au(instruction);
					val = names[baseIndex + a];  // saved name
					names[baseIndex + a] = Value.Null;   // temporarily clear it
					localStack[a] = GetCurrentLocalVarMap(baseIndex, curFunc.MaxRegs); // CPP: localStack[a] = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
					names[baseIndex + a] = val;  // restore name
					break;
				}

				case Opcode.OUTER_rA: {
					// Return VarMap for outer scope; fall back to globals if none.
					// Same temporary-clear pattern as LOCALS_rA (see above).
					Byte a = BytecodeUtil.Au(instruction);
					val = names[baseIndex + a];  // saved name
					names[baseIndex + a] = Value.Null;   // temporarily clear it
					if (callStackTop > 0 && callStack[callStackTop - 1].OuterVarMap != Value.Null) {
						localStack[a] = callStack[callStackTop - 1].OuterVarMap;
					} else {
						// No enclosing scope or at global scope: outer == globals
						localStack[a] = GetGlobalsVarMap();
					}
					names[baseIndex + a] = val;   // restore name
					break;
				}

				case Opcode.GLOBALS_rA: {
					// Return VarMap for global variables.
					// Same temporary-clear pattern as LOCALS_rA (see above).
					Byte a = BytecodeUtil.Au(instruction);
					val = names[baseIndex + a];  // saved name
					names[baseIndex + a] = Value.Null;   // temporarily clear it
					localStack[a] = GetGlobalsVarMap();
					names[baseIndex + a] = val;  // restore name
					break;
				}

				case Opcode.GLOADC_rA_iBC: {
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
					Byte a = BytecodeUtil.Au(instruction);
					Int32 refIdx = BytecodeUtil.BCu(instruction);
					if (callStackTop > 1 && !GlobalFastPath()) {
						valB = LookupVariable(currentFunc.GlobalNames[refIdx]);
					} else {
						Int32 slot = (curFunc.GlobalCacheId == _globalsId) ? curFunc.GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx); // CPP: Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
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
						FuncDef autoCallee = null;
						Int32 status = AutoInvokeFuncRef(valB, a, pc, baseIndex, currentFunc, ref autoCallee);
						// (The callee may have grown the stack -- e.g. a native callback
						// that ran script via RunFunction -- so re-derive localStack.)
						RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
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
								SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
								// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
							} else {
								cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
								cyclesLeft = 0;
								cyclesBeyond = 0;
							}
						} else if (status == 0) {
							// Frame was pushed — switch to callee
							baseIndex += curFunc.MaxRegs; // CPP: baseIndex += curFuncRaw->MaxRegs;
							pc = 0;
							currentFunc = autoCallee;
							SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
							// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						}
					}
					break;
				}

				case Opcode.GLOADV_rA_iBC: {
					// R[A] = the global named by reference BC, as stored -- no
					// auto-invoke.  This is the `@name` form, and also how a call
					// site fetches the funcref it is about to call.  Same frame guard
					// as GLOADC above.
					Byte a = BytecodeUtil.Au(instruction);
					Int32 refIdx = BytecodeUtil.BCu(instruction);
					if (callStackTop > 1 && !GlobalFastPath()) {
						localStack[a] = LookupVariable(currentFunc.GlobalNames[refIdx]);
						break;
					}
					Int32 slot = (curFunc.GlobalCacheId == _globalsId) ? curFunc.GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx); // CPP: Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
					val = _globals.ValueAtSlot(slot);
					if (val.IsUnassigned()) val = GlobalMiss(currentFunc, refIdx);
					localStack[a] = val;
					break;
				}

				case Opcode.GSTORE_rA_iBC: {
					// The global named by reference BC = R[A].  Creates the global if
					// this is its first assignment; the slot itself already exists,
					// since resolving the reference made one.
					Byte a = BytecodeUtil.Au(instruction);
					Int32 refIdx = BytecodeUtil.BCu(instruction);
					Int32 slot = (curFunc.GlobalCacheId == _globalsId) ? curFunc.GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx); // CPP: Int32 slot = (curFuncRaw->GlobalCacheId == _globalsId) ? curFuncRaw->GlobalSlots[refIdx] : ResolveGlobalRef(currentFunc, refIdx);
					if (_globals.AsMap().IsFrozen()) {
						RaiseRuntimeError("Attempt to modify a frozen map");
						break;
					}
					_globals.SetSlot(slot, localStack[a]);
					break;
				}

				case Opcode.LSTORE_rA_kBC: {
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
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);
					val = GetCurrentLocalVarMap(baseIndex, curFunc.MaxRegs); // CPP: val = GetCurrentLocalVarMap(baseIndex, curFuncRaw->MaxRegs);
					val.MapSet(curConstants[constIdx], localStack[a]);
					break;
				}

				case Opcode.JUMP_iABC: {
					// Jump by signed 24-bit ABC offset from current PC
					Int32 offset = BytecodeUtil.ABCs(instruction);
					pc += offset;
					break;
				}

				case Opcode.LT_rA_rB_rC: {
					// if R[A] = R[B] < R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					// Fast path first: every loop test runs through here, and the
					// error and type checks below measurably slow tight loops.
					if (localStack[b].IsNumber() && localStack[c].IsNumber()) {
						localStack[a] = Value.Truth(localStack[b].AsDouble() < localStack[c].AsDouble());
						break;
					}
					if (localStack[b].IsError()) {
						localStack[a] = localStack[b];
						break;
					}
					if (localStack[c].IsError()) {
						localStack[a] = localStack[c];
						break;
					}
					if (!CanOrder(localStack[b], localStack[c])) {
						localStack[a] = OrderTypeError(localStack[b], localStack[c]);
						break;
					}
					localStack[a] = Value.Truth(localStack[b] < localStack[c]);
					break;
				}

				case Opcode.LT_rA_rB_iC: {
					// if R[A] = R[B] < C (immediate)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					SByte c = BytecodeUtil.Cs(instruction);
					if (localStack[b].IsNumber()) {
						localStack[a] = Value.Truth(localStack[b].AsDouble() < c);
						break;
					}
					if (localStack[b].IsError()) {
						localStack[a] = localStack[b];
						break;
					}
					if (!localStack[b].IsNumber()) {
						localStack[a] = OrderTypeError(localStack[b], new Value(c));
						break;
					}
					localStack[a] = Value.Truth(localStack[b] < new Value(c));
					break;
				}

				case Opcode.LE_rA_rB_rC: {
					// if R[A] = R[B] <= R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					// Fast path first (see LT_rA_rB_rC).
					if (localStack[b].IsNumber() && localStack[c].IsNumber()) {
						localStack[a] = Value.Truth(localStack[b].AsDouble() <= localStack[c].AsDouble());
						break;
					}
					if (localStack[b].IsError()) {
						localStack[a] = localStack[b];
						break;
					}
					if (localStack[c].IsError()) {
						localStack[a] = localStack[c];
						break;
					}
					if (!CanOrder(localStack[b], localStack[c])) {
						localStack[a] = OrderTypeError(localStack[b], localStack[c]);
						break;
					}
					localStack[a] = Value.Truth(localStack[b] <= localStack[c]);
					break;
				}

				case Opcode.LE_rA_rB_iC: {
					// if R[A] = R[B] <= C (immediate)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					SByte c = BytecodeUtil.Cs(instruction);
					if (localStack[b].IsNumber()) {
						localStack[a] = Value.Truth(localStack[b].AsDouble() <= c);
						break;
					}
					if (localStack[b].IsError()) {
						localStack[a] = localStack[b];
						break;
					}
					if (!localStack[b].IsNumber()) {
						localStack[a] = OrderTypeError(localStack[b], new Value(c));
						break;
					}
					localStack[a] = Value.Truth(localStack[b] <= new Value(c));
					break;
				}

				case Opcode.EQ_rA_rB_rC: {
					// if R[A] = R[B] == R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

					localStack[a] = Value.Truth(localStack[b] == localStack[c]);
					break;
				}

				case Opcode.EQ_rA_rB_iC: {
					// if R[A] = R[B] == C (immediate)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					SByte c = BytecodeUtil.Cs(instruction);
					
					localStack[a] = Value.Truth(localStack[b] == new Value(c));
					break;
				}

				case Opcode.NE_rA_rB_rC: {
					// if R[A] = R[B] != R[C]
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

					localStack[a] = Value.Truth(localStack[b] != localStack[c]);
					break;
				}

				case Opcode.NE_rA_rB_iC: {
					// if R[A] = R[B] != C (immediate)
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					SByte c = BytecodeUtil.Cs(instruction);
					
					localStack[a] = Value.Truth(localStack[b] != new Value(c));
					break;
				}

				case Opcode.BRTRUE_rA_iBC: {
					Byte a = BytecodeUtil.Au(instruction);
					Int32 offset = BytecodeUtil.BCs(instruction);
					if (localStack[a].IsError()) {
						RaiseRuntimeError("Error used in conditional: {0}", localStack[a]);
						break;
					}
					if (localStack[a].BoolValue()){
						pc += offset;
					}
					break;
				}

				case Opcode.BRFALSE_rA_iBC: {
					Byte a = BytecodeUtil.Au(instruction);
					Int32 offset = BytecodeUtil.BCs(instruction);
					if (localStack[a].IsError()) {
						RaiseRuntimeError("Error used in conditional: {0}", localStack[a]);
						break;
					}
					if (!localStack[a].BoolValue()){
						pc += offset;
					}
					break;
				}

				case Opcode.BRERR_rA_iBC: {
					// if R[A] is an error then jump offset BC (no throw).
					// Used for short-circuit 'and'/'or' to peel off the error
					// case before the (throwing) BRTRUE/BRFALSE test.
					Byte a = BytecodeUtil.Au(instruction);
					Int32 offset = BytecodeUtil.BCs(instruction);
					if (localStack[a].IsError()) {
						pc += offset;
					}
					break;
				}

				case Opcode.NEXT_rA_rB: {
					// Advance iterator R[A] to next entry in collection R[B].
					// If there is a next entry, skip next instruction (the JUMP to end).
					// Iterator values are opaque: for lists/strings they are sequential
					// indices; for maps they encode position via map_iter_next.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Int32 iter = localStack[a].IntValue();
					valB = localStack[b];  // collection
					bool hasMore;
					if (valB.IsList()) {
						iter++;
						hasMore = (iter < valB.ListCount());
					} else if (valB.IsMap()) {
						iter = valB.IterNext(iter);
						hasMore = (iter != Value.MAP_ITER_DONE);
					} else if (valB.IsString()) {
						iter++;
						hasMore = (iter < valB.Length());
					} else {
						hasMore = false;
					}
					localStack[a] = new Value(iter);
					if (hasMore) {
						pc++; // Skip next instruction (the JUMP to end of loop)
					}
					break;
				}

				case Opcode.ARGBLK_iABC: {
					// Begin argument block with specified count
					// ABC: number of ARG instructions that follow
					Int32 argCount = BytecodeUtil.ABCs(instruction);

					// Look ahead to find the CALL instruction (argCount instructions ahead)
					Int32 callPC = pc + argCount;
					if (callPC >= codeCount) {
						RaiseRuntimeError("ARGBLK: CALL instruction out of range");
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value.Null;
					}
					UInt32 callInstruction = curCode[callPC];
					Opcode callOp = (Opcode)BytecodeUtil.OP(callInstruction);
					if (callOp != Opcode.CALL_rA_rB_rC) {
						RaiseRuntimeError("ARGBLK must be followed by CALL");
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value.Null;
					}

					// CALL r[A], r[B], r[C]: invoke funcref in r[C], frame at r[B], result to r[A]
					Byte a = BytecodeUtil.Au(callInstruction);
					Byte b = BytecodeUtil.Bu(callInstruction);
					Byte c = BytecodeUtil.Cu(callInstruction);

					valC = localStack[c];  // func ref
					if (!valC.IsFuncRef()) {
						// As in MiniScript 1.x, calling a non-function with no
						// arguments just yields the value; with arguments, it's
						// an error, since only a function can take them.
						if (argCount > 0) {
							RaiseRuntimeError(StringUtils.Format("Can't invoke type '{0}' as a function with arguments",
											  valC.TypeName()));
							CyclesExecuted += cycleBudget - cyclesLeft;
							return Value.Null;
						}
						localStack[a] = valC;
						hasPendingContext = false;
						pendingSelf = Value.Null;
						pendingSuper = Value.Null;
						pc = callPC + 1;
						break;
					}

					FuncDef callee = valC.FunctionDef();
					if (callee == null) {
						RaiseRuntimeError("ARGBLK/CALL: Invalid function reference");
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value.Null;
					}
					Int32 calleeBase = baseIndex + b;
					Int32 resultReg = a;

					// Check for self-injection: if pending context and first param is "self",
					// inject pendingSelf as the first argument
					Int32 selfParam = SelfParamOffset(callee);
					// Bounds-check the callee frame BEFORE writing any arguments or
					// defaults into it (otherwise deep recursion writes out of range).
					if (!EnsureFrame(calleeBase, callee.MaxRegs)) {
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value.Null;
					}
					Int32 nextPC = ProcessArguments(argCount, selfParam, pc, baseIndex, calleeBase, callee,
					  curFunc.Code); // CPP: curFuncRaw->Code);
					if (nextPC < 0) { // Error already raised
						CyclesExecuted += cycleBudget - cyclesLeft;
						return Value.Null;
					}
					if (selfParam > 0) {
						stack[calleeBase + 1] = pendingSelf;
						names[calleeBase + 1] = Value.selfString;
					}

					// Set up call frame using helper
					SetupCallFrame(argCount, selfParam, calleeBase, callee);
					ApplyPendingContext(calleeBase, callee);

					// Native intrinsic: invoke callback directly, no frame push
					if (callee.NativeCallback != null) {
						pc = nextPC;
						SaveState(pc, baseIndex, currentFunc);
						if (!InvokeNativeCallback(callee.NativeCallback, callee, calleeBase, argCount + selfParam, IntrinsicResult.Null, baseIndex + resultReg)) {
							if (_hasPendingManualCall) {
								// The intrinsic pushed a manual call (e.g. import).  Resync
								// local state from the instance variables ManuallyPushCall set,
								// and continue execution — the module code runs inline.
								pc = PC;
								baseIndex = BaseIndex;
								currentFunc = CurrentFunction;
								SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
								// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
							} else {
								cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
								cyclesLeft = 0;
								cyclesBeyond = 0;
							}
						}
						// (The intrinsic may have grown the stack, e.g. via RunFunction.)
						RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
						// An intrinsic ran (its cost can be anything), so check the time limit.
						if (timeLimited && ElapsedTime() >= deadline) {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
						break;
					}

					// Now execute the CALL (step 6): push CallInfo and switch to callee
					if (callStackTop >= callStack.Count && !GrowCallStack()) {
						break;
					}

					val = valC.OuterVars();
					callStack[callStackTop] = new CallInfo(nextPC, baseIndex, currentFunc, resultReg, val);
					callStackTop++;

					baseIndex = calleeBase;
					currentFunc = callee; // Switch to callee function
					pc = 0; // Start at beginning of callee code
					SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
					// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					break;
				}

				case Opcode.ARG_rA: {
					// The VM should never encounter this opcode on its own; it will
					// be processed as part of the ARGBLK opcode.  So if we get
					// here, it's an error.
					RaiseRuntimeError("Internal error: ARG without ARGBLK");
					break;
				}

				case Opcode.ARG_iABC: {
					// The VM should never encounter this opcode on its own; it will
					// be processed as part of the ARGBLK opcode.  So if we get
					// here, it's an error.
					RaiseRuntimeError("Internal error: ARG without ARGBLK");
					break;
				}

				case Opcode.CALLF_iA_iBC: {
					// A: arg window start (callee executes with base = base + A)
					// BC: constant-pool index of a template funcref for the callee
					Byte a = BytecodeUtil.Au(instruction);
					UInt16 constIdx = BytecodeUtil.BCu(instruction);

					FuncDef callee = curConstants[constIdx].FunctionDef();
					if (callee == null) {
						RaiseRuntimeError("CALLF: Invalid function reference");
						break;
					}

					// Push return info
					if (callStackTop >= callStack.Count && !GrowCallStack()) {
						break;
					}
					callStack[callStackTop] = new CallInfo(pc, baseIndex, currentFunc);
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
					EnsureFrame(baseIndex, callee.MaxRegs);
					SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
					// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					break;
				}

				case Opcode.CALL_rA_rB_rC: {
					// Invoke the FuncRef in R[C], with a stack frame starting at our register B,
					// and upon return, copy the result from r[B] to r[A].
					//
					// A: destination register for result
					// B: stack frame start register for callee
					// C: register containing FuncRef to call
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);

					valC = localStack[c];  // func reference
					if (!valC.IsFuncRef()) {
						// Calling a non-function with no arguments yields the value.
						localStack[a] = valC;
						hasPendingContext = false;
						pendingSelf = Value.Null;
						pendingSuper = Value.Null;
						break;
					}

					FuncDef callee = valC.FunctionDef();
					if (callee == null) {
						RaiseRuntimeError("CALL: Invalid function reference");
						break;
					}
					valD = valC.OuterVars();  // valD: "outer" VarMap of func valC

					// For naked CALL (without ARGBLK): set up parameters with defaults
					Int32 calleeBase = baseIndex + b;
					Int32 selfParam = SelfParamOffset(callee);
					// Bounds-check the callee frame BEFORE writing into it.
					if (!EnsureFrame(calleeBase, callee.MaxRegs)) {
						break;
					}
					SetupCallFrame(0, selfParam, calleeBase, callee);
					if (selfParam > 0) {
						stack[calleeBase + 1] = pendingSelf;
						names[calleeBase + 1] = Value.selfString;
					}
					ApplyPendingContext(calleeBase, callee);

					// Native intrinsic: invoke callback directly, no frame push
					if (callee.NativeCallback != null) {
						SaveState(pc, baseIndex, currentFunc);
						if (!InvokeNativeCallback(callee.NativeCallback, callee, calleeBase, selfParam, IntrinsicResult.Null, baseIndex + a)) {
							if (_hasPendingManualCall) {
								pc = PC;
								baseIndex = BaseIndex;
								currentFunc = CurrentFunction;
								SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
								// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
							} else {
								cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
								cyclesLeft = 0;
								cyclesBeyond = 0;
							}
						}
						// (The intrinsic may have grown the stack, e.g. via RunFunction.)
						RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
						// An intrinsic ran (its cost can be anything), so check the time limit.
						if (timeLimited && ElapsedTime() >= deadline) {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
						break;
					}

					if (callStackTop >= callStack.Count && !GrowCallStack()) {
						break;
					}
					callStack[callStackTop] = new CallInfo(pc, baseIndex, currentFunc, a, valD);
					callStackTop++;

					// Set up call frame starting at baseIndex + b
					baseIndex = calleeBase;
					pc = 0; // Start at beginning of callee code
					currentFunc = callee; // Switch to callee function
					SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
					// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					break;
				}

				case Opcode.NEW_rA_rB: {
					// R[A] = new map with __isa set to R[B].  The result can never
					// be part of an __isa cycle: the map is freshly allocated, so
					// nothing can already point at it.  But R[B] must be a map --
					// anything else would leave a chain that lookups can't walk.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					valB = localStack[b];
					if (valB.IsError()) {
						localStack[a] = valB;
						break;
					}
					if (!valB.IsMap()) {
						localStack[a] = MakeRuntimeError(StringUtils.Format(
							"can only use `new` with a map (got {0})", valB.TypeName()));
						break;
					}
					val = Value.make_map(2);
					// No NoteSetterChange here, unlike the __isa store in IDXSET:
					// this map was allocated a moment ago, so nothing else has it
					// in an __isa chain and no cached setter stamp can go stale.
					// (The same reasoning covers ShellIntrinsics, which builds its
					// RawData and FileHandle instances the same way.)
					val.MapSet(Value.magicIsA, valB);
					localStack[a] = val;
					break;
				}

				case Opcode.ISA_rA_rB_rC: {
					// R[A] = (R[B] isa R[C])
					// True if:
					//   1. both are null
					//   2. R[C] is a built-in type map matching the type of R[B]
					//   3. R[C] appears anywhere in R[B]'s __isa chain
					// A value is not isa itself (as in MiniScript 1.x): a class is
					// not an instance of itself, though `map isa map` is still true
					// by rule 2, since the map type is itself a map.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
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
						localStack[a] = Value.Truth(isaResult);
						break;
					} else if (valC.IsMap()) {
						// Walk valB's __isa chain looking for valC
						if (valB.IsMap()) {
							val = valB;  // val is "current"; valA (below) is "next" in the __isa chain
							for (Int32 depth = 0; depth < 256; depth++) {
								if (!val.TryGet(Value.magicIsA, out valA)) {
									break; // CPP: break; // (break from the loop; do NOT do VM_NEXT()
								}
								if (valA.RefEquals(valC)) {
									isaResult = 1;
									break; // CPP: break; // (break from the loop; do NOT do VM_NEXT()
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
					localStack[a] = Value.Truth(isaResult);
					break;
				}

				case Opcode.METHFIND_rA_rB_rC: {
					// Method lookup: walk __isa chain of R[B] looking for key R[C]
					// R[A] = the value found
					// Side effects: pendingSelf = R[B], pendingSuper = containing map's __isa
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					valB = localStack[b];  // container
					Int32 found = LookupMember(valB, localStack[c], out val, out valD);
					localStack[a] = val;
					if (found == MemberMethod) {
						pendingSelf = valB;
						pendingSuper = valD;
						hasPendingContext = true;
					} else if (found == MemberField) {
						hasPendingContext = false;
					} else if (found == MemberElement) {
						// pendingSelf is left as it was (long-standing behavior)
						hasPendingContext = true;
					}
					break; // CPP: VM_NEXT();
				}

				case Opcode.SETRFIND_rA_rB_rC: {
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
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					localStack[a] = Value.Null;

					valB = localStack[b];  // container
					valC = localStack[c];  // property name
					if (!valB.IsMap() || !valC.IsString()) {
						break;
					}
					// Frozen wins: leave it to the plain store to raise the usual
					// error, so that `freeze` keeps its flat meaning and a setter
					// can never run on an object that is supposed to be immutable.
					if (valB.IsFrozen()) {
						break;
					}
					// A key that already ends in "=" is never intercepted, so that
					// installing a setter does not go looking for "x==".
					if (valC.IsSetterKey()) {
						break;
					}
					// The whole chain is known to hold no setter: no key to build,
					// no lookup to do.  This is the ordinary case for ordinary
					// maps, and after the first assignment it is one compare.
					if (!ChainHasSetter(valB)) {
						break;
					}

					// Only the __isa chain, deliberately not the type maps: an
					// "x=" on the shared `map` type would intercept assignment to
					// every map in the program.  See LANGUAGE_CHANGES.md.
					if (!valB.LookupWithOrigin(valC.SetterKey(), out val, out valD)) {
						break;
					}

					if (val.IsNull()) {
						// A null setter marks the property read-only.  The error is
						// raised here rather than by a stand-in function precisely
						// because we still have the key, and can name it.
						RaiseRuntimeError("Property '{0}' is read-only", valC);
						break;
					}
					if (!val.IsFuncRef()) {
						RaiseRuntimeError("Invalid setter: '{0}=' is not a function", valC);
						break;
					}
					localStack[a] = val;
					pendingSelf = valB;
					pendingSuper = valD;
					hasPendingContext = true;
					break;
				}

				case Opcode.IDXGET_rA_rB_rC: {
					// Bracket-index lookup: R[A] = R[B][R[C]], with type-map fallback,
					// but never auto-invokes a funcRef result.
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					valB = localStack[b];  // container
					valC = localStack[c];  // index
					typeMap = Value.Null;

					if (valB.IsError()) {
						// Indexing into an error, as an rvalue, evaluates to the error
						// itself, whatever the index (lvalue use terminates; see IDXSET).
						localStack[a] = valB;
						hasPendingContext = false;
						break; // CPP: VM_NEXT();
					}
					if (valB.IsMap()) {
						if (valB.LookupWithOrigin(valC, out val, out valD)) {
							localStack[a] = val;
							hasPendingContext = false;
							break; // CPP: VM_NEXT();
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
						localStack[a] = Value.Null;
					} else if (typeMap.TryGet(valC, out val)) {
						localStack[a] = val;
					} else if (valC.IsNumber()) {
						int index = valC.IntValue();
						if (valB.IsList()) {
							localStack[a] = CheckListIndex(valB, valC) ? valB.ListGet(index) : Value.Null;
						} else if (valB.IsString()) {
							localStack[a] = CheckStringIndex(valB, valC) ? valB.Substring(index, 1) : Value.Null;
						} else {
							RaiseRuntimeError("Can't index into {0}", valB);
							localStack[a] = Value.Null;
						}
					} else {
						RaiseRuntimeError("Key Not Found: '{0}' not found in map", valC);
						localStack[a] = Value.Null;
					}
					hasPendingContext = false;
					break; // CPP: VM_NEXT();
				}

				case Opcode.SETSELF_rA: {
					// Override pendingSelf with R[A] (used for super.method() calls)
					Byte a = BytecodeUtil.Au(instruction);
					pendingSelf = localStack[a];
					hasPendingContext = true;
					break; // CPP: VM_NEXT();
				}

				case Opcode.CALLIFREF_rA: {
					// If R[A] is a funcref and we have pending context, auto-invoke it
					// (like LOADC does for variable references). If not a funcref,
					// just clear pending context.
					Byte a = BytecodeUtil.Au(instruction);
					val = localStack[a];

					if (!val.IsFuncRef() || !hasPendingContext) {
						// Not a funcref or no context — clear pending state and leave value as-is
						hasPendingContext = false;
						pendingSelf = Value.Null;
						pendingSuper = Value.Null;
						break; // CPP: VM_NEXT();
					}

					// Auto-invoke the funcref with zero args
					FuncDef autoCallee = null;
					Int32 status = AutoInvokeFuncRef(val, a, pc, baseIndex, currentFunc, ref autoCallee);
					// (The callee may have grown the stack -- e.g. a native callback
					// that ran script via RunFunction -- so re-derive localStack.)
					RefreshLocalStack(baseIndex, ref localStack); // CPP: localStack = &stack[0] + baseIndex;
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
							SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
							// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
						} else {
							cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
							cyclesLeft = 0;
							cyclesBeyond = 0;
						}
					} else if (status == 0) {
						// Frame was pushed — switch to callee
						baseIndex += curFunc.MaxRegs; // CPP: baseIndex += curFuncRaw->MaxRegs;
						pc = 0;
						currentFunc = autoCallee;
						SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
						// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);
					}
					break; // CPP: VM_NEXT();
				}

				case Opcode.RETURN: {
					// Return value convention: value is in base[0]
					val = stack[baseIndex];

					// Gather the current execution-context frame's locals VarMap if one exists
					// (makes closure values survive beyond the function's lifetime).
					CallInfo frame = callStack[callStackTop - 1];
					if (!frame.LocalVarMap.IsNull()) {
						frame.LocalVarMap.Gather();
						frame.LocalVarMap = Value.Null;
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
					Int32 maxRegs = curFunc.MaxRegs; // CPP: Int32 maxRegs = curFuncRaw->MaxRegs;
					for (Int32 ni = 0; ni < maxRegs; ni++) {
						names[baseIndex + ni] = Value.Null;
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
						_hasPendingManualCall = false;
						cycleBudget -= cyclesLeft;  // stop now, but keep the count exact
						cyclesLeft = 0;
						cyclesBeyond = 0;
					}

					if (callStackTop == 0) {
						// We just popped @main's frame — execution is complete.
						SaveState(pc, baseIndex, currentFunc);
						IsRunning = false;
						CyclesExecuted += cycleBudget - cyclesLeft;
						return val;
					}

					// Restore the caller's execution state from its frame.
					CallInfo callInfo = callStack[callStackTop];
					pc = callInfo.ReturnPC;
					baseIndex = callInfo.ReturnBase;
					currentFunc = callInfo.ReturnFunc;
					SwitchFrame(currentFunc, baseIndex, ref curFunc, ref codeCount, ref curCode, ref curConstants, ref localStack); // CPP:
					// CPP: SwitchFrame(currentFunc, baseIndex, curFuncRaw, codeCount, curCode, curConstants, localStack);

					if (callInfo.CopyResultToReg >= 0) {
						stack[baseIndex + callInfo.CopyResultToReg] = val;
					}

					break;
				}

				case Opcode.ITERGET_rA_rB_rC: {
					// R[A] = entry from R[B] at iterator position R[C]
					// For lists: same as list[index]
					// For strings: same as string[index]
					// For maps: returns {"key":k, "value":v} via map_iter_entry
					Byte a = BytecodeUtil.Au(instruction);
					Byte b = BytecodeUtil.Bu(instruction);
					Byte c = BytecodeUtil.Cu(instruction);
					valB = localStack[b];  // container
					Int32 idx = localStack[c].IntValue();

					if (valB.IsList()) {
						localStack[a] = valB.ListGet(idx);
					} else if (valB.IsMap()) {
						localStack[a] = valB.IterEntry(idx);
					} else if (valB.IsString()) {
						localStack[a] = valB.Substring(idx, 1);
					} else {
						localStack[a] = Value.Null;
					}
					break;
				}

				case Opcode.ERRCHK_rA: {
					// Halt if R[A] holds an error.  Emitted after any expression
					// compiled as a bare statement: its value goes nowhere, so an
					// error there is one nobody can ever catch.  Assigning the
					// expression to a variable (or passing it along) suppresses
					// this check, which is how a caller "catches" the error.
					Byte a = BytecodeUtil.Au(instruction);
					if (localStack[a].IsError()) RaiseUncaughtError(localStack[a]);
					break;
				}

				// CPP: VM_DISPATCH_END();
//*** BEGIN CS_ONLY ***
				default:
					IOHelper.Print("Unknown opcode");
					SaveState(pc, baseIndex, currentFunc);
					CyclesExecuted += cycleBudget - cyclesLeft;
					return Value.Null;
			}
//*** END CS_ONLY ***
		}
		// CPP: VM_DISPATCH_BOTTOM();
		
		// Save state after loop exit (e.g. from error condition)
		SaveState(pc, baseIndex, currentFunc);
		CyclesExecuted += cycleBudget - cyclesLeft;
		return Value.Null;
	}

	// Verify that the callee frame [baseIndex, baseIndex + neededRegs) fits within
	// the register stack.  Returns true if OK; on overflow, raises a runtime error
	// and returns false.  Callers MUST bail out (without writing into the frame)
	// when this returns false, since RaiseRuntimeError does not stop the current
	// opcode handler on its own.
	//
	// If the frame doesn't fit, the register stack is grown (by doubling).  That
	// reallocates its storage, so any Span/pointer into it -- notably RunInner's
	// localStack -- is stale afterward and must be re-derived (SwitchFrame or
	// RefreshLocalStack).  Code that holds the stack List plus indices, such as
	// VarMaps and intrinsic Contexts, is unaffected, since the List object itself
	// is grown in place.
	[MethodImpl(AggressiveInlining)]
	private bool EnsureFrame(Int32 baseIndex, UInt16 neededRegs) {
		if (baseIndex + neededRegs > stack.Count) return GrowStack(baseIndex + neededRegs);
		return true;
	}

	// Grow the register stack (and its parallel names list) to at least
	// neededSlots, by doubling.  Returns true if OK; if that would exceed
	// MaxStackSlots, raises a runtime error and returns false.
	private bool GrowStack(Int32 neededSlots) {
		if (neededSlots > MaxStackSlots) {
			RaiseRuntimeError("Stack Overflow");
			return false;
		}
		Int32 count = stack.Count;
		Int32 newCount = count < 256 ? 256 : count;
		while (newCount < neededSlots) newCount *= 2;
		if (newCount > MaxStackSlots) newCount = MaxStackSlots;
		for (Int32 i = count; i < newCount; i++) {
			stack.Add(Value.Null);
			names.Add(Value.Null);
		}
		return true;
	}

	// Make room for one more frame on the call stack (called only when
	// callStackTop == callStack.Count), growing it by doubling, up to
	// the max call depth.  Returns true if OK; at the limit, raises a runtime error
	// and returns false.
	private bool GrowCallStack() {
		Int32 count = callStack.Count;
		if (count >= _maxCallDepth) {
			RaiseRuntimeError("Call stack overflow");
			return false;
		}
		Int32 newCount = count < 16 ? 16 : count * 2;
		if (newCount > _maxCallDepth) newCount = _maxCallDepth;
		for (Int32 i = count; i < newCount; i++) {
			callStack.Add(new CallInfo(0, 0, null));
		}
		return true;
	}

	// Tell the VM that `map` has just been given a property setter.
	//
	// Rarely needed.  A setter stored by script is noticed by IDXSET below, one
	// stored natively by Value.MapSet, and one that arrives in a host dictionary
	// as the map is born (GCMap.SeedOrder).  What is left is a host that writes
	// into a dictionary it has *already* wrapped as a map, going behind the
	// map's back: that is seen by none of the three, and must be declared here
	// or the setter will never fire.
	public void NoteSetterDefined(Value map) {
		if (map.IsMap()) GCManager.Maps.SetSetterStatus(map.ItemIndex(), -1);
		GCManager.NoteSetterChange();
	}

	// Tell the VM that `key` has been removed from a map.  Only the keys that
	// can change a setter lookup matter, so this is a no-op for everything else.
	// Nothing clears the removed-from map's own -1: see GCMap._setterStatus.
	public void NoteKeyRemoved(Value key) {
		if (key.IsSetterKey() || key.IsIsaKey()) GCManager.NoteSetterChange();
	}

	// True if `map` or anything along its __isa chain holds a property setter.
	//
	// Walking stops at the first map that answers for the rest of the chain: a
	// -1 (this map holds a setter) or a stamp equal to the current generation
	// (this map and everything above it were already found clean).  When the
	// answer comes out clean, every map walked is stamped, so the chain settles
	// after one walk and stays settled until some setter or __isa link moves.
	//
	// The stamping pass is separate because the verdict is not known until the
	// walk ends, and chains are short enough (usually one or two links) that
	// re-walking beats allocating somewhere to remember them.
	private static Boolean ChainHasSetter(Value map) {
		Int32 gen = GCManager.SetterGeneration;
		Value current = map;
		Value next = Value.Null;
		Int32 toStamp = 0;   // maps from `map` up that this walk proves clean
		for (Int32 depth = 0; depth < 256; depth++) {
			if (!current.IsMap()) break;   // ran off the end of the chain: clean
			Int32 status = GCManager.Maps.GetRef(current.ItemIndex())._setterStatus;
			if (status == -1) return true;
			if (status == gen) break;      // already stamped; so is everything above
			toStamp++;                     // clean, if the rest of the walk agrees
			if (!current.TryGet(Value.magicIsA, out next)) break;
			current = next;
		}

		// Clean.  Stamp exactly the maps the walk proved clean, so that the next
		// assignment to any of them is a single compare.
		Value stampAt = map;
		for (Int32 i = 0; i < toStamp; i++) {
			GCManager.Maps.SetSetterStatus(stampAt.ItemIndex(), gen);
			if (!stampAt.TryGet(Value.magicIsA, out next)) break;
			stampAt = next;
		}
		return false;
	}

	// True if setting `newIsa` as the __isa of `target` would make `target`
	// reachable from itself along the __isa chain.  Such a chain has no valid
	// meaning: inheritance lookups would never terminate on their own, and only
	// the depth limit in Lookup/ISA keeps them bounded.  So the assignment that
	// would close the loop is refused (see IDXSET_rA_rB_rC).  A chain already
	// deeper than the limit counts as a cycle for the same reason: past that
	// depth, lookups no longer see the whole chain anyway.
	private static Boolean WouldFormIsaCycle(Value target, Value newIsa) {
		Value current = newIsa;
		Value next = Value.Null;
		for (Int32 depth = 0; depth < 256; depth++) {
			if (current.RefEquals(target)) return true;
			if (!current.IsMap()) return false;
			if (!current.TryGet(Value.magicIsA, out next)) return false;
			current = next;
		}
		return true;
	}

	// Ordering comparisons (<, <=, >, >=) are defined only between two numbers
	// or two strings; anything else yields a type error value.
	[MethodImpl(AggressiveInlining)]
	private static Boolean CanOrder(Value a, Value b) {
		return (a.IsNumber() && b.IsNumber()) || (a.IsString() && b.IsString());
	}

	private Value OrderTypeError(Value a, Value b) {
		return ErrorTypes.RuntimeError(StringUtils.Format("Type error: can't compare {0} and {1}",
			a.TypeName(), b.TypeName()));
	}

	// Check a numeric index into a list or string, which may count back from
	// the end.  An index outside it raises an Index Error (terminating, like Key
	// Not Found in a map: hasIndex can always prevent it) and returns false.
	[MethodImpl(AggressiveInlining)]
	private Boolean CheckListIndex(Value list, Value key) {
		Int32 index = key.IntValue();
		Int32 count = list.ListCount();
		if (index >= -count && index < count) return true;
		RaiseRuntimeError("Index Error: list index {0} out of range", key);
		return false;
	}

	[MethodImpl(AggressiveInlining)]
	private Boolean CheckStringIndex(Value str, Value key) {
		Int32 index = key.IntValue();
		Int32 count = str.Length();
		if (index >= -count && index < count) return true;
		RaiseRuntimeError("Index Error: string index {0} out of range", key);
		return false;
	}

	// Results of LookupMember, saying what call context the value found implies.
	private const Int32 MemberMissing = 0;  // not found; a runtime error was raised
	private const Int32 MemberMethod = 1;   // from the container or its type; self = container
	private const Int32 MemberField = 2;    // an error's own field; no call context
	private const Int32 MemberElement = 3;  // numeric index into a list or string

	// Dot-access lookup (container.key), shared by METHFIND and INDEX (@x.foo):
	// an error's own fields, then the container itself with __isa inheritance,
	// then its type map, then a numeric index into a list or string.  On failure,
	// raises a runtime error and yields null.  superVal is the __isa of the map
	// the key was found in, when it was found in a map.
	[MethodImpl(AggressiveInlining)]
	private Int32 LookupMember(Value container, Value key, out Value result, out Value superVal) {
		result = Value.Null;
		superVal = Value.Null;
		Value found;
		Value origin;
		Value typeMap = Value.Null;

		if (container.IsError()) {
			if (key.IsString()) {
				String keyStr = key.AsCString();
				if (keyStr == "message") { result = container.Message(); return MemberField; }
				if (keyStr == "inner")   { result = container.Inner();   return MemberField; }
				if (keyStr == "stack")   { result = container.Stack();   return MemberField; }
				if (keyStr == "__isa")   { result = container.Isa();     return MemberField; }
			}
			if (ErrorType().TryGet(key, out found)) {
				result = found;
				return MemberMethod;
			}
			RaiseRuntimeError("Undefined error field '{0}'", key);
			return MemberMissing;
		}
		if (container.IsMap()) {
			if (container.LookupWithOrigin(key, out found, out origin)) {
				result = found;
				superVal = origin;
				return MemberMethod;
			}
			typeMap = MapType();
		} else if (container.IsList()) {
			typeMap = ListType();
		} else if (container.IsString()) {
			typeMap = StringType();
		} else if (container.IsNumber()) {
			typeMap = NumberType();
		}
		if (typeMap.IsNull()) {
			RaiseRuntimeError("Can't index into {0}", container);
			return MemberMissing;
		}
		if (typeMap.TryGet(key, out found)) {
			result = found;
			return MemberMethod;
		}
		if (key.IsNumber()) {
			if (container.IsList()) {
				if (!CheckListIndex(container, key)) return MemberMissing;
				result = container.ListGet(key.IntValue());
				return MemberElement;
			}
			if (container.IsString()) {
				if (!CheckStringIndex(container, key)) return MemberMissing;
				result = container.Substring(key.IntValue(), 1);
				return MemberElement;
			}
			RaiseRuntimeError("Can't index into {0}", container);
			return MemberMissing;
		}
		RaiseRuntimeError("Key Not Found: '{0}' not found in map", key);
		return MemberMissing;
	}

	// Switch all frame-local execution state to the given function.
	//*** BEGIN CS_ONLY ***
	[MethodImpl(AggressiveInlining)]
	private void SwitchFrame(FuncDef currentFunc, Int32 baseIndex,
			ref FuncDef curFunc, ref Int32 codeCount,
			ref List<UInt32> curCode, ref List<Value> curConstants,
			ref Span<Value> localStack) {
		// Keep the frame-identifying fields current at every frame switch, so
		// BuildStackTrace is accurate at any point (paired with PC = pc in the loop).
		CurrentFunction = currentFunc;
		BaseIndex = baseIndex;
		curFunc = currentFunc;
		codeCount = curFunc.Code.Count;
		curCode = curFunc.Code;
		curConstants = curFunc.Constants;
		localStack = CollectionsMarshal.AsSpan(stack).Slice(baseIndex);
	}

	// Re-derive localStack for the current frame, after something (a native
	// callback, or EnsureFrame) may have grown -- and so reallocated -- the
	// register stack.  In C++ this is inlined at each call site as
	// `localStack = &stack[0] + baseIndex;`.
	[MethodImpl(AggressiveInlining)]
	private void RefreshLocalStack(Int32 baseIndex, ref Span<Value> localStack) {
		localStack = CollectionsMarshal.AsSpan(stack).Slice(baseIndex);
	}
	//*** END CS_ONLY ***
	// H: void SwitchFrame(const FuncDef& currentFunc, Int32 baseIndex, FuncDefStorage* &curFuncRaw, Int32 &codeCount, UInt32* &curCode, Value* &curConstants, Value* &localStack);
	/*** BEGIN CPP_ONLY ***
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
	*** END CPP_ONLY ***/

	// ── Global-reference resolution (GLOADC / GLOADV / GSTORE) ────────────────
	//
	// The cold half of a global access.  The function's cached slot indices were
	// resolved against some other namespace (or none yet), so re-resolve the whole
	// table and hand back the one slot the instruction asked for.  Resolving the
	// table wholesale rather than one entry at a time is what lets the hot path be
	// a single Id compare; see notes/GLOBALS.md section 4.3.
	//
	// This runs about once per function per namespace: adding a slot never
	// invalidates an existing one, so Id changes only when the VM is pointed at a
	// different Globals object altogether.
	private Int32 ResolveGlobalRef(FuncDef func, Int32 refIdx) {
		_globals.ResolveRefs(func);
		return func.GlobalSlots[refIdx];
	}

	// Can this frame reach a free name's global slot directly, or does something
	// in front of globals have to be searched first?
	//
	// LookupVariable's order is locals map, then outer map, then globals.  A frame
	// skips straight to globals when it has no dynamically-created locals map, and
	// no enclosing scope other than the global namespace itself.  Both are the
	// common case: the locals map is built only if something asks for `locals`,
	// captures a closure, or binds a name through SetVar (which `import` does),
	// and a function defined at top level captures the globals map as its outer
	// scope, which is the very thing we are about to look in.
	//
	// A false here is not a wrong answer, just a slower one -- the caller falls
	// back to LookupVariable, which handles every case.
	[MethodImpl(AggressiveInlining)]
	private Boolean GlobalFastPath() {
		CallInfo frame = callStack[callStackTop - 1];
		if (!frame.LocalVarMap.IsNull()) return false;
		if (frame.OuterVarMap.IsNull()) return true;
		return frame.OuterVarMap.RefEquals(_globals.AsMap());
	}

	// A global reference whose slot is unassigned: either the name has never been
	// bound, or it was removed.  Intrinsics deliberately do not occupy slots (so
	// `globals.indexes` does not list 150 built-ins), so this is where they are
	// found -- one never-taken branch on the hot path, and the same cost as the
	// intrinsic step of LookupVariable when it is taken.
	private Value GlobalMiss(FuncDef func, Int32 refIdx) {
		Value name = func.GlobalNames[refIdx];
		Value result;
		if (_intrinsics.TryGetValue(name, out result)) return result;

		// self/super read as null outside a method, matching LookupVariable.
		if (name == Value.selfString || name == Value.superString) return Value.Null;

		RaiseRuntimeError("Undefined Identifier: '{0}' is unknown in this context", name);
		return Value.Null;
	}

	// The `globals` map: an ordinary map whose entire storage is this VM's global
	// namespace, and the same object the `globals` intrinsic returns.  There is no
	// caching and no mode switch -- the map is created once with the Globals it
	// views and lives as long as it does.
	//
	// The "VarMap" in the name is now historical; it is kept because embedding
	// hosts call it.  To carry globals from one program to the next, hand
	// GetGlobals() (not this) to the new VM's Reset.
	public Value GetGlobalsVarMap() {
		if (_globals == null) return Value.Null;
		return _globals.AsMap();
	}

	// Get or create a VarMap for the current call frame's local variables.
	// callStack[callStackTop-1] is always the current execution-context frame
	// (callStackTop >= 1 is guaranteed since @main's frame is always at callStack[0]).
	[MethodImpl(AggressiveInlining)]
	private Value GetCurrentLocalVarMap(Int32 baseIndex, UInt16 maxRegs) {
		// At the top level (@main), locals and globals are the same object.
		if (callStackTop == 1) return GetGlobalsVarMap();
		CallInfo frame = callStack[callStackTop - 1];
		Value result = frame.GetLocalVarMap(stack, names, baseIndex, maxRegs);
		callStack[callStackTop - 1] = frame;  // write back (CallInfo is a struct)
		return result;
	}

	[MethodImpl(AggressiveInlining)]
	private void SaveState(Int32 pc, Int32 baseIndex, FuncDef currentFunc) {
		PC = pc;
		BaseIndex = baseIndex;
		CurrentFunction = currentFunc;
		if (_errorStackPending) FinalizeErrorStackTrace();
	}

	public Value LookupParamByName(String varName) {
		// Look up a parameter by name in the current frame.  This is provided
		// mainly for compatibility with 1.x; modern code should find parameters
		// by position, which is more efficient than searching by name.
		// Returns the value if found, or null if not found.
		FuncDef func = CurrentFunction;
		Value nameVal = Value.make_string(varName);
		for (Int32 i = 0; i < func.ParamNames.Count; i++) {
			if (func.ParamNames[i] == nameVal) {
				return stack[BaseIndex + 1 + i];
			}
		}
		return Value.Null;
	}

	private Value LookupVariable(Value varName) {
		// Look up a variable in outer context (and eventually globals)
		// Returns the value if found, or null if not found
		Value result;		
		if (callStackTop > 0) {
			CallInfo currentFrame = callStack[callStackTop - 1];  // Current frame, not next frame
			// Check locals VarMap for variables set dynamically (e.g. by the import intrinsic).
			// This mirrors what user code "locals[varName] = x" does at runtime.
			if (!currentFrame.LocalVarMap.IsNull()) {
				if (currentFrame.LocalVarMap.TryGet(varName, out result)) {
					return result;
				}
			}
			if (!currentFrame.OuterVarMap.IsNull()) {
				if (currentFrame.OuterVarMap.TryGet(varName, out result)) {
					return result;
				}
			}
		}

		// Check the global namespace.  Unassigned slots (a global that was removed,
		// or one a not-yet-executed reference created) report as absent, so the
		// search falls through to the intrinsics exactly as if the name were new.
		if (_globals != null) {
			if (_globals.AsMap().TryGet(varName, out result)) {
				return result;
			}
		}

		// Check intrinsics table
		if (_intrinsics.TryGetValue(varName, out result)) {
			return result;
		}

		// self/super return null when not in a method context
		if (varName == Value.selfString || varName == Value.superString) {
			return Value.Null;
		}

		// Variable not found anywhere — raise an error
		RaiseRuntimeError("Undefined Identifier: '{0}' is unknown in this context", varName);
		return Value.Null;
	}
}

}
