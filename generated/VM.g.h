// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: VM.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
#include "value.h"
#include "FuncDef.g.h"
#include "IntrinsicAPI.g.h"
#include "ErrorTypes.g.h"
#include "value_map.h"
#include <vector>
#include <chrono>
#include "GCManager.g.h"
#include "Globals.g.h"
#include "CoreIntrinsics.g.h"
#include "IntrinsicSet.g.h"

namespace MiniScript {

// DECLARATIONS

// Call stack frame (return info)
struct CallInfo {
	public: Int32 ReturnPC; // where to continue in caller (PC index)
	public: Int32 ReturnBase; // caller's base pointer (stack index)
	public: FuncDef ReturnFunc; // caller's function definition
	public: Int32 CopyResultToReg; // register number to copy result to, or -1
	public: Value LocalVarMap; // VarMap representing locals, if any
	public: Value OuterVarMap; // VarMap representing outer variables (closure context)

	public: CallInfo(Int32 returnPC, Int32 returnBase, FuncDef returnFunc, Int32 copyToReg=-1);

	public: CallInfo(Int32 returnPC, Int32 returnBase, FuncDef returnFunc, Int32 copyToReg, Value outerVars);

	public: Value GetLocalVarMap(List<Value> registers, List<Value> names, int baseIdx, int regCount);
}; // end of struct CallInfo

// Snapshot of the VM's "pending call" state: a deferred intrinsic continuation
// (callback + where to store its result) plus the manual-call sentinel.  This is
// saved on a stack whenever an intrinsic's first call goes pending (returns
// done=false), so that a pending intrinsic nested inside another one -- an
// import that itself imports, or a `wait` inside an imported module -- can
// restore the outer pending call once the inner one completes.  See
// InvokeNativeCallback and Run.
struct PendingCallState {
	public: NativeCallbackDelegate Callback; // pending intrinsic continuation (null if none)
	public: FuncDef Callee; // callee FuncDef, for reconstructing Context
	public: Int32 CalleeBase; // base index for reconstructing Context
	public: Int32 ArgCount; // arg count for reconstructing Context
	public: Int32 ResultIndex; // absolute stack index for the (partial) result
	public: Boolean OwnsSavedState; // saved _pendingOwnsSavedState
	public: Boolean HasManual; // saved _hasPendingManualCall
	public: Int32 ManualDepth; // saved _pendingManualCallDepth
	public: Value ManualResult; // saved ManualCallResult

	public: PendingCallState(NativeCallbackDelegate callback, FuncDef callee, Int32 calleeBase, Int32 argCount, Int32 resultIndex, Boolean ownsSavedState, Boolean hasManual, Int32 manualDepth, Value manualResult);
}; // end of struct PendingCallState

class VMStorage : public std::enable_shared_from_this<VMStorage> {
	friend struct VM;
	public: Boolean DebugMode = Boolean(false);
	private: List<Value> stack;
	private: List<Value> names; // Variable names parallel to stack (null if unnamed)
	private: InterpreterStorage* interpreter = nullptr;

	// Reference to the Interpreter that owns this VM (may be null if VM is used standalone).
	// (Note that in C++, this is a raw pointer to the InterpreterStorage, due to annoying
	// circular-header-dependency issues.)  The same Get/Set interface works on both C#/C++.
	public: void SetInterpreter(Interpreter interp); // NO_INLINE
	public: Interpreter GetInterpreter(); // NO_INLINE
	private: List<CallInfo> callStack;
	private: Int32 callStackTop;
	public: static const Int32 DefaultMaxCallDepth;
	private: Int32 _maxCallDepth = DefaultMaxCallDepth;
	private: static const Int32 MaxStackSlots;
	private: IntrinsicSet _intrinsicSet = nullptr; // what intrinsics this VM has
	private: Boolean _intrinsicSetChosen = Boolean(false); // false: IntrinsicSet.Default, as of Reset
	private: Dictionary<Value, Value> _intrinsics; // _intrinsicSet's name -> FuncRef table
	private: Value _intrinsicsMap; // the `intrinsics` map for this VM, built lazily
	private: Int32 _markSlot = -1;
	public: Int32 PC;
	public: FuncDef CurrentFunction;
	public: Boolean IsRunning;
	public: Int32 BaseIndex;
	public: Value Error;
	public: Int64 CyclesExecuted;
	public: Int64 MemoryLimit = 0;
	public: Int64 MemoryUsed;
	private: Int64 _internedBytes = 0;
	private: Boolean _memoryExceeded = Boolean(false);
	private: Boolean _safePointYield = Boolean(false);
	public: Boolean ExitRequested;
	public: Int32 ExitCode;
	private: Boolean _errorStackPending = Boolean(false);
	private: Globals _globals;
	private: Int64 _globalsId;

	// callStack is indexed by execution depth: callStack[0] is always @main's execution
	// context (globals live here), callStack[1] is the first user function call, etc.
	// callStackTop is the index of the next free slot (== current depth + 1).
	// Invariant: callStackTop >= 1 during all execution (set up in Reset).
	// Both callStack and the register stack (stack/names) start small and grow
	// by doubling as needed; see GrowCallStack and EnsureFrame.

	// Maximum call depth (number of call frames, including @main's).  Calls
	// past this raise "Call stack overflow".  Hosts may change this (via
	// SetMaxCallDepth); it is mainly a guard against runaway recursion, which
	// is a common beginner bug.

	// Hard backstop on the register stack size, in slots.  The call-depth limit
	// is what normally stops runaway recursion; this just keeps the register
	// stack from growing without bound (or overflowing Int32 when doubling).

	// GC mark-callback slot, for unregistering.

	// Execution state (persistent across RunSteps calls)

	// Total instructions this VM has executed since Reset: in Run, and in any
	// nested RunFunction.  Run(maxCycles) can stop before using its whole slice
	// (a yield, a pending intrinsic, or the end of the program), so a host that
	// time-slices or budgets scripts should read this before and after a Run
	// rather than assume the full slice was used.  The count is kept at the
	// exits of the run loop, so it costs nothing per instruction.

	// Memory limit for this VM, in estimated bytes (see GCManager's byte
	// accounting), or 0 for no limit.  It is checked at each garbage
	// collection; a VM found over it stops with an "out of memory" runtime
	// error.  So that a limit is checked in time, a running VM with a limit
	// stops at a safe point to collect once it has allocated about the rest of
	// its limit (but at least an eighth of it) since the last collection; Run
	// does that collection itself.  A new limit takes effect at the next Run.

	// Estimated bytes this VM was using as of the last garbage collection: what
	// is reachable from its registers, call frames, globals and so on, except
	// for objects some other VM (or a host root) reached first.  Interned
	// (short) strings are counted as of the last full collection.  Cleared by
	// Reset, and set again by the next collection.

	// The interned-string part of MemoryUsed, as of the last full collection.

	// Set by a collection that found this VM over MemoryLimit; the error is
	// raised when the VM next reaches a safe point in Run (see RaiseOutOfMemory).

	// True when `yielding` was set only to stop RunInner at the next
	// instruction so that Run can collect garbage or raise an out-of-memory
	// error there -- not because the script yielded.  Run clears both and
	// carries on.  Anything that really yields clears this (see RequestYield).

	// Set by the `exit` intrinsic: this run has asked its host to shut down,
	// and with what result code.  Per-VM rather than a host-side static because
	// a process can have several interpreters running at once -- a REPL driving
	// a child program, say -- and only the machine whose code called `exit` is
	// exiting.  Whoever drives that VM decides what exiting means for it: the
	// top-level host ends the process, while a host running a child program
	// just notes that the program is over.  Cleared by Reset, so each program
	// starts out not exiting.

	// True when a runtime error has been raised but its stack trace has not
	// yet been attached.  Errors are often raised mid-instruction, before VM
	// state (PC, CurrentFunction) has been saved; the stack trace is therefore
	// built later, at the next SaveState, when that state is accurate.

	// The global namespace.  This is the ONE place a global lives: there is no
	// register copy, no second tier, and no REPL-versus-not distinction.  It
	// outlives any individual compilation, so a REPL line, a chained program, or
	// an embedded interpreter all keep the same object (see notes/GLOBALS.md).
	// The reference is on the VM rather than only on the Interpreter on purpose:
	// a function compiled by interpreter A but called from VM B resolves its
	// globals in B, which is what makes seeding a child interpreter from a parent
	// work.  Normally the owning Interpreter hands one in at Reset; a standalone
	// VM makes its own.

	// _globals.Id(), kept alongside so the per-access cache guard in GlobalSlot is
	// a bare field compare rather than a walk out to the Globals object.  Must be
	// updated everywhere _globals is.  Zero is never a valid Id, so a VM with no
	// namespace can never validate a stale FuncDef cache.

	public: Globals GetGlobals();

	// Run in someone else's global namespace from here on.  Takes effect at once,
	// mid-run included: nothing caches a global anywhere.  The caller keeps
	// ownership of both namespaces -- this does not Release the outgoing one.
	// Compiled code does cache name -> slot resolutions, but those are guarded by
	// the namespace's Id, so switching here invalidates every one of them at a
	// stroke; the next global access re-resolves against the new table.
	public: void SetGlobals(Globals globals);

	// The built-in type maps this VM's code sees: its program's own copies (see
	// CoreIntrinsics.ListTypeIn and PerProgram.cs), so changes a script makes to
	// `list`, `string`, etc. stay within that program.  Switching namespaces with
	// SetGlobals switches type maps along with the variables.  A VM with no
	// namespace at all (between SetGlobals(null) and its next Reset) falls back
	// to the shared templates, so that `isa` still works there.
	public: Value ListType();

	public: Value StringType();

	public: Value MapType();

	public: Value NumberType();

	public: Value FunctionType();

	public: Value ErrorType();

	// The `intrinsics` map: name -> funcref for every intrinsic this VM has,
	// in the order of its IntrinsicSet, frozen.  It lists exactly what this
	// VM's code can reach by name.
	public: Value IntrinsicsMap();

	// Give this VM the intrinsics it should have (see IntrinsicSet).  This
	// freezes the set.  Pass null to go back to the default: every registered
	// intrinsic, as of each Reset.  Takes effect at once, though normally a
	// host calls it before Reset.
	public: void SetIntrinsics(IntrinsicSet set);

	// The intrinsics this VM has (null until its first Reset, if not set).
	public: IntrinsicSet GetIntrinsics();

	private: void SetIntrinsicSet(IntrinsicSet set);
	private: Value pendingSelf;
	private: Value pendingSuper;
	private: bool hasPendingContext;
	private: NativeCallbackDelegate _pendingCallback = nullptr;
	private: FuncDef _pendingCallee = nullptr; // callee FuncDef, for reconstructing Context (param names)
	private: Int32 _pendingCalleeBase = 0; // base index for reconstructing Context
	private: Int32 _pendingArgCount = 0; // arg count for reconstructing Context
	private: Int32 _pendingResultIndex = 0; // absolute stack index for result (and partial result)
	private: Boolean _hasPendingManualCall = Boolean(false);
	private: Int32 _pendingManualCallDepth = 0; // callStackTop value after the push
	public: Value ManualCallResult = Value::Null; // return value of the manually-pushed call
	private: Boolean _pendingOwnsSavedState = Boolean(false);
	private: List<PendingCallState> _pendingCallStack;
	private: Int32 _nativeFrameTop = 0;
	private: Int32 _nativeCallStackTop = 0;
	private: Boolean _pushedCallDone = Boolean(false);
	private: Int32 _runFunctionDepth = 0;
	public: bool yielding = Boolean(false);

	// Pending self/super for method calls, set by METHFIND/SETSELF,
	// consumed by the next CALL instruction

	// Pending intrinsic continuation: when an intrinsic returns done=false,
	// we store the state here so Run can re-invoke it on the next call.
	// The partial result value is stored in stack[_pendingResultIndex].

	// Support for manually-pushed calls (used by the import intrinsic, and by
	// RunFunction).  When _hasPendingManualCall is true, Run() skips callback
	// re-invocation and runs RunInner so the pushed function can execute first.

	// True when the current pending continuation (_pendingCallback) owns an
	// entry on _pendingCallStack: the state that was current when its first call
	// went pending.  Used by Run() to decide whether completing that
	// continuation should pop and restore that outer state.
	// Stack of outer pending-call states, one per pending intrinsic still
	// waiting to complete, so a pending intrinsic nested inside another (an
	// import that imports another module, or a `wait` inside an imported module)
	// doesn't clobber the outer one's continuation.  Pushed by
	// InvokeNativeCallback when an intrinsic's first call goes pending; popped
	// by Run() when that intrinsic's continuation completes.  See
	// PendingCallState.

	// Top of the register stack currently in use by an active native (intrinsic)
	// callback: calleeBase + callee.MaxRegs, set for the duration of each
	// InvokeNativeCallback.  A re-entrant call made from inside a native callback
	// (see RunFunction) must place its frame above this so it doesn't clobber
	// the intrinsic's own argument/working registers.  Zero when no native
	// callback is on the C++ stack.
	// ...and the callStackTop when that callback was entered, for PushCall.

	// Set by PushCall when the call it was asked to make finished on the spot
	// (the callee was itself an intrinsic), with the result already in
	// ManualCallResult.  InvokeNativeCallback then re-invokes the calling
	// intrinsic at once instead of treating its not-done result as pending.

	// How many RunFunction calls are currently driving script code.  While this
	// is nonzero, the host is blocked waiting for a result, so there is no
	// "later" in which to resume an intrinsic that goes pending (wait, exec,
	// import) or to come back after a yield; both are runtime errors instead.

	// Set by the "yield" intrinsic; host app can check and clear this.
	// To make the VM yield, an intrinsic should call RequestYield rather than set
	// this directly, so the yield can't be mistaken for an internal safe-point
	// stop (see _safePointYield) that happened in the same instruction.

	// Yield: stop at the next instruction and return to the host.
	public: void RequestYield();

	// Ask the running VM on this thread (if any) to stop at its next
	// instruction, so that Run can act at a safe point -- collect garbage, or
	// raise an out-of-memory error.  Unlike a yield, Run then resumes the slice.
	// (GCManager.NoteAlloc calls this when a collection is due.)
	public: static void RequestSafePoint();

	private: void StopForSafePoint();

	// How much more this VM may allocate before Run should collect and check
	// its memory limit: the rest of the limit, but at least an eighth of it, so
	// a script running close to its limit doesn't collect every few
	// instructions.  (So between checks, its live data plus new garbage can
	// reach about 1.125 times its limit.)
	private: Int64 MemoryHeadroom();

	// Stop with an out-of-memory runtime error.  Call only between
	// instructions, outside RunInner.
	private: void RaiseOutOfMemory();
	private: std::chrono::steady_clock::time_point _startTime;
	private: uint64_t _startTicks = 0;   // (mach_absolute_time, on Apple)

	// Wall-clock start time, set in Reset(), used by the "time" intrinsic and
	// by Run's time limit.  On Apple platforms the C++ build reads
	// mach_absolute_time (about 4 ns, vs. 16 for steady_clock, which on macOS
	// reads the same clock), since a time-limited Run reads it after every
	// intrinsic call.
	// OFI: skip that read after intrinsics marked constant-time (abs, len, ...),
	// whose cost doesn't depend on their input; it matters most where the clock
	// is slower (e.g. Linux, ~20 ns).

	public: double ElapsedTime();
	private: thread_local static VM _activeVM;

	// Thread-local active VM: set during Run(), so value operations
	// (like list_push) can report errors via the VM.
	public: static VM ActiveVM();

	public: Int32 StackSize();
	
	public: List<Value> GetStack();
	
	public: List<Value> GetNames();

	public: Int32 CallStackDepth();

	public: Int32 GetMaxCallDepth();

	// Set the maximum call depth.  The limit is checked only when the call
	// stack must grow, so if it already has more slots than the new limit
	// allows, drop the unused ones above that (never any in use).
	public: void SetMaxCallDepth(Int32 depth);

	public: Value GetStackValue(Int32 index);

	public: Value GetStackName(Int32 index);

	public: CallInfo GetCallStackFrame(Int32 index);

	public: String FindShortName(Value v);

	// stackSlots and callSlots are the *initial* sizes of the register stack and
	// call stack; both grow as needed (the call stack up to the max call depth).
	// The defaults are small, so a VM costs little memory until it needs more
	// (a VM parked waiting on I/O, say); growing is cheap, and rare.
	public: VMStorage(Int32 stackSlots=256, Int32 callSlots=16);

	private: void InitVM(Int32 stackSlots, Int32 callSlots);

	private: void CleanupVM();
	public: ~VMStorage() { CleanupVM(); }
	public: operator void*() { return this; }
	// Allows passing ctx.vm (VMStorage&) where void* vm is expected (e.g. to_string,
	// string_insert, etc.) without explicit casts at every call site.

	// GC mark callback responsible for protecting our stack, names, and
	// intrinsics from collection.
	public: static void MarkRoots(object user_data);

	// Mark a function's compile-time constants (used by the GC root scan).
	// Recursion into nested-function templates happens via GCFunction.MarkChildren.
	private: void MarkFuncConstants(FuncDef func);

	// Push a manually-constructed call to a set of compiled functions (used by import).
	// The first function in importFunctions is treated as @main for the pushed call.
	// After this returns, the VM will run that function before re-invoking the pending
	// intrinsic callback.  The function's return value is placed in ManualCallResult.
	// intrinsicCalleeBase is ctx.baseIndex from the calling intrinsic.
	public: void ManuallyPushCall(Int32 intrinsicCalleeBase, FuncDef importMain);

	// Call a MiniScript function value from inside an intrinsic, asynchronously.
	// This is how an intrinsic that takes a callback (a sort key, a map/filter
	// helper, an event handler) calls it.  PushCall pushes a call to funcRef
	// with the given arguments, above the calling intrinsic's own frame; the
	// intrinsic then returns a not-done result, and once the callee returns, the
	// intrinsic is re-invoked (with that partial result) and finds the callee's
	// return value in ManualCallResult.  It may then push another call (once per
	// list element, say) or finish.  The callee runs as ordinary script code:
	// it may yield, wait, or import, and its instructions count against the
	// host's time slice.
	// Unlike ManuallyPushCall, this takes any function value -- closures keep
	// their outer variables -- with arguments (missing ones take the callee's
	// defaults), and works whatever the calling intrinsic's own parameter
	// count.  If self is given, the callee runs as a method on it: self is
	// bound, and super is too.  When super is not given, it is found as a
	// dot-call would: the __isa of whichever map in self's __isa chain
	// (starting with self itself) holds funcRef.  If
	// funcRef is an intrinsic, it is simply called, and the calling intrinsic
	// re-invoked at once with its result.
	// Push only one call per invocation, and always return not-done after
	// pushing.  Returns true if the call is under way (or already done); false
	// if it could not be made, in which case a runtime error has been raised.
	// Calls made inside RunFunction cannot be resumed, so there a pushed call
	// becomes a runtime error when the intrinsic returns not-done.
	public: Boolean PushCall(Value funcRef, List<Value> args);

	public: Boolean PushCall(Value funcRef, List<Value> args, Value selfVal);

	public: Boolean PushCall(Value funcRef, List<Value> args, Value selfVal, Value superVal);

	// Like PushCall, but call the method `methodName` of obj, found exactly as a
	// dot-call (obj.methodName(args)) finds it: up obj's __isa chain, or in the
	// type map for a list, string, number, or plain map.  self and super are
	// bound accordingly.  If the member is not a function, it is not called;
	// its value is the result, as in script.
	public: Boolean PushMethodCall(Value obj, String methodName, List<Value> args);

	// Find the super that a dot-call on obj would bind for the method funcRef:
	// the __isa of the map, in obj's __isa chain (starting with obj itself),
	// that holds funcRef.  Funcrefs are compared by identity, which is right
	// for one fetched from the object or its class.  If funcRef is not found
	// there, treat it as a method on obj itself, and return obj.__isa.
	private: Value SuperForMethod(Value obj, Value funcRef);

	// Check that PushCall is being called where it can work: from inside an
	// intrinsic, and not a second time in the same invocation.
	private: Boolean CanPushCall();

	// The body of PushCall/PushMethodCall.  defaultSuper says whether a null
	// superVal (with a self) should be found by SuperForMethod; PushMethodCall
	// passes false, since its lookup has already found the right super (which
	// may be null, e.g. for a method from a type map).
	private: Boolean PushCallWithContext(Value funcRef, List<Value> args, Value selfVal, Value superVal, Boolean defaultSuper);

	// Set a variable by name in the current frame's locals VarMap.
	// Matches the runtime behavior of user code "locals[varName] = value":
	// if varName is already a named register, the value lands there directly;
	// otherwise a plain map entry is created and LookupVariable will find it.
	// At the top level there is no special case: the current frame's locals map
	// simply IS the globals map (see GetCurrentLocalVarMap).
	public: void SetVar(String varName, Value value);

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
	// The run-to-completion stop condition reuses the same manual-call sentinel
	// the import path uses: RETURN halts RunInner as soon as callStackTop falls
	// back to our pushed frame's caller depth.  Arguments are bound positionally;
	// extra args raise an error, missing args take the callee's parameter
	// defaults.  Returns the callee's result, or Value.Null on error (with the
	// error surfaced on the outer run so RunUntilDone reports it).
	// An *intrinsic* funcref (@rnd, @abs, @str) is a function reference like any
	// other, and a host that takes a callback -- list.apply, Matrix.ofSize's
	// function form -- has no way to know it was handed one.  Such a callee has
	// no bytecode, so it takes the short path below: bind the arguments, invoke
	// the native callback, return what it gives back.
	public: Value RunFunction(Value funcRef, List<Value> args);

	public: void Reset(List<FuncDef> allFunctions);

	// Reset to run allFunctions in the given global namespace.  Pass null to keep
	// whatever namespace this VM already has (making one if it has none), which is
	// what a REPL wants: every line is a new @main over the same globals.  A host
	// chaining to a new program hands the outgoing interpreter's Globals to the
	// incoming VM, and the variables in it simply carry over -- there is nothing to
	// gather off registers and nothing to rebind, because globals were never in
	// registers to begin with.
	public: void Reset(List<FuncDef> allFunctions, Globals globals);

	public: void Stop();

	// Stop the VM, recording that its code asked the host to exit and with what
	// result code.  This is what the `exit` intrinsic calls; see ExitRequested
	// above for why the state belongs to the VM rather than to the host.
	public: void RequestExit(Int32 resultCode);

	// Forget a previous exit request, so a host that carries on after the
	// program exited (e.g. into a REPL, with -i) isn't told to exit again.
	public: void ClearExitRequest();

	// Stop the VM with a runtime error described by a string message.
	// Creates an error Value and stores it in Error.  The stack trace is
	// attached later (see FinalizeErrorStackTrace), once VM state has been
	// saved and accurately reflects the failing instruction.
	public: void RaiseRuntimeError(String message);

	// Same, formatting the message from a format string and one value, so that
	// callers (some of them inline, and compiled where StringUtils is not
	// visible) need not do it themselves.
	public: void RaiseRuntimeError(String format, Value arg);

	// Attach a stack trace to a pending runtime error.  Called from SaveState,
	// so that PC and CurrentFunction reflect the instruction that failed.
	private: void FinalizeErrorStackTrace();

	// Stop the VM with a pre-built error value (e.g. an uncaught user error).
	public: void RaiseRuntimeError(Value error);
	// Exact-match overload for bare string literals.  Value(const char*) is
	// implicit, so a call like RaiseRuntimeError("boom") could otherwise convert
	// the literal to EITHER String or Value (both overloads above) and be
	// ambiguous in C++.  An exact const char* match beats both user-defined
	// conversions, so this disambiguates without weakening Value's ctor.  It
	// simply forwards to the String (message) form.  (In C# there is no
	// ambiguity, since string IS String, so this overload is C++-only.)
	public: void RaiseRuntimeError(const char* message) { RaiseRuntimeError(String(message)); }

	// Return the current call stack as a Value (frozen list of strings), or
	// Value.Null if there is no active function.  Guarded wrapper around
	// BuildStackTrace used by the stack-trace hook and value_current_stack_trace.
	public: Value CurrentStackTrace();

	// Build a complete runtime error *value* (runtime __isa + an accurate stack
	// trace) without stopping the VM.  This is the non-halting counterpart to
	// RaiseRuntimeError: core value operations (e.g. operator*) use it to return
	// an error as a value that propagates normally and only terminates the program
	// if the caller misuses it.  The stack trace is attached by ErrorTypes.RuntimeError
	// itself (via value_current_stack_trace), so this just delegates.
	public: Value MakeRuntimeError(String message);

	// Called when user code silently ignored an error value and then tried
	// to use it in an operation that doesn't tolerate errors.
	// Returns IntrinsicResult.Null for convenience.
	public: IntrinsicResult RaiseUncaughtError(Value error);

	// Print the current error to stdout (useful for debug/standalone use).
	// Returns false if there is no error.
	public: bool ReportRuntimeError();

	// Build and return the current call stack as a frozen list of strings,
	// innermost (most recent) frame first.  Each entry has the form
	// "{file} line {lineNum}".  PC is the saved program counter at the
	// point of the call (typically vm.PC - 1 at the call site).
	public: Value BuildStackTrace();

	// Collect every function reachable from @main, by walking constant pools
	// for funcref templates.  Used for disassembly and debug output.
	public: List<FuncDef> GetFunctions();

	private: static void CollectFunctions(FuncDef func, List<FuncDef> outList);

	// Helper for argument processing (FUNCTION_CALLS.md steps 1-3):
	// Process ARG instructions, validate argument count, and set up parameter registers.
	// Returns the PC after the CALL instruction, or -1 on error.
	// Check whether pendingSelf should be injected as the first parameter.
	// Returns 1 if the callee's first param is named "self" and we have pending context, else 0.
	private: Int32 SelfParamOffset(const FuncDef& callee);

	private: Int32 ProcessArguments(Int32 argCount, Int32 selfParam, Int32 startPC, Int32 callerBase, Int32 calleeBase, const FuncDef& callee, const List<UInt32>& code);

	// Apply pending self/super context to a callee's frame, if any.
	// Called after SetupCallFrame to populate the callee's self/super registers.
	private: void ApplyPendingContext(Int32 calleeBase, const FuncDef& callee);

	// Helper for call setup (FUNCTION_CALLS.md steps 4-6):
	// Initialize remaining parameters with defaults and clear callee's registers.
	// Note: Parameters start at r1 (r0 is reserved for return value)
	// selfParam is 1 if pendingSelf was injected as the first arg, else 0.
	private: void SetupCallFrame(Int32 argCount, Int32 selfParam, Int32 calleeBase, const FuncDef& callee);

	// Auto-invoke a zero-arg funcref (used by LOADC and CALLIFREF).
	// Resolves the funcref, then either:
	//   - Native callback (done):    stores result, returns -1.
	//   - Native callback (pending): stores pending state, returns -2.
	//   - User function: pushes CallInfo and sets up callee frame, returns 0
	//     and sets calleeOut to the callee FuncDef.  Caller must switch its
	//     local execution state (pc, baseIndex, curFunc, etc.).
	// On error, calls RaiseRuntimeError and returns -1.
	private: Int32 AutoInvokeFuncRef(Value funcRefVal, Int32 resultReg, Int32 returnPC, Int32 baseIndex, FuncDef currentFunc, FuncDef* calleeOut);

	// An intrinsic never swallows an error silently.  Unless a parameter is
	// declared to accept one (Intrinsic.AddParam), an error passed to it means
	// the intrinsic does not run at all: the call evaluates to that error, or
	// terminates if the intrinsic affects state.  This returns the first such
	// error among the arguments in place at calleeBase, or null if there is none.
	private: Value RefusedErrorArg(const FuncDef& callee, Int32 calleeBase);

	// Erase the register names over count registers starting at baseIndex.
	private: void ClearNames(Int32 baseIndex, Int32 count);

	// Undo a manual call that a native callback pushed (ManuallyPushCall or
	// PushCall), if it pushed one, restoring the caller's execution state; and
	// restore the manual-call fields the push overwrote -- which, inside
	// RunFunction, include its own sentinel.  Used when the call must not go
	// ahead after all (see InvokeNativeCallback).
	private: void UndoManualPush(Int32 callStackTopBefore, Boolean outerHasManual, Int32 outerManualDepth, Value outerManualResult);

	// Invoke a native callback and handle the result.  If done, writes the
	// result to stack[absoluteResultIndex] and returns true.  If not done,
	// stores the pending state for re-invocation and returns false.
	private: bool InvokeNativeCallback(const NativeCallbackDelegate& callback, const FuncDef& callee, Int32 calleeBase, Int32 argCount, const IntrinsicResult& partialResult, Int32 absoluteResultIndex);

	public: Value Execute(FuncDef entry);

	public: Value Execute(FuncDef entry, UInt32 maxCycles);

	// Run the program for at most maxCycles instructions (0: no limit) and, if
	// maxSeconds > 0, for at most about that much time.  It also stops early at a
	// yield, an intrinsic that goes pending, an error, or the end of the program;
	// CyclesExecuted says how many instructions it ran.
	// The time limit counts everything this Run does, including time spent in
	// intrinsics, so a slice of expensive built-in calls (sort, split, a slow
	// host intrinsic) ends on time just like a slice of plain instructions.  The
	// clock is read after each intrinsic call and every TimeCheckInterval
	// instructions; the run stops at the next instruction boundary, so it can
	// overrun by up to one intrinsic call (which can't be interrupted) or one
	// interval of plain instructions.  Without a time limit, Run reads no clock.
	// Unlike maxCycles, a time limit makes where a slice ends nondeterministic.
	public: Value Run(UInt32 maxCycles=0, double maxSeconds=0);
	private: static const UInt32 TimeCheckInterval;

	// How many instructions a time-limited run executes between clock reads
	// (besides the read after each intrinsic call).  At a few ns per instruction
	// this is a few tens of microseconds, making the clock read's cost negligible.

	// deadline: the ElapsedTime() at which to stop, or 0 for no time limit.
	private: Value RunInner(UInt32 maxCycles, double deadline);

	// Verify that the callee frame [baseIndex, baseIndex + neededRegs) fits within
	// the register stack.  Returns true if OK; on overflow, raises a runtime error
	// and returns false.  Callers MUST bail out (without writing into the frame)
	// when this returns false, since RaiseRuntimeError does not stop the current
	// opcode handler on its own.
	// If the frame doesn't fit, the register stack is grown (by doubling).  That
	// reallocates its storage, so any Span/pointer into it -- notably RunInner's
	// localStack -- is stale afterward and must be re-derived (SwitchFrame or
	// RefreshLocalStack).  Code that holds the stack List plus indices, such as
	// VarMaps and intrinsic Contexts, is unaffected, since the List object itself
	// is grown in place.
	private: bool EnsureFrame(Int32 baseIndex, UInt16 neededRegs);

	// Grow the register stack (and its parallel names list) to at least
	// neededSlots, by doubling.  Returns true if OK; if that would exceed
	// MaxStackSlots, raises a runtime error and returns false.
	private: bool GrowStack(Int32 neededSlots);

	// Make room for one more frame on the call stack (called only when
	// callStackTop == callStack.Count), growing it by doubling, up to
	// the max call depth.  Returns true if OK; at the limit, raises a runtime error
	// and returns false.
	private: bool GrowCallStack();

	// Tell the VM that `map` has just been given a property setter.
	// Rarely needed.  A setter stored by script is noticed by IDXSET below, one
	// stored natively by Value.MapSet, and one that arrives in a host dictionary
	// as the map is born (GCMap.SeedOrder).  What is left is a host that writes
	// into a dictionary it has *already* wrapped as a map, going behind the
	// map's back: that is seen by none of the three, and must be declared here
	// or the setter will never fire.
	public: void NoteSetterDefined(Value map);

	// Tell the VM that `key` has been removed from a map.  Only the keys that
	// can change a setter lookup matter, so this is a no-op for everything else.
	// Nothing clears the removed-from map's own -1: see GCMap._setterStatus.
	public: void NoteKeyRemoved(Value key);

	// True if `map` or anything along its __isa chain holds a property setter.
	// Walking stops at the first map that answers for the rest of the chain: a
	// -1 (this map holds a setter) or a stamp equal to the current generation
	// (this map and everything above it were already found clean).  When the
	// answer comes out clean, every map walked is stamped, so the chain settles
	// after one walk and stays settled until some setter or __isa link moves.
	// The stamping pass is separate because the verdict is not known until the
	// walk ends, and chains are short enough (usually one or two links) that
	// re-walking beats allocating somewhere to remember them.
	private: static Boolean ChainHasSetter(Value map);

	// True if setting `newIsa` as the __isa of `target` would make `target`
	// reachable from itself along the __isa chain.  Such a chain has no valid
	// meaning: inheritance lookups would never terminate on their own, and only
	// the depth limit in Lookup/ISA keeps them bounded.  So the assignment that
	// would close the loop is refused (see IDXSET_rA_rB_rC).  A chain already
	// deeper than the limit counts as a cycle for the same reason: past that
	// depth, lookups no longer see the whole chain anyway.
	private: static Boolean WouldFormIsaCycle(Value target, Value newIsa);

	// Ordering comparisons (<, <=, >, >=) are defined only between two numbers
	// or two strings; anything else yields a type error value.
	private: static Boolean CanOrder(Value a, Value b);

	private: Value OrderTypeError(Value a, Value b);

	// Check a numeric index into a list or string, which may count back from
	// the end.  An index outside it raises an Index Error (terminating, like Key
	// Not Found in a map: hasIndex can always prevent it) and returns false.
	private: Boolean CheckListIndex(Value list, Value key);

	private: Boolean CheckStringIndex(Value str, Value key);
	private: static const Int32 MemberMissing; // not found; a runtime error was raised
	private: static const Int32 MemberMethod; // from the container or its type; self = container
	private: static const Int32 MemberField; // an error's own field; no call context
	private: static const Int32 MemberElement; // numeric index into a list or string

	// Results of LookupMember, saying what call context the value found implies.

	// Dot-access lookup (container.key), shared by METHFIND and INDEX (@x.foo):
	// an error's own fields, then the container itself with __isa inheritance,
	// then its type map, then a numeric index into a list or string.  On failure,
	// raises a runtime error and yields null.  superVal is the __isa of the map
	// the key was found in, when it was found in a map.
	private: Int32 LookupMember(Value container, Value key, Value* result, Value* superVal);
	void SwitchFrame(const FuncDef& currentFunc, Int32 baseIndex, FuncDefStorage* &curFuncRaw, Int32 &codeCount, UInt32* &curCode, Value* &curConstants, Value* &localStack);

	// Switch all frame-local execution state to the given function.

	// ── Global-reference resolution (GLOADC / GLOADV / GSTORE) ────────────────
	// The cold half of a global access.  The function's cached slot indices were
	// resolved against some other namespace (or none yet), so re-resolve the whole
	// table and hand back the one slot the instruction asked for.  Resolving the
	// table wholesale rather than one entry at a time is what lets the hot path be
	// a single Id compare; see notes/GLOBALS.md section 4.3.
	// This runs about once per function per namespace: adding a slot never
	// invalidates an existing one, so Id changes only when the VM is pointed at a
	// different Globals object altogether.
	private: Int32 ResolveGlobalRef(FuncDef func, Int32 refIdx);

	// Can this frame reach a free name's global slot directly, or does something
	// in front of globals have to be searched first?
	// LookupVariable's order is locals map, then outer map, then globals.  A frame
	// skips straight to globals when it has no dynamically-created locals map, and
	// no enclosing scope other than the global namespace itself.  Both are the
	// common case: the locals map is built only if something asks for `locals`,
	// captures a closure, or binds a name through SetVar (which `import` does),
	// and a function defined at top level captures the globals map as its outer
	// scope, which is the very thing we are about to look in.
	// A false here is not a wrong answer, just a slower one -- the caller falls
	// back to LookupVariable, which handles every case.
	private: Boolean GlobalFastPath();

	// A global reference whose slot is unassigned: either the name has never been
	// bound, or it was removed.  Intrinsics deliberately do not occupy slots (so
	// `globals.indexes` does not list 150 built-ins), so this is where they are
	// found -- one never-taken branch on the hot path, and the same cost as the
	// intrinsic step of LookupVariable when it is taken.
	private: Value GlobalMiss(FuncDef func, Int32 refIdx);

	// The `globals` map: an ordinary map whose entire storage is this VM's global
	// namespace, and the same object the `globals` intrinsic returns.  There is no
	// caching and no mode switch -- the map is created once with the Globals it
	// views and lives as long as it does.
	// The "VarMap" in the name is now historical; it is kept because embedding
	// hosts call it.  To carry globals from one program to the next, hand
	// GetGlobals() (not this) to the new VM's Reset.
	public: Value GetGlobalsVarMap();

	// Get or create a VarMap for the current call frame's local variables.
	// callStack[callStackTop-1] is always the current execution-context frame
	// (callStackTop >= 1 is guaranteed since @main's frame is always at callStack[0]).
	private: Value GetCurrentLocalVarMap(Int32 baseIndex, UInt16 maxRegs);

	private: void SaveState(Int32 pc, Int32 baseIndex, FuncDef currentFunc);

	public: Value LookupParamByName(String varName);

	private: Value LookupVariable(Value varName);
}; // end of class VMStorage

// VM state
struct VM {
	friend class VMStorage;
	protected: std::shared_ptr<VMStorage> storage;
  public:
	VM(std::shared_ptr<VMStorage> stor) : storage(stor) {}
	VM() : storage(nullptr) {}
	VM(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const VM& inst) { return inst.storage == nullptr; }
	private: VMStorage* get() const;

	public: Boolean DebugMode() const;
	public: void set_DebugMode(Boolean _v) const;
	private: List<Value>& stack() const;
	private: void set_stack(List<Value> _v) const;
	private: List<Value>& names() const; // Variable names parallel to stack (null if unnamed)
	private: void set_names(List<Value> _v) const; // Variable names parallel to stack (null if unnamed)

	// Reference to the Interpreter that owns this VM (may be null if VM is used standalone).
	// (Note that in C++, this is a raw pointer to the InterpreterStorage, due to annoying
	// circular-header-dependency issues.)  The same Get/Set interface works on both C#/C++.
	public: void SetInterpreter(Interpreter interp) const; // NO_INLINE
	public: void SetInterpreter(InterpreterStorage* p) { get()->interpreter = p; }
	public: operator void*() { return storage.get(); }
	// Allows passing a VM where void* vm is expected, same as VMStorage.
	public: Interpreter GetInterpreter() const; // NO_INLINE
	private: List<CallInfo>& callStack() const;
	private: void set_callStack(List<CallInfo> _v) const;
	private: Int32 callStackTop() const;
	private: void set_callStackTop(Int32 _v) const;
	public: Int32 DefaultMaxCallDepth() const;
	private: Int32 _maxCallDepth() const;
	private: void set__maxCallDepth(Int32 _v) const;
	private: Int32 MaxStackSlots() const;
	private: IntrinsicSet& _intrinsicSet() const; // what intrinsics this VM has
	private: void set__intrinsicSet(IntrinsicSet _v) const; // what intrinsics this VM has
	private: Boolean _intrinsicSetChosen() const; // false: IntrinsicSet.Default, as of Reset
	private: void set__intrinsicSetChosen(Boolean _v) const; // false: IntrinsicSet.Default, as of Reset
	private: Dictionary<Value, Value>& _intrinsics() const; // _intrinsicSet's name -> FuncRef table
	private: void set__intrinsics(Dictionary<Value, Value> _v) const; // _intrinsicSet's name -> FuncRef table
	private: Value _intrinsicsMap() const; // the `intrinsics` map for this VM, built lazily
	private: void set__intrinsicsMap(Value _v) const; // the `intrinsics` map for this VM, built lazily
	private: Int32 _markSlot() const;
	private: void set__markSlot(Int32 _v) const;
	public: Int32 PC() const;
	public: void set_PC(Int32 _v) const;
	public: FuncDef& CurrentFunction() const;
	public: void set_CurrentFunction(FuncDef _v) const;
	public: Boolean IsRunning() const;
	public: void set_IsRunning(Boolean _v) const;
	public: Int32 BaseIndex() const;
	public: void set_BaseIndex(Int32 _v) const;
	public: Value Error() const;
	public: void set_Error(Value _v) const;
	public: Int64 CyclesExecuted() const;
	public: void set_CyclesExecuted(Int64 _v) const;
	public: Int64 MemoryLimit() const;
	public: void set_MemoryLimit(Int64 _v) const;
	public: Int64 MemoryUsed() const;
	public: void set_MemoryUsed(Int64 _v) const;
	private: Int64 _internedBytes() const;
	private: void set__internedBytes(Int64 _v) const;
	private: Boolean _memoryExceeded() const;
	private: void set__memoryExceeded(Boolean _v) const;
	private: Boolean _safePointYield() const;
	private: void set__safePointYield(Boolean _v) const;
	public: Boolean ExitRequested() const;
	public: void set_ExitRequested(Boolean _v) const;
	public: Int32 ExitCode() const;
	public: void set_ExitCode(Int32 _v) const;
	private: Boolean _errorStackPending() const;
	private: void set__errorStackPending(Boolean _v) const;
	private: Globals& _globals() const;
	private: void set__globals(Globals _v) const;
	private: Int64 _globalsId() const;
	private: void set__globalsId(Int64 _v) const;

	// callStack is indexed by execution depth: callStack[0] is always @main's execution
	// context (globals live here), callStack[1] is the first user function call, etc.
	// callStackTop is the index of the next free slot (== current depth + 1).
	// Invariant: callStackTop >= 1 during all execution (set up in Reset).
	// Both callStack and the register stack (stack/names) start small and grow
	// by doubling as needed; see GrowCallStack and EnsureFrame.

	// Maximum call depth (number of call frames, including @main's).  Calls
	// past this raise "Call stack overflow".  Hosts may change this (via
	// SetMaxCallDepth); it is mainly a guard against runaway recursion, which
	// is a common beginner bug.

	// Hard backstop on the register stack size, in slots.  The call-depth limit
	// is what normally stops runaway recursion; this just keeps the register
	// stack from growing without bound (or overflowing Int32 when doubling).

	// GC mark-callback slot, for unregistering.

	// Execution state (persistent across RunSteps calls)

	// Total instructions this VM has executed since Reset: in Run, and in any
	// nested RunFunction.  Run(maxCycles) can stop before using its whole slice
	// (a yield, a pending intrinsic, or the end of the program), so a host that
	// time-slices or budgets scripts should read this before and after a Run
	// rather than assume the full slice was used.  The count is kept at the
	// exits of the run loop, so it costs nothing per instruction.

	// Memory limit for this VM, in estimated bytes (see GCManager's byte
	// accounting), or 0 for no limit.  It is checked at each garbage
	// collection; a VM found over it stops with an "out of memory" runtime
	// error.  So that a limit is checked in time, a running VM with a limit
	// stops at a safe point to collect once it has allocated about the rest of
	// its limit (but at least an eighth of it) since the last collection; Run
	// does that collection itself.  A new limit takes effect at the next Run.

	// Estimated bytes this VM was using as of the last garbage collection: what
	// is reachable from its registers, call frames, globals and so on, except
	// for objects some other VM (or a host root) reached first.  Interned
	// (short) strings are counted as of the last full collection.  Cleared by
	// Reset, and set again by the next collection.

	// The interned-string part of MemoryUsed, as of the last full collection.

	// Set by a collection that found this VM over MemoryLimit; the error is
	// raised when the VM next reaches a safe point in Run (see RaiseOutOfMemory).

	// True when `yielding` was set only to stop RunInner at the next
	// instruction so that Run can collect garbage or raise an out-of-memory
	// error there -- not because the script yielded.  Run clears both and
	// carries on.  Anything that really yields clears this (see RequestYield).

	// Set by the `exit` intrinsic: this run has asked its host to shut down,
	// and with what result code.  Per-VM rather than a host-side static because
	// a process can have several interpreters running at once -- a REPL driving
	// a child program, say -- and only the machine whose code called `exit` is
	// exiting.  Whoever drives that VM decides what exiting means for it: the
	// top-level host ends the process, while a host running a child program
	// just notes that the program is over.  Cleared by Reset, so each program
	// starts out not exiting.

	// True when a runtime error has been raised but its stack trace has not
	// yet been attached.  Errors are often raised mid-instruction, before VM
	// state (PC, CurrentFunction) has been saved; the stack trace is therefore
	// built later, at the next SaveState, when that state is accurate.

	// The global namespace.  This is the ONE place a global lives: there is no
	// register copy, no second tier, and no REPL-versus-not distinction.  It
	// outlives any individual compilation, so a REPL line, a chained program, or
	// an embedded interpreter all keep the same object (see notes/GLOBALS.md).
	// The reference is on the VM rather than only on the Interpreter on purpose:
	// a function compiled by interpreter A but called from VM B resolves its
	// globals in B, which is what makes seeding a child interpreter from a parent
	// work.  Normally the owning Interpreter hands one in at Reset; a standalone
	// VM makes its own.

	// _globals.Id(), kept alongside so the per-access cache guard in GlobalSlot is
	// a bare field compare rather than a walk out to the Globals object.  Must be
	// updated everywhere _globals is.  Zero is never a valid Id, so a VM with no
	// namespace can never validate a stale FuncDef cache.

	public: inline Globals GetGlobals() const;

	// Run in someone else's global namespace from here on.  Takes effect at once,
	// mid-run included: nothing caches a global anywhere.  The caller keeps
	// ownership of both namespaces -- this does not Release the outgoing one.
	// Compiled code does cache name -> slot resolutions, but those are guarded by
	// the namespace's Id, so switching here invalidates every one of them at a
	// stroke; the next global access re-resolves against the new table.
	public: inline void SetGlobals(Globals globals) const;

	// The built-in type maps this VM's code sees: its program's own copies (see
	// CoreIntrinsics.ListTypeIn and PerProgram.cs), so changes a script makes to
	// `list`, `string`, etc. stay within that program.  Switching namespaces with
	// SetGlobals switches type maps along with the variables.  A VM with no
	// namespace at all (between SetGlobals(null) and its next Reset) falls back
	// to the shared templates, so that `isa` still works there.
	public: inline Value ListType() const;

	public: inline Value StringType() const;

	public: inline Value MapType() const;

	public: inline Value NumberType() const;

	public: inline Value FunctionType() const;

	public: inline Value ErrorType() const;

	// The `intrinsics` map: name -> funcref for every intrinsic this VM has,
	// in the order of its IntrinsicSet, frozen.  It lists exactly what this
	// VM's code can reach by name.
	public: inline Value IntrinsicsMap() const;

	// Give this VM the intrinsics it should have (see IntrinsicSet).  This
	// freezes the set.  Pass null to go back to the default: every registered
	// intrinsic, as of each Reset.  Takes effect at once, though normally a
	// host calls it before Reset.
	public: inline void SetIntrinsics(IntrinsicSet set) const;

	// The intrinsics this VM has (null until its first Reset, if not set).
	public: inline IntrinsicSet GetIntrinsics() const;

	private: inline void SetIntrinsicSet(IntrinsicSet set) const;
	private: Value pendingSelf() const;
	private: void set_pendingSelf(Value _v) const;
	private: Value pendingSuper() const;
	private: void set_pendingSuper(Value _v) const;
	private: bool hasPendingContext() const;
	private: void set_hasPendingContext(bool _v) const;
	private: NativeCallbackDelegate& _pendingCallback() const;
	private: void set__pendingCallback(NativeCallbackDelegate _v) const;
	private: FuncDef& _pendingCallee() const; // callee FuncDef, for reconstructing Context (param names)
	private: void set__pendingCallee(FuncDef _v) const; // callee FuncDef, for reconstructing Context (param names)
	private: Int32 _pendingCalleeBase() const; // base index for reconstructing Context
	private: void set__pendingCalleeBase(Int32 _v) const; // base index for reconstructing Context
	private: Int32 _pendingArgCount() const; // arg count for reconstructing Context
	private: void set__pendingArgCount(Int32 _v) const; // arg count for reconstructing Context
	private: Int32 _pendingResultIndex() const; // absolute stack index for result (and partial result)
	private: void set__pendingResultIndex(Int32 _v) const; // absolute stack index for result (and partial result)
	private: Boolean _hasPendingManualCall() const;
	private: void set__hasPendingManualCall(Boolean _v) const;
	private: Int32 _pendingManualCallDepth() const; // callStackTop value after the push
	private: void set__pendingManualCallDepth(Int32 _v) const; // callStackTop value after the push
	public: Value ManualCallResult() const; // return value of the manually-pushed call
	public: void set_ManualCallResult(Value _v) const; // return value of the manually-pushed call
	private: Boolean _pendingOwnsSavedState() const;
	private: void set__pendingOwnsSavedState(Boolean _v) const;
	private: List<PendingCallState>& _pendingCallStack() const;
	private: void set__pendingCallStack(List<PendingCallState> _v) const;
	private: Int32 _nativeFrameTop() const;
	private: void set__nativeFrameTop(Int32 _v) const;
	private: Int32 _nativeCallStackTop() const;
	private: void set__nativeCallStackTop(Int32 _v) const;
	private: Boolean _pushedCallDone() const;
	private: void set__pushedCallDone(Boolean _v) const;
	private: Int32 _runFunctionDepth() const;
	private: void set__runFunctionDepth(Int32 _v) const;
	public: bool yielding() const;
	public: void set_yielding(bool _v) const;

	// Pending self/super for method calls, set by METHFIND/SETSELF,
	// consumed by the next CALL instruction

	// Pending intrinsic continuation: when an intrinsic returns done=false,
	// we store the state here so Run can re-invoke it on the next call.
	// The partial result value is stored in stack[_pendingResultIndex].

	// Support for manually-pushed calls (used by the import intrinsic, and by
	// RunFunction).  When _hasPendingManualCall is true, Run() skips callback
	// re-invocation and runs RunInner so the pushed function can execute first.

	// True when the current pending continuation (_pendingCallback) owns an
	// entry on _pendingCallStack: the state that was current when its first call
	// went pending.  Used by Run() to decide whether completing that
	// continuation should pop and restore that outer state.
	// Stack of outer pending-call states, one per pending intrinsic still
	// waiting to complete, so a pending intrinsic nested inside another (an
	// import that imports another module, or a `wait` inside an imported module)
	// doesn't clobber the outer one's continuation.  Pushed by
	// InvokeNativeCallback when an intrinsic's first call goes pending; popped
	// by Run() when that intrinsic's continuation completes.  See
	// PendingCallState.

	// Top of the register stack currently in use by an active native (intrinsic)
	// callback: calleeBase + callee.MaxRegs, set for the duration of each
	// InvokeNativeCallback.  A re-entrant call made from inside a native callback
	// (see RunFunction) must place its frame above this so it doesn't clobber
	// the intrinsic's own argument/working registers.  Zero when no native
	// callback is on the C++ stack.
	// ...and the callStackTop when that callback was entered, for PushCall.

	// Set by PushCall when the call it was asked to make finished on the spot
	// (the callee was itself an intrinsic), with the result already in
	// ManualCallResult.  InvokeNativeCallback then re-invokes the calling
	// intrinsic at once instead of treating its not-done result as pending.

	// How many RunFunction calls are currently driving script code.  While this
	// is nonzero, the host is blocked waiting for a result, so there is no
	// "later" in which to resume an intrinsic that goes pending (wait, exec,
	// import) or to come back after a yield; both are runtime errors instead.

	// Set by the "yield" intrinsic; host app can check and clear this.
	// To make the VM yield, an intrinsic should call RequestYield rather than set
	// this directly, so the yield can't be mistaken for an internal safe-point
	// stop (see _safePointYield) that happened in the same instruction.

	// Yield: stop at the next instruction and return to the host.
	public: inline void RequestYield() const;

	// Ask the running VM on this thread (if any) to stop at its next
	// instruction, so that Run can act at a safe point -- collect garbage, or
	// raise an out-of-memory error.  Unlike a yield, Run then resumes the slice.
	// (GCManager.NoteAlloc calls this when a collection is due.)
	public: static void RequestSafePoint() { return VMStorage::RequestSafePoint(); }

	private: inline void StopForSafePoint() const;

	// How much more this VM may allocate before Run should collect and check
	// its memory limit: the rest of the limit, but at least an eighth of it, so
	// a script running close to its limit doesn't collect every few
	// instructions.  (So between checks, its live data plus new garbage can
	// reach about 1.125 times its limit.)
	private: inline Int64 MemoryHeadroom() const;

	// Stop with an out-of-memory runtime error.  Call only between
	// instructions, outside RunInner.
	private: inline void RaiseOutOfMemory() const;

	// Wall-clock start time, set in Reset(), used by the "time" intrinsic and
	// by Run's time limit.  On Apple platforms the C++ build reads
	// mach_absolute_time (about 4 ns, vs. 16 for steady_clock, which on macOS
	// reads the same clock), since a time-limited Run reads it after every
	// intrinsic call.
	// OFI: skip that read after intrinsics marked constant-time (abs, len, ...),
	// whose cost doesn't depend on their input; it matters most where the clock
	// is slower (e.g. Linux, ~20 ns).

	public: inline double ElapsedTime() const;
	private: VM& _activeVM() const;
	private: void set__activeVM(VM _v) const;

	// Thread-local active VM: set during Run(), so value operations
	// (like list_push) can report errors via the VM.
	public: static VM ActiveVM() { return VMStorage::ActiveVM(); }

	public: inline Int32 StackSize() const;
	
	public: inline List<Value> GetStack() const;
	
	public: inline List<Value> GetNames() const;

	public: inline Int32 CallStackDepth() const;

	public: inline Int32 GetMaxCallDepth() const;

	// Set the maximum call depth.  The limit is checked only when the call
	// stack must grow, so if it already has more slots than the new limit
	// allows, drop the unused ones above that (never any in use).
	public: inline void SetMaxCallDepth(Int32 depth) const;

	public: inline Value GetStackValue(Int32 index) const;

	public: inline Value GetStackName(Int32 index) const;

	public: inline CallInfo GetCallStackFrame(Int32 index) const;

	public: inline String FindShortName(Value v) const;

	// stackSlots and callSlots are the *initial* sizes of the register stack and
	// call stack; both grow as needed (the call stack up to the max call depth).
	// The defaults are small, so a VM costs little memory until it needs more
	// (a VM parked waiting on I/O, say); growing is cheap, and rare.
	public: static VM New(Int32 stackSlots=256, Int32 callSlots=16) {
		return VM(std::make_shared<VMStorage>(stackSlots, callSlots));
	}

	private: inline void InitVM(Int32 stackSlots, Int32 callSlots) const;

	private: inline void CleanupVM() const;

	// GC mark callback responsible for protecting our stack, names, and
	// intrinsics from collection.
	public: static void MarkRoots(object user_data) { return VMStorage::MarkRoots(user_data); }

	// Mark a function's compile-time constants (used by the GC root scan).
	// Recursion into nested-function templates happens via GCFunction.MarkChildren.
	private: inline void MarkFuncConstants(FuncDef func) const;

	// Push a manually-constructed call to a set of compiled functions (used by import).
	// The first function in importFunctions is treated as @main for the pushed call.
	// After this returns, the VM will run that function before re-invoking the pending
	// intrinsic callback.  The function's return value is placed in ManualCallResult.
	// intrinsicCalleeBase is ctx.baseIndex from the calling intrinsic.
	public: inline void ManuallyPushCall(Int32 intrinsicCalleeBase, FuncDef importMain) const;

	// Call a MiniScript function value from inside an intrinsic, asynchronously.
	// This is how an intrinsic that takes a callback (a sort key, a map/filter
	// helper, an event handler) calls it.  PushCall pushes a call to funcRef
	// with the given arguments, above the calling intrinsic's own frame; the
	// intrinsic then returns a not-done result, and once the callee returns, the
	// intrinsic is re-invoked (with that partial result) and finds the callee's
	// return value in ManualCallResult.  It may then push another call (once per
	// list element, say) or finish.  The callee runs as ordinary script code:
	// it may yield, wait, or import, and its instructions count against the
	// host's time slice.
	// Unlike ManuallyPushCall, this takes any function value -- closures keep
	// their outer variables -- with arguments (missing ones take the callee's
	// defaults), and works whatever the calling intrinsic's own parameter
	// count.  If self is given, the callee runs as a method on it: self is
	// bound, and super is too.  When super is not given, it is found as a
	// dot-call would: the __isa of whichever map in self's __isa chain
	// (starting with self itself) holds funcRef.  If
	// funcRef is an intrinsic, it is simply called, and the calling intrinsic
	// re-invoked at once with its result.
	// Push only one call per invocation, and always return not-done after
	// pushing.  Returns true if the call is under way (or already done); false
	// if it could not be made, in which case a runtime error has been raised.
	// Calls made inside RunFunction cannot be resumed, so there a pushed call
	// becomes a runtime error when the intrinsic returns not-done.
	public: inline Boolean PushCall(Value funcRef, List<Value> args) const;

	public: inline Boolean PushCall(Value funcRef, List<Value> args, Value selfVal) const;

	public: inline Boolean PushCall(Value funcRef, List<Value> args, Value selfVal, Value superVal) const;

	// Like PushCall, but call the method `methodName` of obj, found exactly as a
	// dot-call (obj.methodName(args)) finds it: up obj's __isa chain, or in the
	// type map for a list, string, number, or plain map.  self and super are
	// bound accordingly.  If the member is not a function, it is not called;
	// its value is the result, as in script.
	public: inline Boolean PushMethodCall(Value obj, String methodName, List<Value> args) const;

	// Find the super that a dot-call on obj would bind for the method funcRef:
	// the __isa of the map, in obj's __isa chain (starting with obj itself),
	// that holds funcRef.  Funcrefs are compared by identity, which is right
	// for one fetched from the object or its class.  If funcRef is not found
	// there, treat it as a method on obj itself, and return obj.__isa.
	private: inline Value SuperForMethod(Value obj, Value funcRef) const;

	// Check that PushCall is being called where it can work: from inside an
	// intrinsic, and not a second time in the same invocation.
	private: inline Boolean CanPushCall() const;

	// The body of PushCall/PushMethodCall.  defaultSuper says whether a null
	// superVal (with a self) should be found by SuperForMethod; PushMethodCall
	// passes false, since its lookup has already found the right super (which
	// may be null, e.g. for a method from a type map).
	private: inline Boolean PushCallWithContext(Value funcRef, List<Value> args, Value selfVal, Value superVal, Boolean defaultSuper) const;

	// Set a variable by name in the current frame's locals VarMap.
	// Matches the runtime behavior of user code "locals[varName] = value":
	// if varName is already a named register, the value lands there directly;
	// otherwise a plain map entry is created and LookupVariable will find it.
	// At the top level there is no special case: the current frame's locals map
	// simply IS the globals map (see GetCurrentLocalVarMap).
	public: inline void SetVar(String varName, Value value) const;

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
	// The run-to-completion stop condition reuses the same manual-call sentinel
	// the import path uses: RETURN halts RunInner as soon as callStackTop falls
	// back to our pushed frame's caller depth.  Arguments are bound positionally;
	// extra args raise an error, missing args take the callee's parameter
	// defaults.  Returns the callee's result, or Value.Null on error (with the
	// error surfaced on the outer run so RunUntilDone reports it).
	// An *intrinsic* funcref (@rnd, @abs, @str) is a function reference like any
	// other, and a host that takes a callback -- list.apply, Matrix.ofSize's
	// function form -- has no way to know it was handed one.  Such a callee has
	// no bytecode, so it takes the short path below: bind the arguments, invoke
	// the native callback, return what it gives back.
	public: inline Value RunFunction(Value funcRef, List<Value> args) const;

	public: inline void Reset(List<FuncDef> allFunctions) const;

	// Reset to run allFunctions in the given global namespace.  Pass null to keep
	// whatever namespace this VM already has (making one if it has none), which is
	// what a REPL wants: every line is a new @main over the same globals.  A host
	// chaining to a new program hands the outgoing interpreter's Globals to the
	// incoming VM, and the variables in it simply carry over -- there is nothing to
	// gather off registers and nothing to rebind, because globals were never in
	// registers to begin with.
	public: inline void Reset(List<FuncDef> allFunctions, Globals globals) const;

	public: inline void Stop() const;

	// Stop the VM, recording that its code asked the host to exit and with what
	// result code.  This is what the `exit` intrinsic calls; see ExitRequested
	// above for why the state belongs to the VM rather than to the host.
	public: inline void RequestExit(Int32 resultCode) const;

	// Forget a previous exit request, so a host that carries on after the
	// program exited (e.g. into a REPL, with -i) isn't told to exit again.
	public: inline void ClearExitRequest() const;

	// Stop the VM with a runtime error described by a string message.
	// Creates an error Value and stores it in Error.  The stack trace is
	// attached later (see FinalizeErrorStackTrace), once VM state has been
	// saved and accurately reflects the failing instruction.
	public: inline void RaiseRuntimeError(String message) const;

	// Same, formatting the message from a format string and one value, so that
	// callers (some of them inline, and compiled where StringUtils is not
	// visible) need not do it themselves.
	public: inline void RaiseRuntimeError(String format, Value arg) const;

	// Attach a stack trace to a pending runtime error.  Called from SaveState,
	// so that PC and CurrentFunction reflect the instruction that failed.
	private: inline void FinalizeErrorStackTrace() const;

	// Stop the VM with a pre-built error value (e.g. an uncaught user error).
	public: inline void RaiseRuntimeError(Value error) const;

	// Return the current call stack as a Value (frozen list of strings), or
	// Value.Null if there is no active function.  Guarded wrapper around
	// BuildStackTrace used by the stack-trace hook and value_current_stack_trace.
	public: inline Value CurrentStackTrace() const;

	// Build a complete runtime error *value* (runtime __isa + an accurate stack
	// trace) without stopping the VM.  This is the non-halting counterpart to
	// RaiseRuntimeError: core value operations (e.g. operator*) use it to return
	// an error as a value that propagates normally and only terminates the program
	// if the caller misuses it.  The stack trace is attached by ErrorTypes.RuntimeError
	// itself (via value_current_stack_trace), so this just delegates.
	public: inline Value MakeRuntimeError(String message) const;

	// Called when user code silently ignored an error value and then tried
	// to use it in an operation that doesn't tolerate errors.
	// Returns IntrinsicResult.Null for convenience.
	public: inline IntrinsicResult RaiseUncaughtError(Value error) const;

	// Print the current error to stdout (useful for debug/standalone use).
	// Returns false if there is no error.
	public: inline bool ReportRuntimeError() const;

	// Build and return the current call stack as a frozen list of strings,
	// innermost (most recent) frame first.  Each entry has the form
	// "{file} line {lineNum}".  PC is the saved program counter at the
	// point of the call (typically vm.PC - 1 at the call site).
	public: inline Value BuildStackTrace() const;

	// Collect every function reachable from @main, by walking constant pools
	// for funcref templates.  Used for disassembly and debug output.
	public: inline List<FuncDef> GetFunctions() const;

	private: static void CollectFunctions(FuncDef func, List<FuncDef> outList) { return VMStorage::CollectFunctions(func, outList); }

	// Helper for argument processing (FUNCTION_CALLS.md steps 1-3):
	// Process ARG instructions, validate argument count, and set up parameter registers.
	// Returns the PC after the CALL instruction, or -1 on error.
	// Check whether pendingSelf should be injected as the first parameter.
	// Returns 1 if the callee's first param is named "self" and we have pending context, else 0.
	private: inline Int32 SelfParamOffset(const FuncDef& callee) const;

	private: inline Int32 ProcessArguments(Int32 argCount, Int32 selfParam, Int32 startPC, Int32 callerBase, Int32 calleeBase, const FuncDef& callee, const List<UInt32>& code) const;

	// Apply pending self/super context to a callee's frame, if any.
	// Called after SetupCallFrame to populate the callee's self/super registers.
	private: inline void ApplyPendingContext(Int32 calleeBase, const FuncDef& callee) const;

	// Helper for call setup (FUNCTION_CALLS.md steps 4-6):
	// Initialize remaining parameters with defaults and clear callee's registers.
	// Note: Parameters start at r1 (r0 is reserved for return value)
	// selfParam is 1 if pendingSelf was injected as the first arg, else 0.
	private: inline void SetupCallFrame(Int32 argCount, Int32 selfParam, Int32 calleeBase, const FuncDef& callee) const;

	// Auto-invoke a zero-arg funcref (used by LOADC and CALLIFREF).
	// Resolves the funcref, then either:
	//   - Native callback (done):    stores result, returns -1.
	//   - Native callback (pending): stores pending state, returns -2.
	//   - User function: pushes CallInfo and sets up callee frame, returns 0
	//     and sets calleeOut to the callee FuncDef.  Caller must switch its
	//     local execution state (pc, baseIndex, curFunc, etc.).
	// On error, calls RaiseRuntimeError and returns -1.
	private: inline Int32 AutoInvokeFuncRef(Value funcRefVal, Int32 resultReg, Int32 returnPC, Int32 baseIndex, FuncDef currentFunc, FuncDef* calleeOut) const;

	// An intrinsic never swallows an error silently.  Unless a parameter is
	// declared to accept one (Intrinsic.AddParam), an error passed to it means
	// the intrinsic does not run at all: the call evaluates to that error, or
	// terminates if the intrinsic affects state.  This returns the first such
	// error among the arguments in place at calleeBase, or null if there is none.
	private: inline Value RefusedErrorArg(const FuncDef& callee, Int32 calleeBase) const;

	// Erase the register names over count registers starting at baseIndex.
	private: inline void ClearNames(Int32 baseIndex, Int32 count) const;

	// Undo a manual call that a native callback pushed (ManuallyPushCall or
	// PushCall), if it pushed one, restoring the caller's execution state; and
	// restore the manual-call fields the push overwrote -- which, inside
	// RunFunction, include its own sentinel.  Used when the call must not go
	// ahead after all (see InvokeNativeCallback).
	private: inline void UndoManualPush(Int32 callStackTopBefore, Boolean outerHasManual, Int32 outerManualDepth, Value outerManualResult) const;

	// Invoke a native callback and handle the result.  If done, writes the
	// result to stack[absoluteResultIndex] and returns true.  If not done,
	// stores the pending state for re-invocation and returns false.
	private: inline bool InvokeNativeCallback(const NativeCallbackDelegate& callback, const FuncDef& callee, Int32 calleeBase, Int32 argCount, const IntrinsicResult& partialResult, Int32 absoluteResultIndex) const;

	public: inline Value Execute(FuncDef entry) const;

	public: inline Value Execute(FuncDef entry, UInt32 maxCycles) const;

	// Run the program for at most maxCycles instructions (0: no limit) and, if
	// maxSeconds > 0, for at most about that much time.  It also stops early at a
	// yield, an intrinsic that goes pending, an error, or the end of the program;
	// CyclesExecuted says how many instructions it ran.
	// The time limit counts everything this Run does, including time spent in
	// intrinsics, so a slice of expensive built-in calls (sort, split, a slow
	// host intrinsic) ends on time just like a slice of plain instructions.  The
	// clock is read after each intrinsic call and every TimeCheckInterval
	// instructions; the run stops at the next instruction boundary, so it can
	// overrun by up to one intrinsic call (which can't be interrupted) or one
	// interval of plain instructions.  Without a time limit, Run reads no clock.
	// Unlike maxCycles, a time limit makes where a slice ends nondeterministic.
	public: inline Value Run(UInt32 maxCycles=0, double maxSeconds=0) const;
	private: UInt32 TimeCheckInterval() const;

	// How many instructions a time-limited run executes between clock reads
	// (besides the read after each intrinsic call).  At a few ns per instruction
	// this is a few tens of microseconds, making the clock read's cost negligible.

	// deadline: the ElapsedTime() at which to stop, or 0 for no time limit.
	private: inline Value RunInner(UInt32 maxCycles, double deadline) const;

	// Verify that the callee frame [baseIndex, baseIndex + neededRegs) fits within
	// the register stack.  Returns true if OK; on overflow, raises a runtime error
	// and returns false.  Callers MUST bail out (without writing into the frame)
	// when this returns false, since RaiseRuntimeError does not stop the current
	// opcode handler on its own.
	// If the frame doesn't fit, the register stack is grown (by doubling).  That
	// reallocates its storage, so any Span/pointer into it -- notably RunInner's
	// localStack -- is stale afterward and must be re-derived (SwitchFrame or
	// RefreshLocalStack).  Code that holds the stack List plus indices, such as
	// VarMaps and intrinsic Contexts, is unaffected, since the List object itself
	// is grown in place.
	private: inline bool EnsureFrame(Int32 baseIndex, UInt16 neededRegs) const;

	// Grow the register stack (and its parallel names list) to at least
	// neededSlots, by doubling.  Returns true if OK; if that would exceed
	// MaxStackSlots, raises a runtime error and returns false.
	private: inline bool GrowStack(Int32 neededSlots) const;

	// Make room for one more frame on the call stack (called only when
	// callStackTop == callStack.Count), growing it by doubling, up to
	// the max call depth.  Returns true if OK; at the limit, raises a runtime error
	// and returns false.
	private: inline bool GrowCallStack() const;

	// Tell the VM that `map` has just been given a property setter.
	// Rarely needed.  A setter stored by script is noticed by IDXSET below, one
	// stored natively by Value.MapSet, and one that arrives in a host dictionary
	// as the map is born (GCMap.SeedOrder).  What is left is a host that writes
	// into a dictionary it has *already* wrapped as a map, going behind the
	// map's back: that is seen by none of the three, and must be declared here
	// or the setter will never fire.
	public: inline void NoteSetterDefined(Value map) const;

	// Tell the VM that `key` has been removed from a map.  Only the keys that
	// can change a setter lookup matter, so this is a no-op for everything else.
	// Nothing clears the removed-from map's own -1: see GCMap._setterStatus.
	public: inline void NoteKeyRemoved(Value key) const;

	// True if `map` or anything along its __isa chain holds a property setter.
	// Walking stops at the first map that answers for the rest of the chain: a
	// -1 (this map holds a setter) or a stamp equal to the current generation
	// (this map and everything above it were already found clean).  When the
	// answer comes out clean, every map walked is stamped, so the chain settles
	// after one walk and stays settled until some setter or __isa link moves.
	// The stamping pass is separate because the verdict is not known until the
	// walk ends, and chains are short enough (usually one or two links) that
	// re-walking beats allocating somewhere to remember them.
	private: static Boolean ChainHasSetter(Value map) { return VMStorage::ChainHasSetter(map); }

	// True if setting `newIsa` as the __isa of `target` would make `target`
	// reachable from itself along the __isa chain.  Such a chain has no valid
	// meaning: inheritance lookups would never terminate on their own, and only
	// the depth limit in Lookup/ISA keeps them bounded.  So the assignment that
	// would close the loop is refused (see IDXSET_rA_rB_rC).  A chain already
	// deeper than the limit counts as a cycle for the same reason: past that
	// depth, lookups no longer see the whole chain anyway.
	private: static Boolean WouldFormIsaCycle(Value target, Value newIsa) { return VMStorage::WouldFormIsaCycle(target, newIsa); }

	// Ordering comparisons (<, <=, >, >=) are defined only between two numbers
	// or two strings; anything else yields a type error value.
	private: static Boolean CanOrder(Value a, Value b) { return VMStorage::CanOrder(a, b); }

	private: inline Value OrderTypeError(Value a, Value b) const;

	// Check a numeric index into a list or string, which may count back from
	// the end.  An index outside it raises an Index Error (terminating, like Key
	// Not Found in a map: hasIndex can always prevent it) and returns false.
	private: inline Boolean CheckListIndex(Value list, Value key) const;

	private: inline Boolean CheckStringIndex(Value str, Value key) const;
	private: Int32 MemberMissing() const; // not found; a runtime error was raised
	private: Int32 MemberMethod() const; // from the container or its type; self = container
	private: Int32 MemberField() const; // an error's own field; no call context
	private: Int32 MemberElement() const; // numeric index into a list or string

	// Results of LookupMember, saying what call context the value found implies.

	// Dot-access lookup (container.key), shared by METHFIND and INDEX (@x.foo):
	// an error's own fields, then the container itself with __isa inheritance,
	// then its type map, then a numeric index into a list or string.  On failure,
	// raises a runtime error and yields null.  superVal is the __isa of the map
	// the key was found in, when it was found in a map.
	private: inline Int32 LookupMember(Value container, Value key, Value* result, Value* superVal) const;

	// Switch all frame-local execution state to the given function.

	// ── Global-reference resolution (GLOADC / GLOADV / GSTORE) ────────────────
	// The cold half of a global access.  The function's cached slot indices were
	// resolved against some other namespace (or none yet), so re-resolve the whole
	// table and hand back the one slot the instruction asked for.  Resolving the
	// table wholesale rather than one entry at a time is what lets the hot path be
	// a single Id compare; see notes/GLOBALS.md section 4.3.
	// This runs about once per function per namespace: adding a slot never
	// invalidates an existing one, so Id changes only when the VM is pointed at a
	// different Globals object altogether.
	private: inline Int32 ResolveGlobalRef(FuncDef func, Int32 refIdx) const;

	// Can this frame reach a free name's global slot directly, or does something
	// in front of globals have to be searched first?
	// LookupVariable's order is locals map, then outer map, then globals.  A frame
	// skips straight to globals when it has no dynamically-created locals map, and
	// no enclosing scope other than the global namespace itself.  Both are the
	// common case: the locals map is built only if something asks for `locals`,
	// captures a closure, or binds a name through SetVar (which `import` does),
	// and a function defined at top level captures the globals map as its outer
	// scope, which is the very thing we are about to look in.
	// A false here is not a wrong answer, just a slower one -- the caller falls
	// back to LookupVariable, which handles every case.
	private: inline Boolean GlobalFastPath() const;

	// A global reference whose slot is unassigned: either the name has never been
	// bound, or it was removed.  Intrinsics deliberately do not occupy slots (so
	// `globals.indexes` does not list 150 built-ins), so this is where they are
	// found -- one never-taken branch on the hot path, and the same cost as the
	// intrinsic step of LookupVariable when it is taken.
	private: inline Value GlobalMiss(FuncDef func, Int32 refIdx) const;

	// The `globals` map: an ordinary map whose entire storage is this VM's global
	// namespace, and the same object the `globals` intrinsic returns.  There is no
	// caching and no mode switch -- the map is created once with the Globals it
	// views and lives as long as it does.
	// The "VarMap" in the name is now historical; it is kept because embedding
	// hosts call it.  To carry globals from one program to the next, hand
	// GetGlobals() (not this) to the new VM's Reset.
	public: inline Value GetGlobalsVarMap() const;

	// Get or create a VarMap for the current call frame's local variables.
	// callStack[callStackTop-1] is always the current execution-context frame
	// (callStackTop >= 1 is guaranteed since @main's frame is always at callStack[0]).
	private: inline Value GetCurrentLocalVarMap(Int32 baseIndex, UInt16 maxRegs) const;

	private: inline void SaveState(Int32 pc, Int32 baseIndex, FuncDef currentFunc) const;

	public: inline Value LookupParamByName(String varName) const;

	private: inline Value LookupVariable(Value varName) const;
}; // end of struct VM

// INLINE METHODS

inline VMStorage* VM::get() const { return static_cast<VMStorage*>(storage.get()); }
inline Boolean VM::DebugMode() const { return get()->DebugMode; }
inline void VM::set_DebugMode(Boolean _v) const { get()->DebugMode = _v; }
inline List<Value>& VM::stack() const { return get()->stack; }
inline void VM::set_stack(List<Value> _v) const { get()->stack = _v; }
inline List<Value>& VM::names() const { return get()->names; } // Variable names parallel to stack (null if unnamed)
inline void VM::set_names(List<Value> _v) const { get()->names = _v; } // Variable names parallel to stack (null if unnamed)
inline List<CallInfo>& VM::callStack() const { return get()->callStack; }
inline void VM::set_callStack(List<CallInfo> _v) const { get()->callStack = _v; }
inline Int32 VM::callStackTop() const { return get()->callStackTop; }
inline void VM::set_callStackTop(Int32 _v) const { get()->callStackTop = _v; }
inline Int32 VM::DefaultMaxCallDepth() const { return get()->DefaultMaxCallDepth; }
inline Int32 VM::_maxCallDepth() const { return get()->_maxCallDepth; }
inline void VM::set__maxCallDepth(Int32 _v) const { get()->_maxCallDepth = _v; }
inline Int32 VM::MaxStackSlots() const { return get()->MaxStackSlots; }
inline IntrinsicSet& VM::_intrinsicSet() const { return get()->_intrinsicSet; } // what intrinsics this VM has
inline void VM::set__intrinsicSet(IntrinsicSet _v) const { get()->_intrinsicSet = _v; } // what intrinsics this VM has
inline Boolean VM::_intrinsicSetChosen() const { return get()->_intrinsicSetChosen; } // false: IntrinsicSet.Default, as of Reset
inline void VM::set__intrinsicSetChosen(Boolean _v) const { get()->_intrinsicSetChosen = _v; } // false: IntrinsicSet.Default, as of Reset
inline Dictionary<Value, Value>& VM::_intrinsics() const { return get()->_intrinsics; } // _intrinsicSet's name -> FuncRef table
inline void VM::set__intrinsics(Dictionary<Value, Value> _v) const { get()->_intrinsics = _v; } // _intrinsicSet's name -> FuncRef table
inline Value VM::_intrinsicsMap() const { return get()->_intrinsicsMap; } // the `intrinsics` map for this VM, built lazily
inline void VM::set__intrinsicsMap(Value _v) const { get()->_intrinsicsMap = _v; } // the `intrinsics` map for this VM, built lazily
inline Int32 VM::_markSlot() const { return get()->_markSlot; }
inline void VM::set__markSlot(Int32 _v) const { get()->_markSlot = _v; }
inline Int32 VM::PC() const { return get()->PC; }
inline void VM::set_PC(Int32 _v) const { get()->PC = _v; }
inline FuncDef& VM::CurrentFunction() const { return get()->CurrentFunction; }
inline void VM::set_CurrentFunction(FuncDef _v) const { get()->CurrentFunction = _v; }
inline Boolean VM::IsRunning() const { return get()->IsRunning; }
inline void VM::set_IsRunning(Boolean _v) const { get()->IsRunning = _v; }
inline Int32 VM::BaseIndex() const { return get()->BaseIndex; }
inline void VM::set_BaseIndex(Int32 _v) const { get()->BaseIndex = _v; }
inline Value VM::Error() const { return get()->Error; }
inline void VM::set_Error(Value _v) const { get()->Error = _v; }
inline Int64 VM::CyclesExecuted() const { return get()->CyclesExecuted; }
inline void VM::set_CyclesExecuted(Int64 _v) const { get()->CyclesExecuted = _v; }
inline Int64 VM::MemoryLimit() const { return get()->MemoryLimit; }
inline void VM::set_MemoryLimit(Int64 _v) const { get()->MemoryLimit = _v; }
inline Int64 VM::MemoryUsed() const { return get()->MemoryUsed; }
inline void VM::set_MemoryUsed(Int64 _v) const { get()->MemoryUsed = _v; }
inline Int64 VM::_internedBytes() const { return get()->_internedBytes; }
inline void VM::set__internedBytes(Int64 _v) const { get()->_internedBytes = _v; }
inline Boolean VM::_memoryExceeded() const { return get()->_memoryExceeded; }
inline void VM::set__memoryExceeded(Boolean _v) const { get()->_memoryExceeded = _v; }
inline Boolean VM::_safePointYield() const { return get()->_safePointYield; }
inline void VM::set__safePointYield(Boolean _v) const { get()->_safePointYield = _v; }
inline Boolean VM::ExitRequested() const { return get()->ExitRequested; }
inline void VM::set_ExitRequested(Boolean _v) const { get()->ExitRequested = _v; }
inline Int32 VM::ExitCode() const { return get()->ExitCode; }
inline void VM::set_ExitCode(Int32 _v) const { get()->ExitCode = _v; }
inline Boolean VM::_errorStackPending() const { return get()->_errorStackPending; }
inline void VM::set__errorStackPending(Boolean _v) const { get()->_errorStackPending = _v; }
inline Globals& VM::_globals() const { return get()->_globals; }
inline void VM::set__globals(Globals _v) const { get()->_globals = _v; }
inline Int64 VM::_globalsId() const { return get()->_globalsId; }
inline void VM::set__globalsId(Int64 _v) const { get()->_globalsId = _v; }
inline Globals VM::GetGlobals() const { return get()->GetGlobals(); }
inline void VM::SetGlobals(Globals globals) const { return get()->SetGlobals(globals); }
inline Value VM::ListType() const { return get()->ListType(); }
inline Value VM::StringType() const { return get()->StringType(); }
inline Value VM::MapType() const { return get()->MapType(); }
inline Value VM::NumberType() const { return get()->NumberType(); }
inline Value VM::FunctionType() const { return get()->FunctionType(); }
inline Value VM::ErrorType() const { return get()->ErrorType(); }
inline Value VM::IntrinsicsMap() const { return get()->IntrinsicsMap(); }
inline void VM::SetIntrinsics(IntrinsicSet set) const { return get()->SetIntrinsics(set); }
inline IntrinsicSet VM::GetIntrinsics() const { return get()->GetIntrinsics(); }
inline void VM::SetIntrinsicSet(IntrinsicSet set) const { return get()->SetIntrinsicSet(set); }
inline Value VM::pendingSelf() const { return get()->pendingSelf; }
inline void VM::set_pendingSelf(Value _v) const { get()->pendingSelf = _v; }
inline Value VM::pendingSuper() const { return get()->pendingSuper; }
inline void VM::set_pendingSuper(Value _v) const { get()->pendingSuper = _v; }
inline bool VM::hasPendingContext() const { return get()->hasPendingContext; }
inline void VM::set_hasPendingContext(bool _v) const { get()->hasPendingContext = _v; }
inline NativeCallbackDelegate& VM::_pendingCallback() const { return get()->_pendingCallback; }
inline void VM::set__pendingCallback(NativeCallbackDelegate _v) const { get()->_pendingCallback = _v; }
inline FuncDef& VM::_pendingCallee() const { return get()->_pendingCallee; } // callee FuncDef, for reconstructing Context (param names)
inline void VM::set__pendingCallee(FuncDef _v) const { get()->_pendingCallee = _v; } // callee FuncDef, for reconstructing Context (param names)
inline Int32 VM::_pendingCalleeBase() const { return get()->_pendingCalleeBase; } // base index for reconstructing Context
inline void VM::set__pendingCalleeBase(Int32 _v) const { get()->_pendingCalleeBase = _v; } // base index for reconstructing Context
inline Int32 VM::_pendingArgCount() const { return get()->_pendingArgCount; } // arg count for reconstructing Context
inline void VM::set__pendingArgCount(Int32 _v) const { get()->_pendingArgCount = _v; } // arg count for reconstructing Context
inline Int32 VM::_pendingResultIndex() const { return get()->_pendingResultIndex; } // absolute stack index for result (and partial result)
inline void VM::set__pendingResultIndex(Int32 _v) const { get()->_pendingResultIndex = _v; } // absolute stack index for result (and partial result)
inline Boolean VM::_hasPendingManualCall() const { return get()->_hasPendingManualCall; }
inline void VM::set__hasPendingManualCall(Boolean _v) const { get()->_hasPendingManualCall = _v; }
inline Int32 VM::_pendingManualCallDepth() const { return get()->_pendingManualCallDepth; } // callStackTop value after the push
inline void VM::set__pendingManualCallDepth(Int32 _v) const { get()->_pendingManualCallDepth = _v; } // callStackTop value after the push
inline Value VM::ManualCallResult() const { return get()->ManualCallResult; } // return value of the manually-pushed call
inline void VM::set_ManualCallResult(Value _v) const { get()->ManualCallResult = _v; } // return value of the manually-pushed call
inline Boolean VM::_pendingOwnsSavedState() const { return get()->_pendingOwnsSavedState; }
inline void VM::set__pendingOwnsSavedState(Boolean _v) const { get()->_pendingOwnsSavedState = _v; }
inline List<PendingCallState>& VM::_pendingCallStack() const { return get()->_pendingCallStack; }
inline void VM::set__pendingCallStack(List<PendingCallState> _v) const { get()->_pendingCallStack = _v; }
inline Int32 VM::_nativeFrameTop() const { return get()->_nativeFrameTop; }
inline void VM::set__nativeFrameTop(Int32 _v) const { get()->_nativeFrameTop = _v; }
inline Int32 VM::_nativeCallStackTop() const { return get()->_nativeCallStackTop; }
inline void VM::set__nativeCallStackTop(Int32 _v) const { get()->_nativeCallStackTop = _v; }
inline Boolean VM::_pushedCallDone() const { return get()->_pushedCallDone; }
inline void VM::set__pushedCallDone(Boolean _v) const { get()->_pushedCallDone = _v; }
inline Int32 VM::_runFunctionDepth() const { return get()->_runFunctionDepth; }
inline void VM::set__runFunctionDepth(Int32 _v) const { get()->_runFunctionDepth = _v; }
inline bool VM::yielding() const { return get()->yielding; }
inline void VM::set_yielding(bool _v) const { get()->yielding = _v; }
inline void VM::RequestYield() const { return get()->RequestYield(); }
inline void VM::StopForSafePoint() const { return get()->StopForSafePoint(); }
inline Int64 VM::MemoryHeadroom() const { return get()->MemoryHeadroom(); }
inline void VM::RaiseOutOfMemory() const { return get()->RaiseOutOfMemory(); }
inline double VM::ElapsedTime() const { return get()->ElapsedTime(); }
inline VM& VM::_activeVM() const { return get()->_activeVM; }
inline void VM::set__activeVM(VM _v) const { get()->_activeVM = _v; }
inline Int32 VM::StackSize() const { return get()->StackSize(); }
inline List<Value> VM::GetStack() const { return get()->GetStack(); }
inline List<Value> VM::GetNames() const { return get()->GetNames(); }
inline Int32 VM::CallStackDepth() const { return get()->CallStackDepth(); }
inline Int32 VM::GetMaxCallDepth() const { return get()->GetMaxCallDepth(); }
inline void VM::SetMaxCallDepth(Int32 depth) const { return get()->SetMaxCallDepth(depth); }
inline Value VM::GetStackValue(Int32 index) const { return get()->GetStackValue(index); }
inline Value VM::GetStackName(Int32 index) const { return get()->GetStackName(index); }
inline CallInfo VM::GetCallStackFrame(Int32 index) const { return get()->GetCallStackFrame(index); }
inline String VM::FindShortName(Value v) const { return get()->FindShortName(v); }
inline void VM::InitVM(Int32 stackSlots,Int32 callSlots) const { return get()->InitVM(stackSlots, callSlots); }
inline void VM::CleanupVM() const { return get()->CleanupVM(); }
inline void VM::MarkFuncConstants(FuncDef func) const { return get()->MarkFuncConstants(func); }
inline void VM::ManuallyPushCall(Int32 intrinsicCalleeBase,FuncDef importMain) const { return get()->ManuallyPushCall(intrinsicCalleeBase, importMain); }
inline Boolean VM::PushCall(Value funcRef,List<Value> args) const { return get()->PushCall(funcRef, args); }
inline Boolean VM::PushCall(Value funcRef,List<Value> args,Value selfVal) const { return get()->PushCall(funcRef, args, selfVal); }
inline Boolean VM::PushCall(Value funcRef,List<Value> args,Value selfVal,Value superVal) const { return get()->PushCall(funcRef, args, selfVal, superVal); }
inline Boolean VM::PushMethodCall(Value obj,String methodName,List<Value> args) const { return get()->PushMethodCall(obj, methodName, args); }
inline Value VM::SuperForMethod(Value obj,Value funcRef) const { return get()->SuperForMethod(obj, funcRef); }
inline Boolean VM::CanPushCall() const { return get()->CanPushCall(); }
inline Boolean VM::PushCallWithContext(Value funcRef,List<Value> args,Value selfVal,Value superVal,Boolean defaultSuper) const { return get()->PushCallWithContext(funcRef, args, selfVal, superVal, defaultSuper); }
inline void VM::SetVar(String varName,Value value) const { return get()->SetVar(varName, value); }
inline Value VM::RunFunction(Value funcRef,List<Value> args) const { return get()->RunFunction(funcRef, args); }
inline void VM::Reset(List<FuncDef> allFunctions) const { return get()->Reset(allFunctions); }
inline void VM::Reset(List<FuncDef> allFunctions,Globals globals) const { return get()->Reset(allFunctions, globals); }
inline void VM::Stop() const { return get()->Stop(); }
inline void VM::RequestExit(Int32 resultCode) const { return get()->RequestExit(resultCode); }
inline void VM::ClearExitRequest() const { return get()->ClearExitRequest(); }
inline void VM::RaiseRuntimeError(String message) const { return get()->RaiseRuntimeError(message); }
inline void VM::RaiseRuntimeError(String format,Value arg) const { return get()->RaiseRuntimeError(format, arg); }
inline void VM::FinalizeErrorStackTrace() const { return get()->FinalizeErrorStackTrace(); }
inline void VM::RaiseRuntimeError(Value error) const { return get()->RaiseRuntimeError(error); }
inline Value VM::CurrentStackTrace() const { return get()->CurrentStackTrace(); }
inline Value VM::MakeRuntimeError(String message) const { return get()->MakeRuntimeError(message); }
inline IntrinsicResult VM::RaiseUncaughtError(Value error) const { return get()->RaiseUncaughtError(error); }
inline bool VM::ReportRuntimeError() const { return get()->ReportRuntimeError(); }
inline Value VM::BuildStackTrace() const { return get()->BuildStackTrace(); }
inline List<FuncDef> VM::GetFunctions() const { return get()->GetFunctions(); }
inline Int32 VM::SelfParamOffset(const FuncDef& callee) const { return get()->SelfParamOffset(callee); }
inline Int32 VM::ProcessArguments(Int32 argCount,Int32 selfParam,Int32 startPC,Int32 callerBase,Int32 calleeBase,const FuncDef& callee,const List<UInt32>& code) const { return get()->ProcessArguments(argCount, selfParam, startPC, callerBase, calleeBase, callee, code); }
inline void VM::ApplyPendingContext(Int32 calleeBase,const FuncDef& callee) const { return get()->ApplyPendingContext(calleeBase, callee); }
inline void VM::SetupCallFrame(Int32 argCount,Int32 selfParam,Int32 calleeBase,const FuncDef& callee) const { return get()->SetupCallFrame(argCount, selfParam, calleeBase, callee); }
inline Int32 VM::AutoInvokeFuncRef(Value funcRefVal,Int32 resultReg,Int32 returnPC,Int32 baseIndex,FuncDef currentFunc,FuncDef* calleeOut) const { return get()->AutoInvokeFuncRef(funcRefVal, resultReg, returnPC, baseIndex, currentFunc, calleeOut); }
inline Value VM::RefusedErrorArg(const FuncDef& callee,Int32 calleeBase) const { return get()->RefusedErrorArg(callee, calleeBase); }
inline void VM::ClearNames(Int32 baseIndex,Int32 count) const { return get()->ClearNames(baseIndex, count); }
inline void VM::UndoManualPush(Int32 callStackTopBefore,Boolean outerHasManual,Int32 outerManualDepth,Value outerManualResult) const { return get()->UndoManualPush(callStackTopBefore, outerHasManual, outerManualDepth, outerManualResult); }
inline bool VM::InvokeNativeCallback(const NativeCallbackDelegate& callback,const FuncDef& callee,Int32 calleeBase,Int32 argCount,const IntrinsicResult& partialResult,Int32 absoluteResultIndex) const { return get()->InvokeNativeCallback(callback, callee, calleeBase, argCount, partialResult, absoluteResultIndex); }
inline Value VM::Execute(FuncDef entry) const { return get()->Execute(entry); }
inline Value VM::Execute(FuncDef entry,UInt32 maxCycles) const { return get()->Execute(entry, maxCycles); }
inline Value VM::Run(UInt32 maxCycles,double maxSeconds) const { return get()->Run(maxCycles, maxSeconds); }
inline UInt32 VM::TimeCheckInterval() const { return get()->TimeCheckInterval; }
inline Value VM::RunInner(UInt32 maxCycles,double deadline) const { return get()->RunInner(maxCycles, deadline); }
inline bool VM::EnsureFrame(Int32 baseIndex,UInt16 neededRegs) const { return get()->EnsureFrame(baseIndex, neededRegs); }
inline bool VMStorage::EnsureFrame(Int32 baseIndex,UInt16 neededRegs) {
	if (baseIndex + neededRegs > stack.Count()) return GrowStack(baseIndex + neededRegs);
	return Boolean(true);
}
inline bool VM::GrowStack(Int32 neededSlots) const { return get()->GrowStack(neededSlots); }
inline bool VM::GrowCallStack() const { return get()->GrowCallStack(); }
inline void VM::NoteSetterDefined(Value map) const { return get()->NoteSetterDefined(map); }
inline void VM::NoteKeyRemoved(Value key) const { return get()->NoteKeyRemoved(key); }
inline Boolean VMStorage::CanOrder(Value a,Value b) {
	return (a.IsNumber() && b.IsNumber()) || (a.IsString() && b.IsString());
}
inline Value VM::OrderTypeError(Value a,Value b) const { return get()->OrderTypeError(a, b); }
inline Boolean VM::CheckListIndex(Value list,Value key) const { return get()->CheckListIndex(list, key); }
inline Boolean VMStorage::CheckListIndex(Value list,Value key) {
	Int32 index = key.IntValue();
	Int32 count = list.ListCount();
	if (index >= -count && index < count) return Boolean(true);
	RaiseRuntimeError("Index Error: list index {0} out of range", key);
	return Boolean(false);
}
inline Boolean VM::CheckStringIndex(Value str,Value key) const { return get()->CheckStringIndex(str, key); }
inline Boolean VMStorage::CheckStringIndex(Value str,Value key) {
	Int32 index = key.IntValue();
	Int32 count = str.Length();
	if (index >= -count && index < count) return Boolean(true);
	RaiseRuntimeError("Index Error: string index {0} out of range", key);
	return Boolean(false);
}
inline Int32 VM::MemberMissing() const { return get()->MemberMissing; } // not found; a runtime error was raised
inline Int32 VM::MemberMethod() const { return get()->MemberMethod; } // from the container or its type; self = container
inline Int32 VM::MemberField() const { return get()->MemberField; } // an error's own field; no call context
inline Int32 VM::MemberElement() const { return get()->MemberElement; } // numeric index into a list or string
inline Int32 VM::LookupMember(Value container,Value key,Value* result,Value* superVal) const { return get()->LookupMember(container, key, result, superVal); }
inline Int32 VMStorage::LookupMember(Value container,Value key,Value* result,Value* superVal) {
	*result = Value::Null;
	*superVal = Value::Null;
	Value found;
	Value origin;
	Value typeMap = Value::Null;

	if (container.IsError()) {
		if (key.IsString()) {
			String keyStr = key.AsCString();
			if (keyStr == "message") { *result = container.Message(); return MemberField; }
			if (keyStr == "inner")   { *result = container.Inner();   return MemberField; }
			if (keyStr == "stack")   { *result = container.Stack();   return MemberField; }
			if (keyStr == "__isa")   { *result = container.Isa();     return MemberField; }
		}
		if (ErrorType().TryGet(key, &found)) {
			*result = found;
			return MemberMethod;
		}
		RaiseRuntimeError("Undefined error field '{0}'", key);
		return MemberMissing;
	}
	if (container.IsMap()) {
		if (container.LookupWithOrigin(key, &found, &origin)) {
			*result = found;
			*superVal = origin;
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
	if (typeMap.TryGet(key, &found)) {
		*result = found;
		return MemberMethod;
	}
	if (key.IsNumber()) {
		if (container.IsList()) {
			if (!CheckListIndex(container, key)) return MemberMissing;
			*result = container.ListGet(key.IntValue());
			return MemberElement;
		}
		if (container.IsString()) {
			if (!CheckStringIndex(container, key)) return MemberMissing;
			*result = container.Substring(key.IntValue(), 1);
			return MemberElement;
		}
		RaiseRuntimeError("Can't index into {0}", container);
		return MemberMissing;
	}
	RaiseRuntimeError("Key Not Found: '{0}' not found in map", key);
	return MemberMissing;
}
inline Int32 VM::ResolveGlobalRef(FuncDef func,Int32 refIdx) const { return get()->ResolveGlobalRef(func, refIdx); }
inline Boolean VM::GlobalFastPath() const { return get()->GlobalFastPath(); }
inline Boolean VMStorage::GlobalFastPath() {
	CallInfo frame = callStack[callStackTop - 1];
	if (!frame.LocalVarMap.IsNull()) return Boolean(false);
	if (frame.OuterVarMap.IsNull()) return Boolean(true);
	return frame.OuterVarMap.RefEquals(_globals.AsMap());
}
inline Value VM::GlobalMiss(FuncDef func,Int32 refIdx) const { return get()->GlobalMiss(func, refIdx); }
inline Value VM::GetGlobalsVarMap() const { return get()->GetGlobalsVarMap(); }
inline Value VM::GetCurrentLocalVarMap(Int32 baseIndex,UInt16 maxRegs) const { return get()->GetCurrentLocalVarMap(baseIndex, maxRegs); }
inline Value VMStorage::GetCurrentLocalVarMap(Int32 baseIndex,UInt16 maxRegs) {
	// At the top level (@main), locals and globals are the same object.
	if (callStackTop == 1) return GetGlobalsVarMap();
	CallInfo frame = callStack[callStackTop - 1];
	Value result = frame.GetLocalVarMap(stack, names, baseIndex, maxRegs);
	callStack[callStackTop - 1] = frame;  // write back (CallInfo is a struct)
	return result;
}
inline void VM::SaveState(Int32 pc,Int32 baseIndex,FuncDef currentFunc) const { return get()->SaveState(pc, baseIndex, currentFunc); }
inline void VMStorage::SaveState(Int32 pc,Int32 baseIndex,FuncDef currentFunc) {
	PC = pc;
	BaseIndex = baseIndex;
	CurrentFunction = currentFunc;
	if (_errorStackPending) FinalizeErrorStackTrace();
}
inline Value VM::LookupParamByName(String varName) const { return get()->LookupParamByName(varName); }
inline Value VM::LookupVariable(Value varName) const { return get()->LookupVariable(varName); }

} // end of namespace MiniScript
