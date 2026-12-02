# C++ Host App Update Guide

This document contains notes for developers of C++ apps that embed MiniScript, and want to update their existing code to MS2.

## Creating and Managing The Interpreter

### Include just `miniscript.h`

MS1 hosts included specific headers such as `MiniscriptInterpreter.h` and
`MiniscriptIntrinsics.h`.  In MS2, include the single public umbrella header:
```cpp
#include "miniscript.h"
```
Do **not** include the individual `*.g.h` files directly.  Those are transpiler
output; their names and the way code is split across them track the C# sources
and may change between releases.  `miniscript.h` is hand-written and stable, and
pulls in what a host needs.  Your compiler's include path still needs the `cpp`,
`cpp/core`, and `generated` directories (the generated files include each other,
and `core_includes.h`, by bare name).

### Exclude `App.g.cpp` from your build

The generated tree includes `App.g.cpp` — the transpiled entry point of MS2's
standalone command-line app, which **defines its own `main()`**.  If your build
globs `generated/*.g.cpp` (the usual setup), that `main` collides with your
host's at link time (`duplicate symbol '_main'`).  Filter it out, e.g. in CMake:
```cmake
file(GLOB MS2_GEN_SOURCES CONFIGURE_DEPENDS ${MS2_DIR}/generated/*.g.cpp)
list(FILTER MS2_GEN_SOURCES EXCLUDE REGEX "generated/App\\.g\\.cpp$")
```
It is currently the only generated source with a `main()`.

### Initialize the runtime at startup, before any `Value` operation

MS1 needed no explicit runtime bring-up.  MS2 has a GC, and **nothing works
until it is initialized** — the first `Value`/GC operation otherwise crashes in
`GCManager::NewString` / `GCSetBaseStorage::AllocItem` (a null-storage deref).
Call this sequence once, at the very top of `main()`, *before* creating the
interpreter and before any host code that touches `Value`s (including reading
environment variables into a `ValueDict`, setting `hostName`, etc.):
```cpp
MiniScript::GCManager::Init();       // create the GC sets
MiniScript::value_init_constants();  // Value::magicIsA, selfString, keyString, …
MiniScript::ErrorTypes::Init();      // error-type prototypes
```
`GCManager::Init()` is idempotent, so a later `Interpreter::New()` that also
ensures it is harmless.  (`value_init_constants()` itself only builds tiny ≤5-byte
strings, which are NaN-box-inline and need no GC — but `magicIsA` and friends are
still unset until you call it, so run it before any `isa`/prototype work.)  This
mirrors the startup in MiniScript's own `App` entry point
(`GCManager.Init(); ErrorTypes.Init();` plus `value_init_constants()`).

### Create with `Interpreter::New`, not `new Interpreter`

In MS1 the interpreter was a heap object, with output delegates set as fields:
```cpp
// MiniScript 1.x
Interpreter *interp = new Interpreter();
interp->standardOutput = &Print;
interp->errorOutput   = &PrintErr;
interp->implicitOutput = &Print;
```
In MS2, `Interpreter` is a lightweight **value type** wrapping a shared pointer.
Watch out: the default constructor makes a *null* interpreter, so `new
Interpreter()` compiles but gives you a null-storage object that crashes on
first use.  Create one with the `New` factory and hold it by value; set the
output delegates through their `set_...` accessors (or pass them to `New`):
```cpp
// MiniScript 2
Interpreter interp = Interpreter::New();
interp.set_standardOutput(&Print);
interp.set_errorOutput(&PrintErr);
interp.set_implicitOutput(&Print);
```
Member access is now `.` rather than `->`, and you test for a null interpreter
with `IsNull(interp)`.

### Output callbacks take `Boolean`, not `bool`

`TextOutputMethod` is `void (*)(String, Boolean)`.  `Boolean` is a distinct
struct (it is required to make the C# transpilation work), and a function
pointer to `void Print(String, bool)` will not bind to it.  Change the second
parameter's type:
```cpp
void Print(String s, Boolean lineBreak) { ... }
```

### Errors are reported, not thrown

MS1 could throw a `MiniscriptException`, which hosts typically caught around
`RunUntilDone`:
```cpp
// MiniScript 1.x
try {
    interp->RunUntilDone(0.1, true);
} catch (MiniscriptException& mse) {
    ShowError(mse.message);
}
```
MS2 does **not** throw for compiler or runtime errors, and there is no
`MiniscriptException` type.  All errors are delivered through the `errorOutput`
delegate; the most recent error is also retained as an error `Value`, available
via `interp.Error()` (whose `__isa` chain you can inspect to distinguish error
types).  Remove the try/catch and do your error handling in the `errorOutput`
callback:
```cpp
// MiniScript 2
interp.RunUntilDone(0.1, true);   // errors surface via errorOutput / interp.Error()
```
Because `MiniscriptException` no longer exists, a leftover `catch` block will
fail to compile rather than silently going dead — a small nudge to migrate the
logic into your error callback.

### Checking for completion: `Done()`

`interp.Done()` returns true when there is no VM, or the VM has reached the end
of its code — the same meaning as in 1.x.  (`Running()` is its inverse.)  So a
main loop needs only the `->` → `.` change:
```cpp
if (!interp.Done()) interp.RunUntilDone(0.1, true);
```

### Counting instructions: `CyclesExecuted()`

`vm.Run(maxCycles)` can stop before it uses its whole slice: on a yield, a
pending intrinsic, or the end of the program.  `vm.CyclesExecuted()` is the
total number of instructions the VM has actually executed since its last
`Reset` (including any nested `RunFunction`), so a host that budgets or
time-slices scripts should take the difference around each `Run`:
```cpp
Int64 before = vm.CyclesExecuted();
vm.Run(slice);
budgetLeft -= vm.CyclesExecuted() - before;
```

### Time-limited slices: `Run(maxCycles, maxSeconds)`

`vm.Run` takes an optional time limit as its second argument: `vm.Run(0, 0.005)`
runs for about 5 ms, however the script spends them, whether on plain
instructions or inside expensive intrinsics such as `sort`.  The VM reads the
clock after each intrinsic call and every few thousand instructions, and stops
at the next instruction boundary, so it overruns only by one intrinsic call at
most.  `maxCycles` still applies (0 means no instruction limit).  Without a time
limit (`maxSeconds` of 0, the default), `Run` reads no clock and behaves as
before.  `Interpreter::RunUntilDone` now uses this for its `timeLimit`, so a
host that calls it once per frame no longer needs its own batching.

### Memory limits: `MemoryLimit` and `MemoryUsed()`

Each VM can have a memory limit, in estimated bytes: set `vm.set_MemoryLimit(n)`,
or `interp.MemoryLimit = n` before compiling (it is copied to each VM the
interpreter creates, like `MaxCallDepth`).  0, the default, means no limit.

Every garbage collection measures, for each VM, the estimated size of everything
reachable from it (registers, call frames, globals, and so on); `vm.MemoryUsed()`
is that figure as of the last collection.  An object reachable from two VMs
counts only toward the one whose roots were marked first.  A VM found over its
limit stops at its next instruction with a runtime error ("Out of memory: ...")
in `vm.Error()`; other VMs are unaffected.  Garbage never counts, since only
what a collection finds reachable does.

So that the limit is checked in time, a VM with a limit stops itself at a safe
point once it has allocated about the rest of its limit since the last
collection, and `Run` collects right there and then carries on with the slice.
This means **`Run` can now run a garbage collection** (as could `yield` and
`wait` already).  The usual rule applies: don't hold a GC `Value` in a C++ local
across a `Run` call unless it's also rooted (or reachable from the script).
`Run` collects only when it is the outermost `Run` on the thread, never when
nested in another VM's intrinsic.

If your intrinsic makes the VM yield, call `vm.RequestYield()` rather than
setting `yielding` directly, so the yield can't be mistaken for one of those
internal safe-point stops.

### Compiling once, running many times: `CompileProgram`

To run the same script many times, in many interpreters, or across resets,
compile it once with `Interpreter::CompileProgram` and hand the result to each
interpreter's `Reset`:
```cpp
Value error;
CompiledProgram program = Interpreter::CompileProgram(source, "page.ms", &error);
if (IsNull(program)) { /* report `error` (a parse or compile error) */ }
...
Interpreter interp = Interpreter::New();
interp.Reset(program);          // a fresh namespace; seed globals after this
interp.RunUntilDone(0.1, true);
```
The program's constants (nested function templates, long strings, and so on)
are GC values that nothing else keeps alive while no VM is running it, so a
`CompiledProgram` roots them for as long as it lives: until the last copy of
the `CompiledProgram` (a `shared_ptr` wrapper) goes away, or you call
`Release()`.  An interpreter running it holds a copy, so it can't vanish
mid-run.  Destroy it on the thread that owns the GC.  `Functions()` is the
list of its functions (`[0]` is `@main`), and `MainFunction()` is `@main`.

This replaces copying the parse → simplify → code-generate pipeline into the
host and rooting `@main` yourself.  `Reset(List<FuncDef>)` still exists (for
assembled code), but roots nothing.  For a module to push with
`ManuallyPushCall` (an `import`), `Interpreter::CompileModule` does the same: it
returns a `CompiledProgram` whose `MainFunction()` is the module's `@main`.
(`CompileToFunc` returns that `FuncDef` bare, rooting nothing.)

### Compiling a large script in slices: `CompileJob`

Compiling is one uninterruptible call, a few milliseconds for a typical
file but longer for a very large one.  A host that must not stall that long
(a server's request thread, a game's main loop) can compile a few lines at a
time instead:
```cpp
CompileJob job = CompileJob::New(source, "big.ms", false);  // true: a module, as CompileModule
while (!job.Step(500)) { /* other work: run VMs, draw a frame */ }
CompiledProgram program = job.Program();   // null on an error: see job.Error()
```
Each `Step(lineBudget)` parses and compiles top-level statements until it
has covered at least that many source lines, then returns `false`; it returns
`true` once the job is done, successfully or not.  A step always does at least
one whole statement, so one statement that spans many lines (a long function
definition, or a whole module wrapped in one) is done in a single step.  The
result, and any error, is exactly what `CompileProgram` (or `CompileModule`)
would give for the same source.

VMs may collect garbage between steps, so the job roots what it has compiled
so far, until `Program()` hands that over to the `CompiledProgram`.  To
abandon a job, drop the last reference to it, or call `Release()`.  As with
`CompiledProgram`, use it on the thread that owns the GC.

### Saving compiled code: `BytecodeFile`

`BytecodeFile` saves compiled code as bytes (the format of `.msc` files) and
loads it back, so a host can skip compiling at startup:
```cpp
Value error;
List<Byte> bytes = BytecodeFile::Build(source, "page.ms", &error);   // null on a compile error
...
String problem;
CompiledProgram program = BytecodeFile::Load(bytes, false, "page.ms", true, source, &problem);
if (IsNull(program)) { /* can't use it ("page.msc " + problem); compile the source instead */ }
```
`Build` compiles the source both as a program and as a module, and saves both;
`Load`'s second argument (`asImport`) picks which one you get.  (`Save` takes
the two `CompiledProgram`s, either of which may be null, if you've compiled
them yourself.)  `LoadFunctions` is `Load` without the `CompiledProgram`, for
pushing a module at once, like `CompileToFunc`.

The bytes are a cache, not an interchange format.  Each file is stamped with
the exact MiniScript version, file format version, and opcode set that made
it, and `Load` refuses a file with any other stamp, so recompile after
upgrading MiniScript.  When you pass the current source (`hasSource` true),
`Load` also refuses a file not compiled from that same source.  Pass the
name the script should go by in stack traces and error messages; the loaded
code uses it, as if compiled under that name.  Bytecode is trusted input:
`Load` checks the file's structure, not the code itself, so load only files
you made.

How the command-line host uses `.msc` files (see `docs/CommandLine.md`) is
up to it, and lives in `CompiledScripts`, not `BytecodeFile`; your host can
have its own policy.

### Which intrinsics a VM has: `IntrinsicSet`

By default every VM has every registered intrinsic (the core ones, plus any
from `ShellIntrinsics` or your own `Intrinsic::Create`).  To give some scripts
fewer -- a config file evaluated as data, untrusted mods, a sandbox -- make an
`IntrinsicSet` and give it to the interpreter before `Reset`:
```cpp
// Once, after all your intrinsics are registered:
IntrinsicSet sandbox = IntrinsicSet::Core();     // or IntrinsicSet::All()
sandbox.Remove("wait");
sandbox.Add(myLookup);                           // see CreateUnregistered below

// Per run:
interp.set_Intrinsics(sandbox);                  // nullptr: every intrinsic
interp.Reset(program);
```
An intrinsic a VM doesn't have can't be reached by name: its code gets the
usual "Undefined Identifier" error, and the `intrinsics` map doesn't list it.
So an intrinsic no longer needs to check whether it's allowed in this kind of
run.  (Methods on the built-in types, like `"abc".upper`, come from the type
maps, not the set.)

- `IntrinsicSet::All()`, `Core()`, or an empty `IntrinsicSet::New()`, then
  `Add(name)`, `Add(intrinsic)` (replacing one of the same name) and
  `Remove(name)`.
- `Intrinsic::CreateUnregistered(name)` makes an intrinsic that no VM has
  unless you add it to a set: for one only some VMs should have, or a
  different version of a registered one.  Like every intrinsic it lives for
  the rest of the process, so make it once.
- A VM doesn't copy its set, so share one set among any number of VMs.  Giving
  a set to a VM freezes it; after that `Add` and `Remove` return false.  `Copy()`
  makes an unfrozen copy.
- `vm.SetIntrinsics(set)` does the same for a VM you manage directly.

### VM size

A new VM starts with small stacks (256 registers and 16 call frames, a few KB
in all) that grow as needed, up to `MaxCallDepth` frames.  So VMs are cheap to
create, and many can wait at once (on I/O, say) without much memory.  Its GC
mark callback also unregisters in constant time when it's destroyed.  If you
know a VM will recurse deeply, `VM::New(stackSlots, callSlots)` sets the
starting sizes.  To reuse a VM for another program, `vm.Reset(functions,
Globals::Create())` keeps its stacks.

### Host metadata

Set your host identity before the first use of the `version` intrinsic, as in
1.x — these are still MiniScript globals:
```cpp
MiniScript::hostName    = "raylib-miniscript";
MiniScript::hostInfo    = "https://github.com/JoeStrout/raylib-miniscript";
MiniScript::hostVersion = "0.3";   // NOTE: a String now, not a double
```
The one change: `hostVersion` is a `String`, not a `double` (the 1.x double
caused formatting pain, so it is now whatever string you want to report).

### Stack traces

The 1.x helper `Intrinsics::StackList(interp->vm)` is replaced by methods on the
VM: `interp.vm().BuildStackTrace()` (or `CurrentStackTrace()`), which return the
trace as a `Value` rather than a `ValueList`.

## Updating Intrinsic Code

Much of the shape of MS1 intrinsic code carries over to MS2, but there are a few
mechanical changes.  Consider this MS1 intrinsic that registers a `Wrap` function
into a module map:

**MiniScript 1.x:**
```
	Intrinsic *i = Intrinsic::Create("Wrap");
	i->AddParam("value", Value::zero);
	i->AddParam("min", Value::zero);
	i->AddParam("max", Value(1.0));
	i->code = [](Context *context, IntrinsicResult partialResult) -> IntrinsicResult {
		float value = context->GetVar(String("value")).FloatValue();
		float min = context->GetVar(String("min")).FloatValue();
		float max = context->GetVar(String("max")).FloatValue();
		return IntrinsicResult(Wrap(value, min, max));
	};
	raylibModule.SetValue("Wrap", i->GetFunc());
```

The MS2 equivalent:

**MiniScript 2:**
```
	Intrinsic i = Intrinsic::Create("Wrap");
	i.AddParam("value", Value::zero);
	i.AddParam("min", Value::zero);
	i.AddParam("max", Value(1.0));
	i.set_Code(INTRINSIC_LAMBDA {
		float value = context.GetVar(String("value")).FloatValue();
		float min = context.GetVar(String("min")).FloatValue();
		float max = context.GetVar(String("max")).FloatValue();
		return IntrinsicResult(Wrap(value, min, max));
	});
	raylibModule.SetValue("Wrap", i.GetFunc());
```

where `INTRINSIC_LAMBDA` is defined as:
```
#define INTRINSIC_LAMBDA [](MiniScript::Context context, \
    MiniScript::IntrinsicResult partialResult) -> MiniScript::IntrinsicResult
```

The changes to note:

- `Intrinsic` is now a **value type**, not a pointer: `Intrinsic i = Intrinsic::Create(...)`, not `Intrinsic *i = ...`.  Consequently every `i->` becomes `i.`, which is a straightforward search & replace.
- The one exception is the function body.  MS1's assignable `code` field is now a `Code` **property**, so `i->code = <lambda>` becomes `i.set_Code(<lambda>)` — note the capital `C`, and the setter call rather than a field assignment.  (`Code`'s type, `NativeCallbackDelegate`, is a plain function pointer, so the capture-less lambda that `INTRINSIC_LAMBDA` expands to binds to it directly.)
- The intrinsic callback signature changed: the first parameter is now `Context` (a value) rather than `Context *`, to better match C#.  `Context` does **not** overload `->`, so `context->GetVar(...)` / `context->GetArg(...)` become `context.GetVar(...)` / `context.GetArg(...)`.

### Notes (documentation) on intrinsics

An intrinsic can carry a brief note, which `info` reports just as it reports a MiniScript function's leading string.  `i.SetNote("...")` sets it, and may be called at any time.  Where the funcref goes into a map, `i.WithNote("...")` sets the note and returns the funcref, replacing `GetFunc` in the last line above:
```
	raylibModule.SetValue("Wrap", i.WithNote("Wrap value into the range [min, max)."));
```
Like `GetFunc`, `WithNote` builds the intrinsic's funcref, so call it only after `set_Code` and every `AddParam`.  (A host that defined its own `WithNote` helper can keep it, or switch to these.)  All the core and shell intrinsics have notes.

### GetArg vs. GetVar

The example above uses `context.GetVar(String("value"))` to look up arguments by
name, mirroring the 1.x style.  This still works: `GetVar` searches the current
function's parameter list and returns the matching argument.  However, it is the
*slow* path — it does a linear, string-compare search of the parameter names on
every call.

New code should prefer `context.GetArg(i)`, which fetches the argument by
position (the first declared parameter is index 0, the second is index 1, and so
on) with a direct array index.  The order matches your `AddParam` calls, so the
example body is more efficiently written as:
```
	float value = context.GetArg(0).FloatValue();
	float min   = context.GetArg(1).FloatValue();
	float max   = context.GetArg(2).FloatValue();
```
Reserve `GetVar` for cases where you genuinely need name-based lookup.

### Handling Module Maps

A very common pattern is to group a set of unnamed functions into a "module", i.e. a map.  In MS1, you could just declare a static ValueDict, fill that out once, and then return it as an IntrinsicResult, implicitly wrapping it in a fresh (but identical) Value every time.

**MiniScript 1.x:**
```
static IntrinsicResult intrinsic_Foo(Context *context, IntrinsicResult partialResult) {
	return IntrinsicResult(FooModule());  // where FooModule() returns a ValueDict
}
```

In MS2, that exact pattern does not work.  Wrapping a `ValueDict` in a `Value`
is a bit more expensive, and — more importantly — **a host `ValueDict` is not
reachable by the GC on its own.**  The wrapping Value has to be created once and
added to the GC root set, or the dictionary's keys and values are collected out
from under you.

So the pattern is: where you **fill** the dictionary, wrap it and root it, and
keep the resulting `Value`.  The accessor then just returns that Value.

**MiniScript 2:**
```cpp
static ValueDict fooModule;        // filled at startup
static Value fooModuleValue;       // the wrapper: rooted once, in the setup fn

static IntrinsicResult intrinsic_Foo(Context context, IntrinsicResult partialResult) {
	return IntrinsicResult(fooModuleValue);
}

void AddFooIntrinsics() {
	fooModule.SetValue("bar", …);
	fooModule.SetValue("baz", …);
	…
	// Wrap and root, now that the dictionary exists.  NewMapFromDict shares the
	// dictionary's storage, so later writes to fooModule show through the Value.
	fooModuleValue = GCManager::NewMapFromDict(fooModule);
	GCManager::AddRoot(fooModuleValue);

	Intrinsic f = Intrinsic::Create("foo");
	f.set_Code(&intrinsic_Foo);
}
```

A namespace-scope `static Value` is safe to declare this way: a default-
constructed `Value` is null and allocates nothing, so unlike a string constant
it does not need the GC to exist yet (see *Don't construct string `Value`s at
static-init time*).  Only the assignment inside `AddFooIntrinsics` touches the
GC, and by then `GCManager::Init()` has run.

The accessor is now a plain read — no allocation, no lookup, and one stable
identity for the life of the process, which is what `isa` needs (it compares
maps by reference, not by content).

**The `StaticMap` shortcut.**  `StaticMap(d)` does the wrapping, the `AddRoot`,
and the caching in one call, keyed on the address of `d`:

```cpp
static IntrinsicResult intrinsic_Foo(Context context, IntrinsicResult partialResult) {
	return IntrinsicResult(StaticMap(fooModule));   // shorter, but see below
}
```

It is convenient, and it is the right tool when you only have the dictionary in
hand — e.g. setting `__isa` from a shared class prototype inside an
instance-creation helper.  But prefer the explicit Value above for modules and
prototypes you control, for two reasons:

* **It costs a hashtable lookup on every call**, among all the host's static
  maps.  That is trivial for a module accessor and less trivial for an
  instance-creation helper that runs per object created.
* **It hides *when* the rooting happens.**  Written only in the accessor, the
  map is not rooted until a *script* first names `foo` — see below.

#### Root the dictionary when you *fill* it, not when you first *return* it

This is the trap the explicit-Value pattern above is written to avoid.  If the
only `StaticMap` call is in the accessor, the map is not rooted until a *script*
first names `foo` — but the dictionary was filled much earlier, in
`AddFooIntrinsics()`.  Between those two moments it is reachable from no GC
root, and **a collection in that window frees its keys and values.**  The map
still looks fine to C++ (`ValueDict` is an ordinary `shared_ptr` container, so
the entries are all still there), but the `Value`s in it now name freed — and
soon reused — GC slots.

If you do use the `StaticMap` shortcut, call it once at the end of whatever
function fills the dictionary, so the rooting happens at build time:

```cpp
StaticMap(fooModule);   // root it now; the accessor may not run for seconds
```

It caches on `&d`, so this is idempotent — the later call from `intrinsic_Foo`
returns the very same Value and roots nothing twice.  `GCManager::Init()` runs
at the top of `main` (see *Initialize the runtime at startup*), so rooting here
is safe even for dictionaries you build before `Interpreter::New()`.

**This applies to any `ValueDict` the host holds across VM steps, not just
module maps.**  A plain data cache counts too — a map of environment variables
filled once from `environ` at startup has exactly the same requirement as a
module or a class prototype.  The question is never "is this a module?", it is
"can the GC reach this?"

**What the failure looks like.**  Keys and values come back as empty strings or
as fragments of unrelated strings, and a key you know you set raises
`Key Not Found`.  The damage is uneven, which makes it look arbitrary: strings
of 5 bytes or fewer are stored inline in the `Value` and always survive, strings
under 128 bytes are interned and survive everything but a *full* collection, and
only longer strings are lost to an ordinary cycle (see *Don't construct string
`Value`s at static-init time* for the table).  So an unrooted map can look
almost intact — every short key fine, every long value blanked — until a
`gc.collect(true)` or a `reset` takes the rest.

**It is timing-dependent**, so it will not show up in a short test script: the
window only matters if a collection happens inside it.  To test, force a
`gc.collect` (or run a few hundred frames) *between* host setup and the first
script access to the map.

See also *Fill containers by reference, not by value* below, which is a
different bug with a deceptively similar symptom (a map that is mysteriously
empty).

### Returning a *fresh* map or list: `DynamicMap` / `DynamicList`

`StaticMap` is only for maps you build **once** and hand back on every call (a
module, or a type/class prototype used with `isa`) — it roots the map so it is
never collected, and returns the same identity each time.

Very often, though, an intrinsic builds a **new** map or list each call and
returns it as data (e.g. `mousePos` returning `{x, y}`, or a function returning a
list of results).  In MS1 you wrapped these with `Value(dict)` / `Value(list)`.
In MS2 that implicit wrap is gone; use the collectable helpers, which wrap the
container in a Value **without** rooting it, so it is freed once the script drops
its last reference:

```cpp
ValueDict result;
result.SetValue("x", Value(x));
result.SetValue("y", Value(y));
return IntrinsicResult(DynamicMap(result));   // fresh, collectable map

ValueList out;
out.Add(Value(a)); out.Add(Value(b));
return IntrinsicResult(DynamicList(out));      // fresh, collectable list
```

Rule of thumb:

| The container is…                                   | Use          |
|-----------------------------------------------------|--------------|
| built once, returned every call (module/prototype)  | `StaticMap`  |
| a class prototype assigned to `__isa`               | `StaticMap`  |
| built fresh each call and returned as data          | `DynamicMap` / `DynamicList` |

Like `StaticMap`, both take a non-const reference, so pass an lvalue (a named
local), not a temporary.  For nested containers (a list of maps, a map with list
fields), wrap each level with the matching helper.  For an empty-list default
parameter value, use `Value::make_list(0)` (there is no `ValueList()` to wrap).

### The instance-creation pattern

Host "constructor" helpers that wrap a native object in a MiniScript map recur
constantly.  They set `__isa` to a shared class prototype and return a fresh
instance, so they use **both** helpers:

```cpp
// MiniScript 2
Value TextureToValue(Texture tex) {
    ValueDict map;
    map.SetValue(Value::magicIsA, StaticMap(TextureClass())); // shared prototype
    map.SetValue("_handle", Value((double)(intptr_t)new Texture(tex)));
    map.SetValue("width",  Value(tex.width));
    return DynamicMap(map);                                    // fresh instance
}
```

For this to work, the `*Class()` accessor must return `ValueDict&` (a reference
to its internal `static ValueDict`), so `StaticMap` gets a stable lvalue whose
address keys the cache — change `ValueDict FooClass();` to `ValueDict& FooClass();`.

## Fill containers by reference, not by value

`ValueDict`/`ValueList` are value types wrapping a **nullable** `shared_ptr` to
their storage.  A default-constructed (empty) one has **null** storage, which
`SetValue`/`Add` allocates lazily on the first insert.  So a helper that *fills* a
container must take it **by reference**:
```cpp
void AddMethods(ValueDict& module) { module.SetValue("Foo", …); }   // correct
```
If you take it **by value** and it started empty, the first insert allocates
storage in the *copy* — the caller's container stays empty:
```cpp
void AddMethods(ValueDict module) { module.SetValue("Foo", …); }    // BUG
ValueDict m;               // null storage
AddMethods(m);             // fills a throwaway copy; `m` is still empty
```
(Once storage exists — e.g. the container was built with `ValueDict::New()` or
already has an entry — copies share it, so by-value fills would "work"; that is
exactly what makes this an intermittent trap.  MS1's refcounted dict shared even
when empty, so by-value fill happened to work there.)  Prefer `&`.

If a map you filled correctly *still* comes back empty or scrambled at runtime,
this is not your bug — see *Root the dictionary when you fill it* above.

## Reading Maps and Lists Back Out

MS1's `Value::GetDict()` and `Value::GetList()` are still available and still
return a `ValueDict` / `ValueList`.  They now return a **shared view** of the
Value's backing storage, so mutating the returned container writes back to the
Value (as in 1.x):

```cpp
ValueList pts = context.GetArg(0).GetList();   // iterate points
ValueDict m   = self.GetDict();
m.SetValue("width", Value(w));                 // writes back into `self`
```

To iterate a map, MS1's `GetIterator()` / `ValueDictIterator` are replaced by a
range-for over `Keys()`:

```cpp
// MiniScript 1.x:  for (auto it = d.GetIterator(); !it.Done(); it.Next()) { it.Key(); it.Value(); }
for (Value key : d.Keys()) {
    Value val = d.Lookup(key, Value::Null);
    ...
}
```

`ValueDict::Lookup(key, defaultValue)` (map lookup with a default) and the
single-argument `Value::Lookup(key)` (returns the mapped value or null) both
carry over from 1.x.

## Error Arguments

MS2 has an `error` type, and your intrinsic needs no code to deal with one.  By
default, an error passed to any parameter never reaches your callback: the VM
makes the call evaluate to that error instead.  If the intrinsic changes state,
or returns nothing, the program terminates instead.  Mark such an intrinsic:

```cpp
	i.set_AffectsState(true);
```

Only when your intrinsic has a real use for an error -- displaying it, storing
it, or searching for it -- should a parameter accept one:

```cpp
	i.AddParam("item", Value::zero, true);   // this parameter may receive an error
```

Such a parameter must then never let the error vanish silently (for example, by
treating it as 0 or an empty string).

## Reporting Runtime Errors

MS1 intrinsics raised errors by throwing — `RuntimeException("msg").raise()`,
`IndexException().raise()`, etc.  MS2 has no exceptions.  Instead, tell the VM to
raise a runtime error and then **return** from the intrinsic:

```cpp
// MiniScript 1.x:  if (bad) RuntimeException("bad arg").raise();
if (bad) { context.vm.RaiseRuntimeError("bad arg"); return IntrinsicResult::Null; }
```

**The `return` is mandatory.**  Unlike a thrown exception, `RaiseRuntimeError`
does *not* unwind the C++ stack — execution continues on the next line — so code
after it will run (with the VM already in an error state) unless you return.

When one intrinsic has many such checks, a small local helper keeps it tidy:

```cpp
static IntrinsicResult raiseError(Context context, const char* msg) {
    context.vm.RaiseRuntimeError(msg);
    return IntrinsicResult::Null;
}
...
if (offset >= data->length) return raiseError(context, "index out of range");
```

### Errors from a helper that has no `Context`

A plain helper (no `Context`/VM handle) cannot call `RaiseRuntimeError`.  MS1
helpers that threw must change how they signal failure.  Two good options:

- **Return the error outward.**  Add an out-parameter (or return a status) and
  let the calling intrinsic decide.  For example, an HTTP helper that in 1.x
  "returned the body or threw" becomes one that returns the body and sets a
  `std::string* errOut`; the intrinsic then reports or returns the message.
- **Guard at the call site.**  If only one intrinsic calls the helper, check the
  precondition in that intrinsic (where a `Context` is available) and
  `RaiseRuntimeError` there, leaving the helper a defensive no-op.

(An intrinsic that in 1.x wrapped a call in `try { ... } catch (MiniscriptException&)`
has no exception to catch in MS2 — replace the try/catch with a status check.)

## Calling back into MiniScript from native code (`RunFunction`)

Sometimes a host needs to call a MiniScript function *value* and get its result
**synchronously**, from inside native code — classically a C library callback
(e.g. raylib's `SetLoadFileDataCallback` / `SetTraceLogCallback`, which call your
C function mid-operation and need the result immediately).  MS1 did this by
building a TAC invoker and single-stepping the VM (`GetTopContext`/`Step`/temp
registers).  That surface is gone in MS2; use instead:

```cpp
Value Interpreter::RunFunction(Value funcRef, ValueList args);   // or vm.RunFunction(...)
```

It pushes a frame for `funcRef` and runs the VM *re-entrantly to completion* of
that one call, then restores the interrupted execution state and returns the
result.  It is safe to call from inside an intrinsic or a C callback (i.e. while
already nested in `vm.Run()`), and equally from outside one — between runs, or
after the program has ended.  Arguments bind positionally (missing → parameter
defaults, extra → runtime error); a runtime error raised by the callee is
surfaced on the outer run (which then stops and reports it).

`funcRef` may name a **script function or an intrinsic** (`@rnd`, `@abs`, `@str`).
That matters because a host taking a callback — a fill or map function, a sort
key, a trace hook — has no way to tell which kind it was handed, and no reason to
care: an intrinsic callee simply skips the re-entrant run and invokes its native
callback directly.  The one thing an intrinsic callee cannot do here is *defer*
(return a not-done `IntrinsicResult`, as `import` and `wait` do); there is no
outer loop to resume it, so that raises a runtime error rather than hanging.

Typical bridge shape (holding the `Interpreter` you captured via
`context.vm.GetInterpreter()` at registration time):

```cpp
if (IsNull(g_state.interpreter)) return false;          // no VM
Value result = g_state.interpreter.RunFunction(callback, args);
```

Note this differs from the `import` pattern: `import` can *defer* (return a
not-done `IntrinsicResult` and let the outer loop run the module, reading
`vm.ManualCallResult` on re-entry).  A C callback cannot unwind and re-enter, so
it must run to completion in place — that's what `RunFunction` does.  Don't reach
for `RunFunction` when a deferred `IntrinsicResult` would do; it's specifically
for the can't-unwind case.

For the same reason, the callee itself cannot wait: there is no later in which to
resume it.  If it calls `yield`, or any intrinsic that returns a not-done result
(`wait`, `exec` on a process still running, `import`, or a host intrinsic of
your own), `RunFunction` raises a runtime error ("... can't be used inside a
synchronous callback") and returns null, leaving the VM stopped with that error.
`RunFunction` does not disturb the outer script's `vm.yielding` flag, so it is
fine to call between frames while the script is paused at a `yield`.

## Calling a script function from an intrinsic, asynchronously (`PushCall`)

When the caller *is* an intrinsic (a sort with a key function, a map/filter
helper, an event dispatcher), don't use `RunFunction`; use `PushCall`, which
lets the callback run as ordinary script code: it may `yield`, `wait` or
`import`, and its instructions count against the host's time slice.

```cpp
bool vm.PushCall(Value funcRef, ValueList args);                    // plain call
bool vm.PushCall(Value funcRef, ValueList args, Value self);         // as a method; super = self.__isa
bool vm.PushCall(Value funcRef, ValueList args, Value self, Value super);
bool vm.PushMethodCall(Value obj, String methodName, ValueList args);  // obj.methodName(args)
```

The pattern is the same one `import` uses: push the call, return a **not-done**
result, and you will be re-invoked (with that partial result) once the callee
returns, finding its return value in `vm.ManualCallResult`.  You may then push
another call, or finish.  For example, calling `func` on each element of a list:

```cpp
Value items = ctx.GetArg(1);
Value results;
if (partialResult.done) {                  // first call
    results = Value::make_list(4);
} else {                                   // a pushed call has returned
    results = partialResult.result;
    results.Push(ctx.vm.ManualCallResult);
}
int i = results.ListCount();
if (i >= items.ListCount()) return IntrinsicResult(results);
ValueList args;  args.Add(items.ListGet(i));
if (!ctx.vm.PushCall(ctx.GetArg(0), args)) return IntrinsicResult::Null;  // error raised
return IntrinsicResult(results, false);
```

Details:

- Any function value works, closures included; missing arguments take the
  callee's defaults, and extra ones are a runtime error.
- `PushMethodCall` finds the method as a dot-call would (up the `__isa` chain,
  or in the type map for a list, string, number or map) and binds `self` and
  `super` to match.  If the member is not a function, its value is the result.
  With `PushCall`, a `self` without a `super` gets the `super` a dot-call would
  bind: the `__isa` of whichever map in `self`'s `__isa` chain (starting with
  `self` itself) holds `funcRef`.  Function values are matched by identity, so
  this works for one fetched from the object or its class; if `funcRef` is not
  found there, `super` is `self.__isa`.
- If the callee is itself an intrinsic (`@abs`), it is simply called, and you
  are re-invoked at once with its result.
- Push only one call per invocation, and always return not-done after a push;
  otherwise you get a runtime error.  The `bool` result is false only if the
  call could not be made, in which case a runtime error has been raised.
- Inside `RunFunction` nothing can be resumed, so pushing a call to a *script*
  function there is a runtime error (an intrinsic callee still works).

## Opaque Handles (wrapping native pointers)

MS1 wrapped native resources with a `RefCountedStorage` subclass and
`Value::NewHandle(new MyStorage(...))`, reading the pointer back via
`value.data.ref`.  MS2 models a handle as a first-class GC value with a
**finalizer** callback (invoked when the handle is collected), and there is no
`RefCountedStorage`.  Use the `Value::NewHandle` / `HandlePtr` wrappers:

```cpp
// MiniScript 1.x:
//   class FileHandle : public RefCountedStorage { FILE* f; ~FileHandle(){ if(f) fclose(f);} };
//   Value h = Value::NewHandle(new FileHandle(fp));
//   FileHandle* s = (FileHandle*)h.data.ref;
// MiniScript 2:
struct FileHandle { FILE* f; FileHandle(FILE* x):f(x){} ~FileHandle(){ if(f) fclose(f);} };
Value h = Value::NewHandle(new FileHandle(fp), [](void* p){ delete (FileHandle*)p; });
FileHandle* s = (FileHandle*)h.HandlePtr();      // null if h is not a handle
if (h.Type() == ValueType::Handle) { ... }
```

The finalizer runs during garbage collection, so it replaces MS1's
destructor-on-last-release; do your `fclose`/`free`/`delete` there.

If the handle owns a sizeable buffer, pass its size as a third argument,
`Value::NewHandle(ptr, finalizer, bytes)`.  Those bytes then count toward the
GC's byte trigger (so a script making many large buffers is collected promptly)
and toward the memory use and limit of the VM that holds the handle.  If the
host later resizes that buffer, report the new size with
`h.SetHandleBytes(newBytes)`; growth counts as an allocation, and the
VM's memory use reflects the new size as of the next collection.  (If you only
need to stash a raw pointer as data — not own a resource — you can still just
store it as a number, e.g. `Value((double)(intptr_t)ptr)`.)

## Don't construct string `Value`s (or `String`s) at static-init time

MS1's `SimpleString` was refcounted, so a namespace-scope constant like
```cpp
static Value _handle("_handle");        // MS1: fine
static String kLittleEndian("littleEndian");
```
was safe.  In MS2, string `Value`s are **GC-allocated**, and the `GCManager` is
itself initialized at load time — so a global whose constructor calls
`make_string`/`Value(const char*)` may run **before the GC exists**, giving a
crash in `GCManager::NewString` / `GCSetBaseStorage::AllocItem` during dyld's
initializer phase (before `main`).  (MS2's own string constants like
`Value::emptyString` sidestep this by being declared as placeholders and
assigned real strings from an explicit init function that runs after the GC.)

Fix: build such constants **lazily on first use**, when the GC is up:
```cpp
static const Value& handleKey() { static Value k("_handle"); return k; }
// ...use handleKey() instead of _handle
```
(You could instead assign the statics inside your `Add…Intrinsics()` setup
function, which also runs after GC init.)

**How long a string `Value` lives without rooting** depends on its length:

| Byte length                | Where it lives                        | Lifetime |
|----------------------------|---------------------------------------|----------|
| ≤ 5 (`TINY_STRING_MAX_LEN`)| inline in the `Value` bits            | immortal — allocates nothing |
| 6 … 127 (`InternThreshold`)| `GCManager::InternedStrings`, deduplicated | **semi-immortal**: swept only by a *full* collection |
| ≥ 128                      | `GCManager::BigStrings`               | collected like any other GC object |

So a lazily built key constant such as `static Value k("_handle")` is interned
and survives ordinary collection cycles.  That is what makes the pattern
workable — but "semi-immortal" is not "immortal": `FullCollectGarbage()` does
sweep the interned set, and script reaches it through `gc.collect(true)` and
through `reset`.  A key constant that is reachable from nothing else will be
freed by either.

In practice these constants are usually also reachable, because the same
`Value` gets stored into a map that *is* rooted — e.g. a class prototype built
with `classMap.SetValue(kHandle(), Value::Null)`, where `StaticMap(classMap)`
marks the key too.  Prefer to arrange that deliberately (you usually want the
field on the prototype anyway, so `isa` reports it).  If a constant only ever
reaches per-instance maps, root it explicitly:

```cpp
static const Value& handleKey() {
	static Value k = [] { Value v("_handle"); GCManager::AddRoot(v); return v; }();
	return k;
}
```

Interning also makes equal strings **canonical**: identical bytes under 128
produce the identical `Value`, so equality and hashing are bit comparisons, and
a map key built at run time (`"dyn" + "amic"`) is the same key as the literal
`"dynamic"`.  Do not rely on the reverse — two `Value`s with different bits can
still be equal strings, once either side is 128 bytes or longer.

## Value Types and Small Gotchas

- **String Values are implicit again.**  `Value("literal")` and
  `Value(someString)` both work (the `const char*` constructor is no longer
  `explicit`), so map keys like `d.SetValue("width", v)` need no change.
- **`value.type` → `value.Type()`.**  MS2 has no `type` field; use the accessor,
  which returns a `ValueType` (`Null, Number, String, List, Map, Function,
  Handle, Error` — note `Error` is new).  So `v.type == ValueType::Map` becomes
  `v.Type() == ValueType::Map`.  (Idiomatic MS2 also offers `v.IsMap()`,
  `v.IsList()`, `v.IsNull()`, … predicates.)
- **Integer widths.**  `Value` has constructors for `int`, `unsigned`, and
  `double`, but not `long`/`long long`/`size_t`/`off_t`, which are therefore
  *ambiguous*.  Cast wide integers explicitly: `Value((double)fileSize)`.
- **`Value::GetString()` → `Value::ToString()`**; **`list.Item(i)` → `list[i]`**.
- **`Value::null` → `Value::Null`** (capital N, matching C#).
- **Getting a `const char*` from a Value: use `Value::c_str()`.**
  `value.ToString().c_str()` is a **use-after-free**: `ToString()` returns a
  *temporary* `String` that owns its bytes (shared_ptr), so a `const char*` taken
  from it dangles once the full-expression ends. This bit MS1 host code that did
  `const char* s = ctx.GetVar("x").ToString().c_str();` and used `s` on a later
  line (it may have pointed at stable storage in MS1; in MS2 it's a UAF, often
  surfacing only once *more* allocation happens between — e.g. a re-entrant
  callback). Prefer the safe accessor:
  ```cpp
  const char* s = ctx.GetVar("x").c_str();   // valid until this intrinsic returns
  SomeCFunc(s);
  ```
  `Value::c_str()` copies the bytes into a per-call arena (see
  `core/cstr_arena.h`) and returns a pointer **valid until the current native
  (intrinsic) call returns** — handles any value type, any length, and lets you
  hold several at once (`TextFindIndex(a.c_str(), b.c_str())`). Don't stash the
  pointer past the call; if you need it longer, copy into a `String`/`std::string`.
  (The old "hold the `String` in a named local" idiom still works and is right
  when the value must outlive the call — e.g. a cached handle. And passing
  `.ToString().c_str()` *directly as a call argument* is safe, since the temporary
  lives until that call returns; only a stored pointer outliving it is the bug.)

  **Calling `c_str()` outside an intrinsic** (host main loop, setup code): the
  pointer never dangles, but there's no per-call bracket to reclaim it, so
  repeated use accumulates. Wrap such blocks in a `CStrArena::Scope` (RAII: marks
  on entry, rewinds on exit) — the manual equivalent of the intrinsic bracket —
  or call `CStrArena::ResetAll()` at a safe point (e.g. once per frame). A pointer
  may safely span a `vm.RunUntilDone()` call; the arena is not reset per Run batch.

## Mechanical search-and-replace cheat sheet

Most of a module ports with these textual substitutions (verify each in context):

| MiniScript 1.x                         | MiniScript 2                              |
|----------------------------------------|-------------------------------------------|
| `#include "Miniscript*.h"`, `SimpleString.h` | `#include "miniscript.h"`           |
| `Intrinsic *i = Intrinsic::Create(...)`| `Intrinsic i = Intrinsic::Create(...)`    |
| `i->AddParam(...)`, `i->GetFunc()`     | `i.AddParam(...)`, `i.GetFunc()`          |
| `i->code = <lambda>;`                  | `i.set_Code(<lambda>);`                   |
| `Context *context`, `context->X`       | `Context context`, `context.X`            |
| `value.type == ValueType::Map`         | `value.Type() == ValueType::Map`          |
| `Value::null`                          | `Value::Null`                             |
| `Value(freshDict)` / `Value(freshList)`| `DynamicMap(freshDict)` / `DynamicList(freshList)` |
| `IntrinsicResult(ModuleDict())`        | `IntrinsicResult(StaticMap(ModuleDict()))`|
| `RuntimeException("m").raise();`       | `context.vm.RaiseRuntimeError("m"); return IntrinsicResult::Null;` |
| `d.GetIterator()` / `ValueDictIterator`| `for (Value k : d.Keys())` + `d.Lookup(k, Value::Null)` |
| `Value::NewHandle(new S(...))`         | `Value::NewHandle(new S(...), [](void*p){delete (S*)p;})` |
| `v.data.ref`                           | `v.HandlePtr()`                           |
| `try { ... } catch (MiniscriptException&)` | remove; check status / error-return   |
