// value.cpp — runtime utilities, error/funcref accessors, code_form, etc.
//
// Most logic is unchanged from the legacy value.c. Error and FuncRef
// accessors now dispatch through GCManager instead of pointer decoding.

#include "value.h"
#include "value_string.h"
#include "value_list.h"
#include "value_map.h"
#include "vm_error.h"
#include "GCManager.g.h"
#include "hashing.h"

#include "layer_defs.h"
#if LAYER_2A_HIGHER
#error "value.cpp (Layer 2A) cannot depend on higher layers (3A, 4)"
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <climits>
#include <unordered_map>
#include <string>
#include <vector>

namespace MiniScript {

using MiniScript::GCManager;
using MiniScript::GCList;
using MiniScript::GCMap;
using MiniScript::GCError;
using MiniScript::GCFunction;

// MiniScript 1.x-compatible type tag, computed from the Is* predicates.
// See the ValueType enum and Value::Type() declaration in value.h.
ValueType Value::Type() const noexcept {
	if (IsNumber())  return ValueType::Number;
	if (IsNull())    return ValueType::Null;
	if (IsString())  return ValueType::String;
	if (IsList())    return ValueType::List;
	if (IsMap())     return ValueType::Map;
	if (IsFuncRef()) return ValueType::Function;
	if (IsHandle())  return ValueType::Handle;
	if (IsError())   return ValueType::Error;
	return ValueType::Null;
}

// MiniScript 1.x-compatible container accessors (see value.h).  Both share the
// Value's backing storage, so mutations write back to the Value.
ValueDict Value::GetDict() const {
	if (!IsMap()) return ValueDict();          // null dict for non-maps
	return GCManager::GetMap(*this).Items;     // Dictionary shares its table
}
ValueList Value::GetList() const {
	if (!IsList()) return ValueList();         // null list for non-lists
	GCList gl = GCManager::GetList(*this);
	if (gl.Computed) {
		// A computed list (e.g. a range) has no real element vector; materialize
		// it and write the now-materialized GCList struct back, so the Value and
		// the returned ValueList share the same real storage.
		gl.Materialize();
		GCManager::Lists.Set(ItemIndex(), gl);
	}
	return gl.Items;                           // List<Value> shares the vector
}

// 1.x-compatible single-argument map lookup (see value.h).
Value Value::Lookup(Value key) const {
	Value out;
	if (Lookup(key, &out)) return out;
	return Value::Null;
}

// 1.x-compatible opaque handle helpers (see value.h).
Value Value::NewHandle(void* ptr, void (*finalizer)(void*), int64_t bytes) {
	return GCManager::NewHandle(ptr, finalizer, bytes);
}
void* Value::HandlePtr() const {
	if (!IsHandle()) return nullptr;
	return GCManager::GetHandle(*this).UserData;
}
void Value::SetHandleBytes(int64_t bytes) const {
	GCManager::SetHandleBytes(*this, bytes);
}


// ── Constants ───────────────────────────────────────────────────────────
// Static members of Value (declared in value.h).  The immediate ones are
// constant-initialized; the string ones are set in value_init_constants().
Value Value::null           = Value::fromBits(NULL_VALUE);
Value Value::Null           = Value::fromBits(NULL_VALUE);
Value Value::zero           = Value::fromBits(0x0000000000000000ULL);
Value Value::one            = Value::fromBits(0x3FF0000000000000ULL);
Value Value::emptyString    = Value::fromBits(TINY_STRING_TAG);
Value Value::magicIsA       = Value::fromBits(NULL_VALUE);
Value Value::keyString      = Value::fromBits(NULL_VALUE);
Value Value::valueString    = Value::fromBits(NULL_VALUE);
Value Value::implicitResult = Value::fromBits(NULL_VALUE);
Value Value::selfString     = Value::fromBits(NULL_VALUE);
Value Value::superString    = Value::fromBits(NULL_VALUE);
int   Value::magicIsAHash   = 0;   // Hash(magicIsA), set with it below
// Poisoned until GCManager::Init installs the real sentinel (see value.h).
Value Value::Unassigned     = Value::fromBits(UNASSIGNED_POISON);

int Value::MAX_COLLECTION_SIZE = 0x7FFFFFFF;
int Value::MAP_ITER_DONE = (-2147483647 - 1);  // INT_MIN; mirrors cs/Value.cs

void value_init_constants(void) {
    Value::magicIsA       = Value::make_string("__isa");
    Value::magicIsAHash   = Hash(Value::magicIsA);
    Value::keyString      = Value::make_string("key");
    Value::valueString    = Value::make_string("value");
    Value::implicitResult = Value::make_string("_");
    Value::selfString     = Value::make_string("self");
    Value::superString    = Value::make_string("super");
}

// ── Error accessors ─────────────────────────────────────────────────────

Value Value::make_error(Value message, Value inner, Value stack, Value isa) {
    if (stack.IsNull()) {
        stack = Value::make_list(0);
        stack.Freeze();
    }
    return GCManager::NewError(message, inner, stack, isa);
}

Value Value::Message() const {
    Value v = *this;
    if (!v.IsError()) return Value::null;
    return GCManager::Errors.Get(v.ItemIndex()).Message;
}

Value Value::Inner() const {
    Value v = *this;
    if (!v.IsError()) return Value::null;
    return GCManager::Errors.Get(v.ItemIndex()).Inner;
}

Value Value::Stack() const {
    Value v = *this;
    if (!v.IsError()) return Value::null;
    return GCManager::Errors.Get(v.ItemIndex()).Stack;
}

Value Value::Isa() const {
    Value v = *this;
    if (!v.IsError()) return Value::null;
    return GCManager::Errors.Get(v.ItemIndex()).Isa;
}

// True if `base` is this value or anywhere along its error __isa chain.
// The walk starts at this value rather than at its Isa, so the relation is
// reflexive.  (The `isa` operator is not, so ISA_rA_rB_rC starts from the
// left operand's Isa instead.)  Keep this in step with
// Value.IsaContains in cs/Value.cs, which is hand-mirrored, not generated.
bool Value::IsaContains(Value base) const {
    Value current = *this;
    for (int depth = 0; depth < 256; depth++) {
        if (current.IsNull()) return false;
        if (current.RefEquals(base)) return true;
        if (!current.IsError()) return false;
        current = GCManager::Errors.Get(current.ItemIndex()).Isa;
    }
    return false;
}

// ── FuncRef accessors ───────────────────────────────────────────────────


Value Value::make_funcref(MiniScript::FuncDef func, Value outerVars) {
    return GCManager::NewFuncRef(func, outerVars);
}

MiniScript::FuncDef Value::FunctionDef() const {
    Value v = *this;
    if (!v.IsFuncRef()) return MiniScript::FuncDef();
    return GCManager::Functions.Get(v.ItemIndex()).Func;
}


Value Value::OuterVars() const {
    Value v = *this;
    if (!v.IsFuncRef()) return Value::null;
    return GCManager::Functions.Get(v.ItemIndex()).OuterVars;
}

// ── Arithmetic helpers ──────────────────────────────────────────────────

Value value_mult_nonnumeric(Value a, Value b) {
    if (a.IsString() && b.IsNumber()) {
        double factor = b.AsDouble();
        int factorClass = std::fpclassify(factor);
        if (factorClass == FP_NAN || factorClass == FP_INFINITE) {
            return value_make_runtime_error("can't repeat a string a non-finite number of times");
        }
        if (factor <= 0) return Value::emptyString;
        if (a.Length() * factor > Value::MAX_COLLECTION_SIZE) {
            return value_make_runtime_error("string too large (exceeds maximum size)");
        }
        int repeats = (int)factor;
        int extraChars = (int)(a.Length() * (factor - repeats));
        Value result = string_repeat(a, repeats, extraChars);
        if (result.IsNull()) {
            return value_make_runtime_error("string too large (exceeds maximum size)");
        }
        return result;
    }
    if (a.IsList() && b.IsNumber()) {
        double factor = b.AsDouble();
        int factorClass = std::fpclassify(factor);
        if (factorClass == FP_NAN || factorClass == FP_INFINITE) {
            return value_make_runtime_error("can't repeat a list a non-finite number of times");
        }
        int len = a.ListCount();
        if (factor <= 0 || len == 0) return Value::make_list(0);
        if (len * factor > Value::MAX_COLLECTION_SIZE) {
            return value_make_runtime_error("list too large (exceeds maximum size)");
        }
        int fullCopies = (int)factor;
        int extraItems = (int)(len * (factor - fullCopies));
        // Fast path: a single immutable element repeated a whole number of
        // times becomes a computed list (null increment => repeat the base).
        if (len == 1 && extraItems == 0) {
            Value elem = a.ListGet(0);
            if (elem.IsNumber() || elem.IsString() || elem.IsNull() || elem.IsFrozen()) {
                return GCManager::NewComputedList(elem, Value::null, fullCopies);
            }
        }
        Value result = Value::make_list(fullCopies * len + extraItems);
        for (int c = 0; c < fullCopies; c++)
            for (int i = 0; i < len; i++) result.Push(a.ListGet(i));
        for (int i = 0; i < extraItems; i++) result.Push(a.ListGet(i));
        return result;
    }
    return value_operator_type_error("*", a, b);
}

// Scalar (non-collection) equality: numbers by value, strings by content,
// null with null, and everything else (funcref/error/handle) by reference
// identity.  Lists and maps are NOT handled here -- RecursiveEqual walks them
// iteratively so that reference cycles cannot recurse forever.
static bool value_equal_scalar(Value a, Value b) {
    // Numbers compare by IEEE value, which must be checked BEFORE the bitwise-
    // identity fast path below: NaN is not equal to itself, yet two NaNs may
    // well have identical NaN-boxed payloads.
    if (a.IsNumber() || b.IsNumber())
        return a.IsNumber() && b.IsNumber() && a.AsDouble() == b.AsDouble();
    if (a.RefEquals(b)) return true;
    if (a.IsString() && b.IsString()) return string_equals(a, b);
    if (a.IsNull()   && b.IsNull())   return true;
    // Same-type non-container reference values compare by identity; since
    // RefEquals already failed above, two distinct such values are not equal.
    return false;
}

// A pair of Values to compare, used by RecursiveEqual's work-list below.
namespace {
    struct ValuePair {
        Value a;
        Value b;
        // Careful: compare with RefEquals, not == (deep), so that the visited
        // set can detect reference loops without recursing back into RecursiveEqual.
        bool ref_equal(const ValuePair& other) const {
            return a.RefEquals(other.a) && b.RefEquals(other.b);
        }
    };
    bool visited_contains(const std::vector<ValuePair>& visited, const ValuePair& p) {
        for (size_t i = 0; i < visited.size(); i++)
            if (visited[i].ref_equal(p)) return true;
        return false;
    }
}

// Deep MiniScript equality (the implementation behind operator==).  Scalars are
// compared directly; lists and maps are compared with an explicit work-list
// (toDo) and a visited set, mirroring MS1's Value::RecursiveEqual.  The visited
// set (compared by reference, not deep) means cyclic structures terminate
// instead of overflowing the stack.
bool Value::RecursiveEqual(Value rhs) const {
    Value a = *this, b = rhs;
    // Numbers first: NaN != NaN, so identical bits do not imply equality
    // (see value_equal_scalar).
    if (a.IsNumber() || b.IsNumber()) return value_equal_scalar(a, b);
    if (a.RefEquals(b)) return true;
    // Hot path: if neither side is a collection, no work-list is needed.
    if (!(a.IsList() || a.IsMap()) && !(b.IsList() || b.IsMap()))
        return value_equal_scalar(a, b);

    std::vector<ValuePair> toDo;
    std::vector<ValuePair> visited;
    ValuePair start; start.a = a; start.b = b;
    toDo.push_back(start);
    while (!toDo.empty()) {
        ValuePair pair = toDo.back();
        toDo.pop_back();
        visited.push_back(pair);
        Value pa = pair.a, pb = pair.b;
        if (pa.IsList()) {
            if (!pb.IsList()) return false;
            int aCount = pa.ListCount();
            if (pb.ListCount() != aCount) return false;
            if (pa.RefEquals(pb)) continue;  // same list object: nothing to do
            for (int i = 0; i < aCount; i++) {
                ValuePair np; np.a = pa.ListGet(i); np.b = pb.ListGet(i);
                if (!visited_contains(visited, np)) toDo.push_back(np);
            }
        } else if (pa.IsMap()) {
            if (!pb.IsMap()) return false;
            GCMap mA = GCManager::Maps.Get(pa.ItemIndex());
            GCMap mB = GCManager::Maps.Get(pb.ItemIndex());
            if (mA.Count() != mB.Count()) return false;
            if (pa.RefEquals(pb)) continue;  // same map object: nothing to do
            for (int i = mA.NextEntry(-1); i != -1; i = mA.NextEntry(i)) {
                Value bv;
                if (!mB.TryGet(mA.KeyAt(i), &bv)) return false;
                ValuePair np; np.a = mA.ValueAt(i); np.b = bv;
                if (!visited_contains(visited, np)) toDo.push_back(np);
            }
        } else {
            // No other types can recurse, so compare them directly.
            if (!value_equal_scalar(pa, pb)) return false;
        }
    }
    // Drained the work-list without finding any inequality: the values are equal.
    return true;
}

int value_compare(Value a, Value b) {
    if (a.IsNumber() && b.IsNumber()) {
        double da = a.NumericVal(), db = b.NumericVal();
        if (da < db) return -1;
        if (da > db) return 1;
        return 0;
    }
    if (a.IsString() && b.IsString()) return string_compare(a, b);
    int ta = a.IsNumber() ? 0 : a.IsString() ? 1 : 2;
    int tb = b.IsNumber() ? 0 : b.IsString() ? 1 : 2;
    return (ta < tb) ? -1 : (ta > tb) ? 1 : 0;
}

// ── Bitwise ops (cast to int64, operate, cast back to double) ────────────

Value value_xor(Value a, Value b) {
    return Value((double)((int64_t)a.AsDouble() ^ (int64_t)b.AsDouble()));
}
Value value_unary(Value a) {
    return Value((double)(~(int64_t)a.AsDouble()));
}
Value value_shr(Value v, int shift) {
    return Value((double)((int64_t)v.AsDouble() >> shift));
}
Value value_shl(Value v, int shift) {
    return Value((double)((int64_t)v.AsDouble() << shift));
}

// ── code_form / to_string / to_number ───────────────────────────────────

namespace {

ShortNameLookupFn g_short_name_lookup = nullptr;
RuntimeErrorMakerFn g_runtime_error_maker = nullptr;
StackTraceFn g_stack_trace_hook = nullptr;

Value find_short_name(void* vm, Value v) {
    if (!vm || !g_short_name_lookup) return Value::null;
    return g_short_name_lookup(vm, v);
}

// Format a double as the shortest decimal string in scientific notation that
// round-trips back to the same value, with the exponent normalized to at least
// two digits (e.g. "1.7014118346046924E+30", "1.234567E-07").  This mirrors the
// C# ShortestSci helper so both runtimes produce byte-identical output.
void format_shortest_sci(double value, char* buf) {
    char tmp[40];
    std::snprintf(tmp, sizeof tmp, "%.16E", value);
    for (int sig = 1; sig <= 17; sig++) {
        char cand[40];
        std::snprintf(cand, sizeof cand, "%.*E", sig - 1, value);
        if (std::strtod(cand, nullptr) == value) { std::strcpy(tmp, cand); break; }
    }
    // Normalize exponent to at least 2 digits (e.g. E+030 → E+30, E-8 → E-08).
    char* e = std::strchr(tmp, 'E');
    if (e) {
        size_t mlen = (size_t)(e - tmp) + 2;  // mantissa + 'E' + sign
        const char* digits = e + 2;
        while (*digits == '0' && *(digits + 1) != '\0') digits++;
        char expbuf[8];
        if (std::strlen(digits) < 2) std::snprintf(expbuf, sizeof expbuf, "0%s", digits);
        else                         std::snprintf(expbuf, sizeof expbuf, "%s", digits);
        std::memcpy(buf, tmp, mlen);
        std::strcpy(buf + mlen, expbuf);
    } else {
        std::strcpy(buf, tmp);
    }
}

void format_double(double value, char* buf) {
    if (std::isnan(value)) {
        // Match the C# formatter, which renders these as "NaN"/"Inf"/"-Inf"
        // (printf would give "nan"/"inf"/"-inf").
        std::strcpy(buf, "NaN");
        return;
    }
    if (std::isinf(value)) {
        std::strcpy(buf, value < 0 ? "-Inf" : "Inf");
        return;
    }
    if (std::fmod(value, 1.0) == 0.0) {
        // Integers up to 2^53 are represented exactly, so print them in plain
        // form.  Larger whole values have lost precision, so fall through to the
        // shortest round-trip scientific form.
        if (value <= 9007199254740992.0 && value >= -9007199254740992.0) {
            std::snprintf(buf, 32, "%.0f", value);
            if (std::strcmp(buf, "-0") == 0) { buf[0] = '0'; buf[1] = '\0'; }
        } else {
            format_shortest_sci(value, buf);
        }
    } else if (value > 1E10 || value < -1E10 || (value < 1E-6 && value > -1E-6)) {
        format_shortest_sci(value, buf);
    } else {
        std::snprintf(buf, 32, "%.6f", value);
        size_t i = std::strlen(buf) - 1;
        while (i > 1 && buf[i] == '0' && buf[i-1] != '.') i--;
        if (i + 1 < std::strlen(buf)) buf[i + 1] = '\0';
    }
}

Value quote_string(Value v) {
    const char* content = v.AsCString();
    if (!content) content = "";
    int quote_count = 0;
    for (const char* p = content; *p; p++) if (*p == '"') quote_count++;
    int orig_len = (int)std::strlen(content);
    int new_len = orig_len + 2 + quote_count;
    char* escaped = (char*)std::malloc((size_t)(new_len + 1));
    escaped[0] = '"';
    char* out = escaped + 1;
    for (const char* p = content; *p; p++) {
        if (*p == '"') { *out++ = '"'; *out++ = '"'; }
        else *out++ = *p;
    }
    *out++ = '"'; *out = '\0';
    Value result = Value::make_string(escaped);
    std::free(escaped);
    return result;
}

// Append the raw bytes of string Value s to out (nothing for a non-string).
void append_string_bytes(std::string& out, Value s) {
    int len = 0;
    const char* data = get_string_data_zerocopy(&s, &len);
    if (data && len > 0) out.append(data, (size_t)len);
}

// Append the code form of v to out.  Collections build their whole text in
// one buffer this way; concatenating string Values piece by piece instead
// copies the growing result at every step, which is quadratic in its length.
void code_form_append(std::string& out, Value v, void* vm, int recursion_limit) {
    if (v.IsNull()) { out += "null"; return; }
    if (v.IsNumber()) {
        char buf[32];
        format_double(v.AsDouble(), buf);
        out += buf;
        return;
    }
    if (v.IsString()) {
        int len = 0;
        const char* data = get_string_data_zerocopy(&v, &len);
        out += '"';
        for (int i = 0; i < len; i++) {
            if (data[i] == '"') out += "\"\"";
            else out += data[i];
        }
        out += '"';
        return;
    }

    if (v.IsList()) {
        if (recursion_limit == 0) { out += "[...]"; return; }
        if (recursion_limit > 0 && recursion_limit < 3 && vm != nullptr) {
            Value sn = find_short_name(vm, v);
            if (!sn.IsNull()) { append_string_bytes(out, sn); return; }
        }
        GCList list = GCManager::Lists.Get(v.ItemIndex());
        int listCount = list.Count();
        out += '[';
        for (int i = 0; i < listCount; i++) {
            if (i > 0) out += ", ";
            code_form_append(out, list.Get(i), vm, recursion_limit - 1);
        }
        out += ']';
        return;
    }

    if (v.IsMap()) {
        if (recursion_limit == 0) { out += "{...}"; return; }
        if (recursion_limit > 0 && recursion_limit < 3 && vm != nullptr) {
            Value sn = find_short_name(vm, v);
            if (!sn.IsNull()) { append_string_bytes(out, sn); return; }
        }
        GCMap m = GCManager::Maps.Get(v.ItemIndex());
        out += '{';
        bool first = true;
        for (int i = m.NextEntry(-1); i != -1; i = m.NextEntry(i)) {
            if (!first) out += ", ";
            first = false;
            int next_limit = recursion_limit - 1;
            Value key = m.KeyAt(i);
            if (key.RecursiveEqual(Value::magicIsA)) next_limit = 1;
            code_form_append(out, key, vm, next_limit);
            out += ": ";
            code_form_append(out, m.ValueAt(i), vm, next_limit);
        }
        out += '}';
        return;
    }

    if (v.IsFuncRef()) {
        // Approximate the code that creates the function: its parameter list
        // (with defaults), prefixed by "name=" unless it's anonymous (auto-
        // named "@f..." by the compiler).
        MiniScript::FuncDef fn = v.FunctionDef();
        if (IsNull(fn)) { out += "<funcref?>"; return; }
        List<Value> names = fn.ParamNames();
        List<Value> defaults = fn.ParamDefaults();
        String fname = fn.Name();
        if (!fname.Empty() && !fname.StartsWith("@")) {
            out += fname.c_str();
            out += '=';
        }
        out += "function(";
        for (int i = 0; i < names.Count(); i++) {
            if (i > 0) out += ", ";
            append_string_bytes(out, names[i]);
            Value def = defaults[i];
            if (!def.IsNull()) {
                out += '=';
                code_form_append(out, def, vm, recursion_limit - 1);
            }
        }
        out += ')';
        return;
    }

    if (v.IsError()) {
        Value msg = v.Message();
        if (msg.IsString()) { out += "error: "; append_string_bytes(out, msg); }
        else out += "error";
        return;
    }

    out += "<value>";
}

} // namespace

Value code_form(Value v, void* vm, int recursion_limit) {
    // Scalars come straight from their own formatters; anything that can
    // contain other values is built up in a single buffer.
    if (v.IsNull())   return Value::make_string("null");
    if (v.IsNumber()) {
        char buf[32];
        format_double(v.AsDouble(), buf);
        return Value::make_string(buf);
    }
    if (v.IsString()) return quote_string(v);

    std::string out;
    code_form_append(out, v, vm, recursion_limit);
    return make_string_n(out.data(), (int)out.size());
}

// Twin of Value.ListJoin in cs/Value.cs.  Elements and delimiter convert as
// ToString(null) does (strings as-is, anything else via code_form), but go
// straight into one buffer rather than through a temporary string per element.
Value Value::ListJoin(Value delimiter) const {
    Value self = *this;
    if (!self.IsList()) return Value::null;
    std::string delim;
    if (delimiter.IsNull()) delim = " ";
    else if (delimiter.IsString()) append_string_bytes(delim, delimiter);
    else code_form_append(delim, delimiter, nullptr, 3);

    GCList list = GCManager::Lists.Get(self.ItemIndex());
    int count = list.Count();
    std::string out;
    for (int i = 0; i < count; i++) {
        if (i > 0) out += delim;
        Value item = list.Computed ? list.Get(i) : list.Items[i];
        if (item.IsString()) append_string_bytes(out, item);
        else code_form_append(out, item, nullptr, 3);
    }
    return make_string_n(out.data(), (int)out.size());
}

Value Value::ToStringValue(void* vm) const {
    Value v = *this;
    if (v.IsString()) return v;
    return code_form(v, vm, 3);
}

Value Value::Repr(void* vm) const {
    Value v = *this;
    return code_form(v, vm, -1);
}

Value Value::ToNumber() const {
    Value v = *this;
    if (v.IsNumber()) return v;
    if (!v.IsString()) return Value::zero;
    int len;
    const char* str = get_string_data_zerocopy(&v, &len);
    if (!str || len == 0) return Value::zero;
    char* endptr;
    double result = std::strtod(str, &endptr);
    if (endptr == str) return Value::zero;
    while (endptr < str + len && (*endptr == ' ' || *endptr == '\t'
        || *endptr == '\n' || *endptr == '\r')) endptr++;
    if (endptr != str + len) return Value::zero;
    return Value(result);
}


uint32_t value_hash(Value v, int depth) {
    // Every string hashes by CONTENT, tiny or heap alike.  This must agree with
    // value_equal, which compares any two strings with string_equals (see the
    // IsString() branch there): if a tiny string and a heap string with the same
    // bytes hashed differently, they would be equal but land in different
    // buckets, and a map keyed by one could not be read with the other.
    // get_string_hash already handles both representations, running the same
    // FNV-1a over the same bytes either way.
    if (v.IsString())      return get_string_hash(v);
    if (v.IsList())        return list_hash(v, depth);
    if (v.IsMap())         return map_hash(v, depth);
    // 0 and -0 compare equal but differ in the sign bit, so hash -0 as 0.  (Only
    // zero is normalized: masking the sign bit of every number would make each
    // x collide with -x.)
    if (v.bits == 0x8000000000000000ULL) return uint64_hash(0);
    return uint64_hash(v.bits);
}

// ── Frozen ──────────────────────────────────────────────────────────────

bool Value::IsFrozen() const {
    Value v = *this;
    if (v.IsList()) return GCManager::Lists.GetRef(v.ItemIndex()).Frozen;
    if (v.IsMap())  return GCManager::Maps.GetRef(v.ItemIndex()).Frozen;
    return false;
}

void Value::Freeze() const {
    Value v = *this;
    if (v.IsList()) {
        int32_t idx = v.ItemIndex();
        GCList l = GCManager::Lists.Get(idx);
        if (l.Frozen) return;
        GCManager::Lists.SetFrozen(idx, true);
        if (l.Computed) {
            // Computed-list elements derive from an immutable base; freezing
            // the base covers them all without materializing the list.
            l.Get(0).Freeze();
        } else {
            int n = l.Count();
            for (int i = 0; i < n; i++) l.Get(i).Freeze();
        }
    } else if (v.IsMap()) {
        int32_t idx = v.ItemIndex();
        GCMap m = GCManager::Maps.Get(idx);
        if (m.Frozen) return;
        GCManager::Maps.SetFrozen(idx, true);
        for (int i = m.NextEntry(-1); i != -1; i = m.NextEntry(i)) {
            m.KeyAt(i).Freeze();
            m.ValueAt(i).Freeze();
        }
    }
}

// Copies are recorded by the identity (bits) of their originals, and each is
// recorded before its contents are copied, so a structure with reference
// cycles (or shared parts) is copied with the same shape, rather than
// recursing forever.
static Value frozen_copy(Value v, std::unordered_map<uint64_t, Value>& copies) {
    if (v.IsList()) {
        GCList src = GCManager::Lists.Get(v.ItemIndex());
        if (src.Frozen) return v;
        auto done = copies.find(v.bits);
        if (done != copies.end()) return done->second;
        int srcCount = src.Count();
        Value newList = Value::make_list(srcCount);
        copies[v.bits] = newList;
        int32_t dstIdx = newList.ItemIndex();
        GCList dst = GCManager::Lists.Get(dstIdx);
        GCManager::Lists.SetFrozen(dstIdx, true);
        for (int i = 0; i < srcCount; i++)
            dst.Push(frozen_copy(src.Get(i), copies));
        return newList;
    }
    if (v.IsMap()) {
        GCMap src = GCManager::Maps.Get(v.ItemIndex());
        if (src.Frozen) return v;
        auto done = copies.find(v.bits);
        if (done != copies.end()) return done->second;
        Value newMap = Value::make_map(src.Count());
        copies[v.bits] = newMap;
        int32_t dstIdx = newMap.ItemIndex();
        GCMap dst = GCManager::Maps.Get(dstIdx);
        GCManager::Maps.SetFrozen(dstIdx, true);
        for (int i = src.NextEntry(-1); i != -1; i = src.NextEntry(i))
            dst.Set(frozen_copy(src.KeyAt(i), copies), frozen_copy(src.ValueAt(i), copies));
        return newMap;
    }
    return v;
}

// Returns this value if it is already frozen, or else a frozen deep copy.
Value Value::FrozenCopy() const {
    std::unordered_map<uint64_t, Value> copies;
    return frozen_copy(*this, copies);
}

void set_short_name_lookup(ShortNameLookupFn fn) {
    g_short_name_lookup = fn;
}

void set_runtime_error_maker(RuntimeErrorMakerFn fn) {
    g_runtime_error_maker = fn;
}

Value value_make_runtime_error(const char* message) {
    if (g_runtime_error_maker) return g_runtime_error_maker(message);
    return Value::make_error(Value::make_string(message), Value::null, Value::null, Value::null);
}

Value value_operator_type_error(const char* op, Value a, Value b) {
    String msg = String("Type error: can't apply '") + op + "' to "
        + a.TypeName() + " and " + b.TypeName();
    return value_make_runtime_error(msg.c_str());
}

void set_stack_trace_hook(StackTraceFn fn) {
    g_stack_trace_hook = fn;
}

Value Value::value_current_stack_trace() {
    if (g_stack_trace_hook) return g_stack_trace_hook();
    return Value::null;
}

// ── Arithmetic slow paths (see the fast paths in value.h) ───────────────
// Reached only when the operands are not both numbers.

Value value_add_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    if (a.IsString()) {
        if (b.IsNull()) return a;
        Value bStr = b.IsString() ? b : b.ToStringValue();
        // Overflow-safe check that the concatenation won't exceed the limit.
        if (a.Length() > Value::MAX_COLLECTION_SIZE - bStr.Length()) {
            return value_make_runtime_error("string too large (exceeds maximum size)");
        }
        return string_concat(a, bStr);
    } else if (b.IsString()) {
        if (a.IsNull()) return b;
        Value aStr = a.ToStringValue();
        if (aStr.Length() > Value::MAX_COLLECTION_SIZE - b.Length()) {
            return value_make_runtime_error("string too large (exceeds maximum size)");
        }
        return string_concat(aStr, b);
    }
    if (a.IsList() && b.IsList()) {
        if (a.ListCount() > Value::MAX_COLLECTION_SIZE - b.ListCount()) {
            return value_make_runtime_error("list too large (exceeds maximum size)");
        }
        return list_concat(a, b);
    }
    if (a.IsMap()  && b.IsMap())  return map_concat(a, b);
    return value_operator_type_error("+", a, b);
}

Value value_sub_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    if (a.IsString() && b.IsString()) return string_sub(a, b);
    return value_operator_type_error("-", a, b);
}

Value value_mult_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    return value_mult_nonnumeric(a, b);
}

Value value_div_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    if (b.IsNumber() && (a.IsString() || a.IsList())) {
        return value_mult_nonnumeric(a, Value(1.0) / b);
    }
    return value_operator_type_error("/", a, b);
}

Value value_mod_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    return value_operator_type_error("%", a, b);
}

Value value_pow_slow(Value a, Value b) {
    if (a.IsError()) return a;
    if (b.IsError()) return b;
    return value_operator_type_error("^", a, b);
}

}  // namespace MiniScript
