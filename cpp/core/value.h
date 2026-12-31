// value.h
//
// NaN-boxed 8-byte dynamic Value type. All non-immediate types (strings,
// lists, maps, errors, funcrefs, handles) carry a (gcSet, itemIndex) pair
// packed into the lower 35 bits, dispatched by GCManager (see GCManager.h).
//
// Bit layout (matches cs/Value.cs and cs/GCManager.cs):
//   valid double  : top 16 bits < 0xFFF9 (includes ±inf and ±NaN)
//   null          : 0xFFF9_0000_0000_0000
//   GC object     : 0xFFFE_0000_000G_IIII_IIII
//                     bits 34-32 = GCSet index (0-6; see the *_SET defines)
//                     bits 31-0  = item index within that GCSet
//                     bits 47-35 = reserved/unused
//   tiny string   : 0xFFFF_B4B3_B2B1_B0LL
//                     bits 47-8  = up to 5 UTF-8 *bytes* -- which is not the
//                                  same as 5 characters: a 4-byte character
//                                  such as an emoji still fits here
//                     bits  7-0  = length in bytes (0-5)

#ifndef NANBOX_H
#define NANBOX_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "hashing.h"
#include <type_traits>
// NOTE: This pulls the host-side String class (Layer 2B) into this VM-side
// (Layer 2A) header so that Value can expose String-typed methods (to_String,
// make_string(String), map_set(String), value_type_name) matching cs/Value.cs.
// This deliberately inverts the documented 2A/2B layering; layer_defs.h checks
// are currently disabled.  CS_String.h does not include value.h, so no cycle.
#include "CS_String.h"
// Likewise pull in the List/Dictionary templates (Layer 2B) so Value can expose
// the 1.x-compatible GetList()/GetDict() accessors, which return ValueList /
// ValueDict.  Both headers only forward-declare Value, so there is no cycle.
#include "CS_List.h"
#include "CS_Dictionary.h"

namespace MiniScript {

#define CORE_LAYER_2A

struct FuncDef;  // (was: namespace MiniScript { struct FuncDef; })
struct MapIterator;  // defined in value_map.h; returned by Value::map_iterator

// MiniScript 1.x-compatible value-type tag.  MS2 stores type information in the
// NaN-boxed payload rather than an enum field, and internally dispatches via the
// Is* predicates (IsNull/IsNumber/IsString/...).  This enum and the Value::Type()
// accessor below are a compatibility surface for host code written against the
// 1.x `value.type == ValueType::X` idiom.  `Error` is new in MS2 (there was no
// error value type in 1.x).
enum class ValueType {
	Null,
	Number,
	String,
	List,
	Map,
	Function,   // a funcref
	Handle,     // an opaque host pointer wrapped as a Value
	Error,      // new in MS2: a runtime error value
};

// NaN-boxed dynamic Value.  The sole data member `bits` holds the 64-bit
// payload: for numbers it is the IEEE-754 double bit pattern; for everything
// else it is a tagged encoding (see the layout notes at the top of this file).
//
// Value used to be a bare `typedef uint64_t`.  It is now a one-member struct so
// that host code (and, eventually, our own code) can hang methods and operators
// on it, the way cs/Value.cs and the MiniScript 1.x C++ API do.  It is
// deliberately kept trivially copyable and standard-layout, so it is still
// passed in a register exactly like the raw uint64_t it replaces (enforced by
// the static_asserts below).  Core code reaches the payload through `.bits`;
// everything else goes through the make_*/as_*/is_* free functions.
typedef struct Value {
    uint64_t bits;

    // MiniScript 1.x-compatible constructors.  The numeric and string ctors are
    // defined out-of-line below, where the NaN-box constants and the make_*
    // helpers are visible.  These mirror MiniScript 1.x: a default Value is
    // null, Value(1.0) is a number, Value("x") is a string.
    Value() noexcept;                 // null
    Value(double number) noexcept;    // a number
    Value(int i) noexcept;            // integer (delegates to double; prevents 0→null-ptr ambiguity)
    Value(unsigned int u) noexcept;   // unsigned integer (delegates to double)
    // Long overloads: needed because int32_t (our Int32) is `long` on some
    // toolchains (e.g. newlib/ARM), which would otherwise be ambiguous.
    Value(long i) noexcept;
    Value(unsigned long u) noexcept;
    Value(long long i) noexcept;
    Value(unsigned long long u) noexcept;
    // String constructors, mirroring MiniScript 1.x: a bare literal or a host
    // String both convert implicitly to a Value.  This is deliberately NOT
    // explicit -- 1.x host code relies heavily on `Value("literal")` and passing
    // strings where a Value is expected (e.g. map keys via SetValue).
    //
    // The one hazard of an implicit const char* ctor is a call f("x") where f is
    // overloaded on BOTH String and Value on the same receiver: the literal can
    // convert to either, so it is ambiguous.  In C# that never happens (string IS
    // String), so it is purely a transpilation artifact.  We handle it at the few
    // such functions by giving them an exact-match const char* overload (see
    // VM::RaiseRuntimeError) or by collapsing redundant overloads (see MapSet),
    // rather than by weakening this ctor.
    Value(const char* cString);          // a string (copies the C string)
    Value(const String& s);              // a string (from a host String)

    // Build a Value straight from its raw NaN-boxed payload.  This is the
    // internal escape hatch used by make_* and the Value:: static constants.
    // It is a named factory rather than a uint64_t constructor on purpose:
    // that keeps Value(0), Value(1.0), etc. unambiguous and meaning what they
    // do in 1.x.
    static constexpr Value fromBits(uint64_t rawBits) noexcept { return Value(rawBits, RawTag{}); }

    // MiniScript-semantic equality: a deep value comparison (numbers by value,
    // strings/lists/maps by content; see RecursiveEqual).  Defined out-of-line
    // below.  For a simple bitwise/reference identity check (same NaN-boxed
    // payload) use RefEquals instead.
    bool operator==(Value other) const;
    bool operator!=(Value other) const;

    // Deep MiniScript equality (the implementation behind operator==): numbers by
    // value, strings/lists/maps by content, other reference types by identity.
    // Walks lists/maps iteratively with a visited set so reference cycles
    // terminate instead of overflowing the stack.  Mirrors MS1 Value::RecursiveEqual.
    bool RecursiveEqual(Value rhs) const;

    // Simple bitwise/reference identity: true iff this and rhs have the exact
    // same NaN-boxed payload.  This is the fast pointer-identity comparison; it
    // does NOT do MiniScript-semantic (deep) equality -- use operator== for that.
    // Instance method, mirroring MiniScript 1.x.
    bool RefEquals(const Value& rhs) const { return bits == rhs.bits; }

    // MiniScript 1.x-style convenience accessors.  These are thin, zero-overhead
    // wrappers over the make_*/as_*/is_* free functions; they add no storage and
    // do not change how Value is passed.  Defined out-of-line at the bottom of
    // this header, where those free functions are visible.  (Heavier 1.x methods
    // such as GetString/GetList/GetDict, ToString, and SetElem/GetElem are
    // intentionally omitted here, to avoid pulling the String/List/Map/VM layers
    // into this low-level header.)
    inline double       DoubleValue() const noexcept;
    inline float        FloatValue()  const noexcept;
    inline int32_t      IntValue()    const noexcept;
    inline uint32_t     UIntValue()   const noexcept;
    inline bool         BoolValue()   const noexcept;
    inline bool         IsNull()      const noexcept;
    inline bool         IsNumber()    const noexcept;
    inline bool         IsString()    const noexcept;
    inline bool         IsList()      const noexcept;
    inline bool         IsMap()       const noexcept;
    inline bool         IsError()     const noexcept;
    inline bool         IsFuncRef()   const noexcept;
    inline bool         IsHandle()    const noexcept;
    inline bool         IsUnassigned()const noexcept;
    inline unsigned int Hash()        const noexcept;

    // ── Accessors & predicates (instance form, mirroring cs/Value.cs) ────────
    inline uint64_t     Bits()        const noexcept;
    inline int          GCSetIndex()  const noexcept;
    inline int          ItemIndex()   const noexcept;
    inline int          TinyLen()     const noexcept;
    inline bool         IsTinyString()const noexcept;
    inline bool         IsGCObject()  const noexcept;
    inline bool         IsHeapString()const noexcept;
    inline bool         IsInternedString() const noexcept;
    inline bool         IsInt()       const noexcept;
    inline int          AsInt()       const noexcept;
    inline double       AsDouble()    const noexcept;
    inline double       NumericVal()  const noexcept;
    String              TypeName()    const;

    // MiniScript 1.x-compatible type tag (see the ValueType enum above).  MS2
    // has no stored type field, so this is computed from the Is* predicates; it
    // is the accessor form of `value.type` from 1.x (host code: v.Type()).
    // Defined out-of-line in value.cpp.
    ValueType           Type()        const noexcept;

    // MiniScript 1.x-compatible container accessors: pull the backing ValueList
    // or ValueDict out of a list/map Value.  Both return a view that SHARES the
    // Value's underlying storage, so mutating the returned container writes back
    // to the Value (matching 1.x).  On a non-list / non-map Value they return a
    // null (unallocated) container.  Defined out-of-line in value.cpp.
    ValueList           GetList()     const;
    ValueDict           GetDict()     const;

    // 1.x-compatible map lookup: on a map Value, return the value stored for key,
    // or null if absent (or if this is not a map).  Convenience over the
    // out-parameter Lookup(Value, Value*) form below.  Defined in value.cpp.
    Value               Lookup(Value key) const;

    // 1.x-compatible opaque handles.  NewHandle wraps a raw host pointer in a
    // Handle Value; the finalizer is invoked (with the pointer) when the handle
    // is garbage-collected, so the host can release the native resource.
    // HandlePtr returns the wrapped pointer (or null if this is not a handle).
    // bytes, if given, is how much host memory ptr holds, so that it counts
    // toward memory use and VM memory limits (see GCManager's byte accounting).
    // SetHandleBytes updates that count after the host resizes the data (see
    // GCManager::SetHandleBytes); it does nothing if this is not a handle.
    // Thin wrappers over GCManager; defined in value.cpp.
    static Value        NewHandle(void* ptr, void (*finalizer)(void*), int64_t bytes = 0);
    void*               HandlePtr()   const;
    void                SetHandleBytes(int64_t bytes) const;

    // ── Static methods mirroring the C# Value API (cs/Value.cs) ──────────────
    // Transpiled code calls these as Value::make_string(...), etc.  These are
    // the canonical definitions; the matching free functions have been removed.
    static Value  make_gc(int gcSet, int itemIdx);
    static double AbsClamp01(double d);

    double        ToFuzzyBool() const;
    Value         Add(Value b) const;
    Value         Pow(Value b) const;
    Value         And(Value b) const;
    Value         Or(Value b) const;

    // Strings (instance form, mirroring cs/Value.cs)
    static Value  make_string(const char* str);
    static Value  make_string(const String& s);
    String        ToString(void* vm = nullptr) const;
    const char*   AsCString() const;
    Value         SetterKey() const;
    inline bool   IsSetterKey() const noexcept;
    inline bool   IsIsaKey() const noexcept;
    // Like ToString().c_str() but SAFE: copies the bytes into the per-call
    // CStrArena and returns a pointer valid until the current native (intrinsic)
    // call returns.  Use this at C-API boundaries instead of the dangling
    // ToString().c_str() idiom.  See cstr_arena.h.
    const char*   c_str() const;
    int           Length() const;
    int           StringIndexOf(Value needle, int start_pos) const;
    Value         Substring(int startIndex, int len) const;
    Value         StringSlice(int start, int end) const;
    Value         StringConcat(Value b) const;
    int           Compare(Value b) const;
    Value         Split(Value delimiter) const;
    Value         Replace(Value from, Value to) const;
    Value         StringInsert(int index, Value value) const;
    Value         Upper() const;
    Value         Lower() const;
    static Value  string_from_code_point(int codePoint);
    int           CodePoint() const;
    Value         SplitMax(Value delimiter, int maxCount) const;
    Value         ReplaceMax(Value search, Value replacement, int maxCount) const;
    Value         ToStringValue(void* vm = nullptr) const;
    Value         ToNumber() const;
    Value         Repr(void* vm = nullptr) const;
    static Value  value_current_stack_trace();

    // Lists (instance form, mirroring cs/Value.cs)
    static Value  make_list(int initial_capacity);
    int           ListCount() const;
    Value         ListGet(int index) const;
    void          ListSet(int index, Value item) const;
    void          Push(Value item) const;
    Value         Pop() const;
    Value         Pull() const;
    void          ListInsert(int index, Value item) const;
    bool          ListRemove(int index) const;
    int           ListIndexOf(Value item, int afterIdx) const;
    Value         ListJoin(Value delimiter) const;
    Value         ListSlice(int start, int end) const;
    Value         ListConcat(Value b) const;
    void          Sort(bool ascending) const;
    void          SortByKey(Value byKey, bool ascending) const;

    // Maps (instance form, mirroring cs/Value.cs)
    static Value  make_map(int initial_capacity);
    static Value  make_empty_map();
    int           MapCount() const;
    Value         MapGet(Value key) const;
    // Single map-set overload.  A String or const char* key/value converts to a
    // Value implicitly (see the Value ctors), so this one overload serves the
    // 1.x String-keyed convenience forms too -- and having a single overload
    // keeps `MapSet("literal", ...)` unambiguous now that Value(const char*) is
    // implicit.
    bool          MapSet(Value key, Value value) const;
    bool          HasKey(Value key) const;
    bool          TryGet(Value key, Value* out_value) const;
    bool          MapRemove(Value key) const;
    void          Clear() const;
    bool          Lookup(Value key, Value* out_value) const;
    bool          LookupWithOrigin(Value key, Value* out_value, Value* out_super) const;
    Value         MapConcat(Value b) const;
    Value         LastKey() const;
    Value         NthEntry(int n) const;
    int           IterNext(int iter) const;
    Value         IterEntry(int iter) const;
    MapIterator   Iterator() const;

    // VarMaps (take List<Value>, visible via CS_String.h -> CS_List.h)
    static Value  make_varmap(List<Value> registers, List<Value> names, int firstIndex, int count);
    void          MapToRegister(Value var_name, List<Value> registers, int reg_index) const;
    void          Gather() const;

    // Errors / funcrefs / freeze (instance form, mirroring cs/Value.cs)
    static Value  make_error(Value message, Value inner, Value stack, Value isa);
    Value         Message() const;
    Value         Inner() const;
    Value         Stack() const;
    Value         Isa() const;
    bool          IsaContains(Value base) const;
    static Value  make_funcref(MiniScript::FuncDef func, Value outerVars);
    MiniScript::FuncDef FunctionDef() const;
    Value         OuterVars() const;
    bool          IsFrozen() const;
    void          Freeze() const;
    Value         FrozenCopy() const;

    // Truth factory: returns Value::one for truthy, Value::zero for falsy.
    // A single overload on double covers all numeric types (bool, int, float, double).
    static Value Truth(double number);

    static Value null;           // DEPRECATED: used in MS 1.x; prefer Null for new code.
    static Value Null;           // null value (C#-compatible capitalization)
    static Value zero;           // 0
    static Value one;            // 1
    static Value emptyString;    // ""
    static Value magicIsA;       // "__isa"
    static int   magicIsAHash;   // Hash(magicIsA), for GCMap::TryGetH
    static Value keyString;      // "key"
    static Value valueString;    // "value"
    static Value implicitResult; // "_"
    static Value selfString;     // "self"
    static Value superString;    // "super"

    // Unassigned: a unique Value meaning "this location exists, but holds
    // nothing".  That is a different statement from null, which is a perfectly
    // good value for a variable to hold; it is the distinction that names[i]
    // encodes for registers.  The global slot table (Globals.g.h, from
    // cs/Globals.cs) stores this in slots whose name is not currently bound.
    //
    // It is a funcref rather than a new NaN-box tag, which costs nothing and
    // leaves this layout untouched: funcrefs compare by identity, and this one
    // is never handed out, so no value user code can construct is equal to it.
    //
    // It lives here, in the value layer, rather than on GCManager, because
    // GCManager.g.h includes this header -- so IsUnassigned() could not see it
    // the other way round.  GCManager::Init() allocates the funcref, assigns it
    // here, and roots it; until then this holds UNASSIGNED_POISON, a payload no
    // make_* ever produces, so IsUnassigned() is false for every real Value
    // rather than accidentally true for null.  Mirrors cs/Value.cs.
    static Value Unassigned;

	// Maximum number of elements a list (or characters a string) may hold.
	// Mirrors Value.MAX_COLLECTION_SIZE in cs/Value.cs.  Operations whose
	// result would exceed this raise a runtime error instead of attempting a
	// hopeless allocation.
	static int MAX_COLLECTION_SIZE;

	// Sentinel returned by map_iter_next when iteration is exhausted.
	// Mirrors Value.MAP_ITER_DONE in cs/Value.cs (Int32.MinValue).
	static int MAP_ITER_DONE;

  private:
    // Tag type that selects the raw-payload constructor (used only by fromBits).
    struct RawTag {};
    constexpr Value(uint64_t rawBits, RawTag) noexcept : bits(rawBits) {}
} Value;

static_assert(sizeof(Value) == 8, "Value must remain exactly 8 bytes");
static_assert(std::is_trivially_copyable<Value>::value,
    "Value must stay trivially copyable so it is still passed in a register");
static_assert(std::is_standard_layout<Value>::value,
    "Value must stay standard-layout");

// ── Tag bits ────────────────────────────────────────────────────────────
#define NANISH_MASK       0xFFFF000000000000ULL
// NULL_VALUE doubles as the is_double threshold (top 16 bits below it == double).
// It sits at 0xFFF9 so the negative infinity (0xFFF0) and negative quiet NaN
// (0xFFF8) bit patterns still classify as doubles; only 0xFFF9-0xFFFF is
// reserved for tags.  This lets make_double stay a branch-free bit copy.
#define NULL_VALUE        0xFFF9000000000000ULL
#define GC_TAG            0xFFFE000000000000ULL
#define TINY_STRING_TAG   0xFFFF000000000000ULL
// Placeholder payload for Value::Unassigned before GCManager::Init installs
// the real sentinel.  0xFFFA-0xFFFD are unused tags, so no make_* ever
// produces this and nothing compares equal to it.  Mirrors cs/Value.cs.
#define UNASSIGNED_POISON 0xFFFD000000000000ULL
// Mask covering top-16 tag bits plus the 3-bit GCSet field (bits 34-32).
#define GC_TYPE_MASK      (NANISH_MASK | 0x0000000700000000ULL)

#define TINY_STRING_MAX_LEN 5

// ── GCSet indices (IMPORTANT: must match cs/GCManager.cs constants) ────────────
#define STRING_SET   0
#define LIST_SET     1
#define MAP_SET      2
#define ERROR_SET    3
#define FUNCREF_SET  4
#define INTERNED_STRING_SET 5   // semi-immortal; swept only by a full collection
#define HANDLE_SET   6

// Composite tag patterns (top-16 + 3-bit set). Useful for legacy code.
#define STRING_TAG_PATTERN  (GC_TAG | ((uint64_t)STRING_SET  << 32))
#define LIST_TAG_PATTERN    (GC_TAG | ((uint64_t)LIST_SET    << 32))
#define MAP_TAG_PATTERN     (GC_TAG | ((uint64_t)MAP_SET     << 32))
#define ERROR_TAG_PATTERN   (GC_TAG | ((uint64_t)ERROR_SET   << 32))
#define FUNCREF_TAG_PATTERN (GC_TAG | ((uint64_t)FUNCREF_SET << 32))
#define HANDLE_TAG_PATTERN  (GC_TAG | ((uint64_t)HANDLE_SET  << 32))
#define INTERNED_STRING_TAG_PATTERN (GC_TAG | ((uint64_t)INTERNED_STRING_SET << 32))

// ── Common constant values ──────────────────────────────────────────────
// All constants are static members of Value (see struct declaration above).
// Call value_init_constants() once at startup to set the string-valued ones.
void value_init_constants(void);

// ── Accessors used by hot paths ─────────────────────────────────────────
inline uint64_t Value::Bits()       const noexcept { return bits; }
inline int Value::TinyLen()         const noexcept { return (int)(bits & 0xFF); }
inline int Value::GCSetIndex()      const noexcept { return (int)((bits >> 32) & 0x7); }
inline int Value::ItemIndex()       const noexcept { return (int)(uint32_t)bits; }

// ── Type predicates ─────────────────────────────────────────────────────

inline bool Value::IsInt() const noexcept {
    return false;  // legacy stub: int is no longer a separate type
}

inline bool Value::IsTinyString() const noexcept {
    return (bits & NANISH_MASK) == TINY_STRING_TAG;
}

// The property-setter key for this string: "x" -> "x=".  Mirrors
// Value.SetterKey() in cs/Value.cs; see notes/LANGUAGE_CHANGES.md.
//
// Every assignment to a map that has any setter builds one of these, so the
// common case is pure bit arithmetic.  A tiny string stores byte i at bit
// 8*(i+1) and its length in the low byte, with the slots above the length left
// zero, and TINY_STRING_TAG occupies only bits 48-63 -- so appending one ASCII
// byte is "bump the length, drop 0x3D into the next slot".  No UTF-8 decode, no
// allocation, no intern-table lookup.  Property names longer than four UTF-8
// bytes fall back to building the string.
inline Value Value::SetterKey() const {
    if (IsTinyString()) {
        int len = TinyLen();
        if (len <= 4) {
            return Value::fromBits((bits & ~(uint64_t)0xFF)
                                   | (uint64_t)(len + 1)
                                   | ((uint64_t)0x3D << (8 * (len + 1))));
        }
    }
    return Value::make_string(String(AsCString()) + "=");
}

// Whether this string is itself a property-setter key, i.e. ends in "=".
// Mirrors Value.IsSetterKey() in cs/Value.cs.
//
// The bit test is conclusive: '=' is ASCII (0x3D) and a UTF-8 continuation byte
// is always 0x80..0xBF, so a trailing 0x3D cannot be part of some other
// character.  The tiny-string layout puts byte i at bit 8*(i+1), so the last
// byte of a len-byte string sits at 8*len.
inline bool Value::IsSetterKey() const noexcept {
    if (IsTinyString()) {
        int len = TinyLen();
        if (len < 2) return false;
        return (int)((bits >> (8 * len)) & 0xFF) == 0x3D;
    }
    if (IsHeapString()) {
        const char* s = AsCString();
        size_t n = strlen(s);
        return n > 1 && s[n - 1] == '=';
    }
    return false;
}

// Whether this is the magic "__isa" key.  Mirrors Value.IsIsaKey() in
// cs/Value.cs.  Every write to a map asks this, so it must not allocate (as a
// content compare via string_equals would).  "__isa" is five UTF-8 bytes, so
// make_string always builds it as a tiny string, and tiny strings are canonical
// for their content -- the bitwise test settles every tiny key.  A heap string
// equal to "__isa" is not expected, but is checked for byte by byte; the first
// mismatch (or the terminator) ends the compare.
inline bool Value::IsIsaKey() const noexcept {
    if (RefEquals(magicIsA)) return true;
    if (!IsHeapString()) return false;
    const char* s = AsCString();
    return s[0] == '_' && s[1] == '_' && s[2] == 'i' && s[3] == 's'
        && s[4] == 'a' && s[5] == '\0';
}

inline bool Value::IsGCObject() const noexcept {
    return (bits & NANISH_MASK) == GC_TAG;
}

// A heap string lives in one of two GC sets: BigStrings (ordinary, swept every
// cycle) or InternedStrings (deduplicated and semi-immortal, swept only by a
// full collection).  Which set a string landed in is an allocation detail --
// every string operation must accept both -- so reach the storage through
// GCManager::GetString(v), never through GCManager::BigStrings directly.
inline bool Value::IsHeapString() const noexcept {
    uint64_t tag = bits & GC_TYPE_MASK;
    return tag == STRING_TAG_PATTERN || tag == INTERNED_STRING_TAG_PATTERN;
}

inline bool Value::IsInternedString() const noexcept {
    return (bits & GC_TYPE_MASK) == INTERNED_STRING_TAG_PATTERN;
}

// ── Forward declarations for runtime functions ──────────────────────────
extern Value string_sub(Value a, Value b);
extern Value string_concat(Value a, Value b);
extern Value string_repeat(Value a, int repeats, int extraChars);
extern const char* get_string_data_zerocopy(const Value* v_ptr, int* out_len);
extern int  string_compare(Value a, Value b);
extern bool string_equals(Value a, Value b);
extern int  string_length(Value v);
extern Value string_substring(Value str, int startIndex, int len);
extern Value list_concat(Value a, Value b);
extern Value map_concat(Value a, Value b);

// ── Numeric factory (immediate Value, no GC) ──────────────────────────
inline Value Value::make_gc(int gcSet, int itemIdx) {
    return Value::fromBits(GC_TAG | ((uint64_t)gcSet << 32) | (uint64_t)(uint32_t)itemIdx);
}

inline double Value::AsDouble() const noexcept {
    double d;
    memcpy(&d, this, sizeof d);
    return d;
}

inline int Value::AsInt() const noexcept { return (int32_t)AsDouble(); }

inline double Value::NumericVal() const noexcept {
    if (IsNumber()) return AsDouble();
    return 0.0;
}

// ── Error / FuncRef accessors (defined in value.cpp) ────────────────────
// These previously lived as inline pointer-decode helpers; now they
// dispatch through the GC manager.


// ── Tiny string buffer access ───────────────────────────────────────────
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    #define GET_VALUE_DATA_PTR(v_ptr) ((char*)(v_ptr))
    #define GET_VALUE_DATA_PTR_CONST(v_ptr) ((const char*)(v_ptr))
#else
    #define GET_VALUE_DATA_PTR(v_ptr) (((char*)(v_ptr)) + 2)
    #define GET_VALUE_DATA_PTR_CONST(v_ptr) (((const char*)(v_ptr)) + 2)
#endif

// ── Conversion ──────────────────────────────────────────────────────────
// (to_string / value_repr / to_number are now Value:: static methods.)
Value code_form(Value v, void* vm, int recursion_limit);

// Short-name lookup hook: called by code_form when printing a map/list that
// might be a known type or named global. Returns a string Value holding the
// short name, or Value::null if no match. Registered by the VM at init so we
// can avoid a hard dependency from value.cpp on the VM layer.
typedef Value (*ShortNameLookupFn)(void* vm, Value v);
void set_short_name_lookup(ShortNameLookupFn fn);

// Runtime-error constructor hook: builds a properly-typed runtime error Value
// (with the ErrorTypes.runtime __isa) from a message.  Registered by the VM at
// init so value.cpp (layer 2A) can produce the same error values as the higher
// ErrorTypes layer without depending on it.  If unset, value_make_runtime_error
// falls back to a plain make_error.
typedef Value (*RuntimeErrorMakerFn)(const char* message);
void set_runtime_error_maker(RuntimeErrorMakerFn fn);
Value value_make_runtime_error(const char* message);

// The error returned by an operator applied to types it doesn't support,
// e.g. `[1,2] + 3` or `1 + null`.  Twin of Value.value_operator_type_error.
Value value_operator_type_error(const char* op, Value a, Value b);

// Stack-trace hook: returns the active VM's current call stack as a Value (a
// frozen list of strings), or Value::null if there is no running VM.  Registered
// by the VM at init so layers below it (ErrorTypes, value ops) can attach an
// accurate stack trace to error values they create, without a hard dependency
// on the VM layer.
typedef Value (*StackTraceFn)();
void set_stack_trace_hook(StackTraceFn fn);
// (value_current_stack_trace is now a Value:: static method.)

// ── Arithmetic ──────────────────────────────────────────────────────────
// Each operator is an inline fast path for the common number-number case,
// with everything else (errors, strings, lists, maps, type errors) in an
// out-of-line *_slow function in value.cpp.  This keeps the code inlined into
// every VM arithmetic handler small, which matters: RunInner is one huge
// function, and inlined cold paths there cost register allocation and code
// layout in every hot handler.  A number is never an error, so testing for
// numbers first gives the same results as testing for errors first.
Value value_add_slow(Value a, Value b);
Value value_sub_slow(Value a, Value b);
Value value_mult_slow(Value a, Value b);
Value value_div_slow(Value a, Value b);
Value value_mod_slow(Value a, Value b);
Value value_pow_slow(Value a, Value b);

inline Value Value::Add(Value b) const {
    if (IsNumber() && b.IsNumber()) return Value(AsDouble() + b.AsDouble());
    return value_add_slow(*this, b);
}

inline Value operator-(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return Value(a.AsDouble() - b.AsDouble());
    return value_sub_slow(a, b);
}

inline bool operator<(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return a.AsDouble() < b.AsDouble();
    if (a.IsString() && b.IsString()) return string_compare(a, b) < 0;
    return false;
}
inline bool operator<=(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return a.AsDouble() <= b.AsDouble();
    if (a.IsString() && b.IsString()) return string_compare(a, b) <= 0;
    return false;
}
inline bool operator>(Value a, Value b)  { return !(a <= b); }
inline bool operator>=(Value a, Value b) { return !(a < b); }

extern Value value_mult_nonnumeric(Value a, Value b);
inline Value operator*(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return Value(a.AsDouble() * b.AsDouble());
    return value_mult_slow(a, b);
}

inline Value operator/(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return Value(a.AsDouble() / b.AsDouble());
    return value_div_slow(a, b);
}

inline Value operator%(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) return Value(fmod(a.AsDouble(), b.AsDouble()));
    return value_mod_slow(a, b);
}

inline Value Value::Pow(Value b) const {
    if (IsNumber() && b.IsNumber()) return Value(pow(AsDouble(), b.AsDouble()));
    return value_pow_slow(*this, b);
}

int  value_compare(Value a, Value b);

// MiniScript-semantic equality (deep) -- delegates to RecursiveEqual (defined in
// value.cpp).  RefEquals (in the struct) remains the bitwise/reference-identity
// comparison.
inline bool Value::operator==(Value other) const { return RecursiveEqual(other); }
inline bool Value::operator!=(Value other) const { return !RecursiveEqual(other); }

// ── Helpers / fuzzy logic ───────────────────────────────────────────────
inline double Value::ToFuzzyBool() const {
    if (IsNumber()) return AsDouble();
    return BoolValue() ? 1.0 : 0.0;
}

inline double Value::AbsClamp01(double d) {
    if (d < 0) d = -d;
    if (d > 1) return 1;
    return d;
}

inline Value Value::And(Value b) const {
    Value a = *this;
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    return Value(Value::AbsClamp01(a.ToFuzzyBool() * b.ToFuzzyBool()));
}

inline Value Value::Or(Value b) const {
    Value a = *this;
    if (a.IsError()) return b;
    if (b.IsError()) return b;
    double fA = a.ToFuzzyBool(), fB = b.ToFuzzyBool();
    return Value(Value::AbsClamp01(fA + fB - fA * fB));
}

inline Value operator!(Value a) {
    if (a.IsError()) return a;
    return Value(1.0 - Value::AbsClamp01(a.ToFuzzyBool()));
}

// ── Bitwise (legacy stubs; retained for compatibility) ──────────────────
Value value_xor(Value a, Value b);
Value value_unary(Value a);
Value value_shr(Value v, int shift);
Value value_shl(Value v, int shift);

// ── Hashing & frozen ────────────────────────────────────────────────────
// Hashing must agree with == (RecursiveEqual): values that compare equal must
// hash equal, or they can't be used as map keys.  Lists and maps compare by
// content, so they hash by content too -- but only down to VALUE_HASH_DEPTH
// levels of nesting; a collection below that contributes just its type and
// count.  The limit bounds the cost, and guarantees termination on cycles.
const int VALUE_HASH_DEPTH = 2;
uint32_t value_hash(Value v, int depth = VALUE_HASH_DEPTH);

// Content-aware Hash and equality overloads for Value, used by
// Dictionary<Value, Value>. Without these, Dictionary would fall back to
// bitwise hash/equality (via Hash(int) narrowing and uint64_t ==), which
// fails for heap-allocated strings/lists/maps whose bits differ across
// allocations even when their content is equal.
inline int Hash(Value v) {
    return (int)(value_hash(v) & 0x7FFFFFFFU);
}
inline bool DictKeyEqual(Value a, Value b) {
    return a.RecursiveEqual(b);
}

// ── MiniScript 1.x-compatible constructors (declared in struct Value) ──────
// Defined here, where NULL_VALUE and the make_* helpers are visible.  A default
// Value is null; Value(1.0) is a number; Value("x") copies the C string.
inline Value::Value() noexcept : bits(NULL_VALUE) {}
inline Value::Value(double number) noexcept { memcpy(&bits, &number, sizeof bits); }
inline Value::Value(int i) noexcept { double d = (double)i; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(unsigned int u) noexcept { double d = (double)u; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(long i) noexcept { double d = (double)i; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(unsigned long u) noexcept { double d = (double)u; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(long long i) noexcept { double d = (double)i; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(unsigned long long u) noexcept { double d = (double)u; memcpy(&bits, &d, sizeof bits); }
inline Value::Value(const char* cString) { *this = Value::make_string(cString); }
inline Value::Value(const String& s) { *this = Value::make_string(s); }

// Truth factory: any numeric type converts to double via standard conversion.
// 0.0 / false → Value::zero, anything else → a number value.
inline Value Value::Truth(double number) { return Value(number); }
//inline Value Value::Truth(Boolean b) { return Value((double)b); }

// ── MiniScript 1.x-style convenience accessors (declared in struct Value) ──
// Out-of-line so they can see the tag constants and helper predicates declared
// earlier in this header.  Each compiles to the same code as the corresponding
// free-function call, so it is convenience only.
inline bool Value::IsNull()    const noexcept { return bits == NULL_VALUE; }
inline bool Value::IsNumber()  const noexcept { return (bits & NANISH_MASK) < NULL_VALUE; }
inline bool Value::IsString()  const noexcept { return IsTinyString() || IsHeapString(); }
inline bool Value::IsList()    const noexcept { return (bits & GC_TYPE_MASK) == LIST_TAG_PATTERN; }
inline bool Value::IsMap()     const noexcept { return (bits & GC_TYPE_MASK) == MAP_TAG_PATTERN; }
inline bool Value::IsError()   const noexcept { return (bits & GC_TYPE_MASK) == ERROR_TAG_PATTERN; }
inline bool Value::IsFuncRef() const noexcept { return (bits & GC_TYPE_MASK) == FUNCREF_TAG_PATTERN; }
inline bool Value::IsHandle()  const noexcept { return (bits & GC_TYPE_MASK) == HANDLE_TAG_PATTERN; }
// True only for the one unique "exists but holds nothing" Value.  Distinct
// from IsNull(): null is a value a variable may legitimately hold.  Must
// never be true for anything user code can see -- every read path out of a
// slot has to test this and report the location as undefined instead.
inline bool Value::IsUnassigned() const noexcept { return bits == Unassigned.bits; }
inline bool Value::BoolValue() const noexcept {
    if (IsNull()) return false;
    if (IsNumber()) return AsDouble() != 0.0;
    if (IsString()) return Length() != 0;
    if (IsList()) return ListCount() != 0;
    if (IsMap()) return MapCount() != 0;
    return true;
}
inline double       Value::DoubleValue() const noexcept { return IsNumber() ? AsDouble() : 0.0; }
inline float        Value::FloatValue()  const noexcept { return (float)DoubleValue(); }
inline int32_t      Value::IntValue()    const noexcept { return (int32_t)DoubleValue(); }
inline uint32_t     Value::UIntValue()   const noexcept { return (uint32_t)DoubleValue(); }
inline unsigned int Value::Hash()        const noexcept { return value_hash(*this); }

// A funcref Value pairs a FuncDef with an optional captured-variable map.
// Declared with C++ linkage (FuncDef is a C++ type, defined in FuncDef.g.h).

// ── String-typed Value methods (need the host String class) ──────────────
// These mirror cs/Value.cs.  Defined inline here since String is now visible.
inline Value Value::make_string(const String& s) { return Value::make_string(s.c_str()); }

inline String Value::ToString(void* vm) const {
    return String(ToStringValue(vm).AsCString());
}

// Hand-written twin of Value.TypeName (Value.cs is CS_ONLY, so it
// is not transpiled).  Keep in sync with the C# version.
inline String Value::TypeName() const {
    if (IsNumber()) return String("number");
    if (IsString()) return String("string");
    if (IsList()) return String("list");
    if (IsMap()) return String("map");
    if (IsFuncRef()) return String("funcRef");
    if (IsError()) return String("error");
    if (IsHandle()) return String("handle");
    if (IsNull()) return String("null");
    return String("unknown");
}

}  // namespace MiniScript

#endif // NANBOX_H
