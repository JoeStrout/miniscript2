// value_string.cpp — string operations on NaN-boxed Values, layered over
// the shared StringStorage / ss_* primitives so behaviour matches CS_String.
//
// Heap Value strings are GCManager.BigStrings or GCManager.InternedStrings
// slots, each owning a String
// (which wraps a shared_ptr<StringStorage>). We reach the underlying
// StringStorage via String::getStorageRaw() so existing ss_* call sites
// continue to work; the shared_ptr layer is a temporary cost while we
// finish the GC refactor and will be revisited for performance later.
// Tiny strings (≤5 ASCII bytes) live encoded in the Value bits and are
// materialised into a temporary StringStorage on demand for ops that need
// one.

#include "value_string.h"
#include "value_list.h"
#include "GCManager.g.h"
#include "StringStorage.h"
#include "unicodeUtil.h"
#include "hashing.h"
#include "cstr_arena.h"
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cctype>

namespace MiniScript {

using MiniScript::GCManager;
using MiniScript::GCString;

namespace {

// Get the raw StringStorage* for a heap-string Value (borrowed; do not free).
// Goes through GCManager::GetString so it reads from the right set: a heap
// string may be a BigStrings slot or an InternedStrings slot (see adopt_ss).
const StringStorage* heap_string_storage(Value v) {
    GCString s = GCManager::GetString(v);
    return s.Data.getStorageRaw();
}

// Adopt a freshly malloc'd StringStorage* (e.g. from ss_*) into the GC system.
//
// A result short enough to be a tiny string becomes one, and the storage is
// freed rather than adopted.  This keeps the representation CANONICAL: the same
// bytes are always the same Value, however they were produced.  Without it,
// every string built at run time was a heap string even when four bytes long,
// so `"dyn" + 0` and the literal `"dyn0"` were equal but distinct map keys, and
// short runtime strings silently lost the immediate-value fast path.
//
// Value::make_string and make_string_n check the tiny case before allocating,
// so they never reach here with a short string; this covers everything built by
// the ss_* operations (concat, substring, replace, case conversion, ...).
Value adopt_ss(StringStorage* ss) {
    if (!ss) return Value::emptyString;
    if (ss->lenB <= TINY_STRING_MAX_LEN) {
        Value tiny = make_tiny_string(ss->data, ss->lenB);
        std::free(ss);
        return tiny;
    }
    // Short-but-not-tiny strings are interned, matching Value.make_string in
    // cs/Value.cs: identical bytes become the identical Value, so equality and
    // hashing are bit comparisons and map keys built at run time collide with
    // their literal counterparts.  Interned slots are also semi-immortal (only
    // a full collection sweeps them), which is what makes a string safe to hold
    // as a long-lived key.  If the content is already interned, InternString
    // returns the existing slot and the String we just adopted drops the fresh
    // storage on the way out.
    //
    // C# tests str.Length (UTF-16 chars); we test bytes, which is the length we
    // have without a scan.  The two agree for ASCII and differ only in which GC
    // set a long non-ASCII string lands in -- a collection-timing difference,
    // not a semantic one.
    int lenB = ss->lenB;
    String s = String::fromMallocStorage(ss);
    if (lenB < GCManager::InternThreshold) return GCManager::InternString(s);
    return GCManager::NewString(s);
}

// Build a Value from raw bytes.  Named for its usual outcome: the callers below
// have already ruled out the tiny case, so this does allocate.  (Reaching it
// with a short string is not an error -- adopt_ss canonicalizes.)
Value make_heap_string_bytes(const char* str, int len) {
    StringStorage* ss = ss_createWithLength(len, std::malloc);
    if (!ss) return Value::emptyString;
    if (len > 0) std::memcpy(ss->data, str, (size_t)len);
    ss->data[len] = '\0';
    return adopt_ss(ss);
}

// Materialise a Value as a StringStorage*, possibly allocating a fresh
// temporary for tiny strings. The owned flag tracks whether the caller
// must free the storage; heap strings borrow without ownership.
class TempStorage {
    const StringStorage* _ss = nullptr;
    bool _owned = false;
public:
    explicit TempStorage(Value v) {
        if (v.IsTinyString()) {
            int len = (int)(v.bits & 0xFF);
            if (len > 0) {
                StringStorage* fresh = ss_createWithLength(len, std::malloc);
                if (fresh) {
                    for (int i = 0; i < len; i++)
                        fresh->data[i] = (char)((v.bits >> (8 * (i + 1))) & 0xFF);
                }
                _ss = fresh;
                _owned = true;
            }
            // len == 0 → leave _ss == nullptr (StringStorage's empty-string convention)
        } else if (v.IsHeapString()) {
            _ss = heap_string_storage(v);
            _owned = false;
        }
    }
    ~TempStorage() { if (_owned && _ss) std::free(const_cast<StringStorage*>(_ss)); }
    TempStorage(const TempStorage&) = delete;
    TempStorage& operator=(const TempStorage&) = delete;

    const StringStorage* get() const { return _ss; }
    operator const StringStorage*() const { return _ss; }
};

} // namespace


// ── Creation ────────────────────────────────────────────────────────────

Value make_tiny_string(const char* str, int len) {
    if (len > TINY_STRING_MAX_LEN) len = TINY_STRING_MAX_LEN;
    uint64_t bits = TINY_STRING_TAG | (uint64_t)(uint8_t)len;
    for (int i = 0; i < len; i++)
        bits |= (uint64_t)(uint8_t)str[i] << (8 * (i + 1));
    return Value::fromBits(bits);
}

Value Value::make_string(const char* str) {
    if (str == nullptr) return Value::null;
    int lenB = (int)std::strlen(str);
    if (lenB <= TINY_STRING_MAX_LEN) return make_tiny_string(str, lenB);
    return make_heap_string_bytes(str, lenB);
}

Value make_string_n(const char* str, int len) {
    if (str == nullptr || len < 0) return Value::null;
    if (len <= TINY_STRING_MAX_LEN) return make_tiny_string(str, len);
    return make_heap_string_bytes(str, len);
}

// ── Access ──────────────────────────────────────────────────────────────

const char* Value::AsCString() const {
    Value v = *this;
    static thread_local char tiny_scratch[TINY_STRING_MAX_LEN + 1];
    if (v.IsTinyString()) {
        int len = (int)(v.bits & 0xFF);
        for (int i = 0; i < len; i++)
            tiny_scratch[i] = (char)((v.bits >> (8 * (i + 1))) & 0xFF);
        tiny_scratch[len] = '\0';
        return tiny_scratch;
    }
    if (v.IsHeapString()) {
        return ss_getCString(heap_string_storage(v));
    }
    return "";
}

int string_lengthB(Value v) {
    if (v.IsTinyString()) return (int)(v.bits & 0xFF);
    if (v.IsHeapString())
        return ss_lengthB(heap_string_storage(v));
    return 0;
}

int Value::Length() const {
    Value v = *this;
    if (v.IsTinyString()) {
        int lenB = (int)(v.bits & 0xFF);
        if (lenB == 0) return 0;
        char buf[TINY_STRING_MAX_LEN + 1];
        for (int i = 0; i < lenB; i++)
            buf[i] = (char)((v.bits >> (8 * (i + 1))) & 0xFF);
        return UTF8CharacterCount((const unsigned char*)buf, lenB);
    }
    if (v.IsHeapString())
        return ss_lengthC(heap_string_storage(v));
    return 0;
}

const char* get_string_data_zerocopy(const Value* v_ptr, int* out_len) {
    Value v = *v_ptr;
    if (v.IsTinyString()) {
        const char* data = GET_VALUE_DATA_PTR_CONST(v_ptr);
        *out_len = (int)(unsigned char)data[0];
        return data + 1;
    }
    if (v.IsHeapString()) {
        const StringStorage* ss = heap_string_storage(v);
        *out_len = ss_lengthB(ss);
        return ss_getCString(ss);
    }
    *out_len = 0;
    return nullptr;
}

const char* Value::c_str() const {
    // Safe replacement for the dangling ToString().c_str() idiom: copy this
    // value's UTF-8 bytes into the per-call CStrArena and return a pointer valid
    // until the current native (intrinsic) call returns.  Non-string values are
    // formatted via their standard string representation first.  See cstr_arena.h.
    Value s = IsString() ? *this : ToStringValue();
    int len = 0;
    const char* data = get_string_data_zerocopy(&s, &len);
    return CStrArena::Copy(data, len);
}

const char* get_string_data_nullterm(const Value* v_ptr, char* tiny_buffer) {
    Value v = *v_ptr;
    if (v.IsTinyString()) {
        const char* data = GET_VALUE_DATA_PTR_CONST(v_ptr);
        int len = (int)(unsigned char)data[0];
        if (len < TINY_STRING_MAX_LEN) return data + 1;
        for (int i = 0; i < len; i++) tiny_buffer[i] = data[1 + i];
        tiny_buffer[len] = '\0';
        return tiny_buffer;
    }
    if (v.IsHeapString())
        return ss_getCString(heap_string_storage(v));
    return nullptr;
}

// ── Operations ──────────────────────────────────────────────────────────

bool string_equals(Value a, Value b) {
    if (!a.IsString() || !b.IsString()) return false;
    if (a.RefEquals(b)) return true;  // identical bits → equal (interning makes this common)
    if (a.IsTinyString() && b.IsTinyString()) return false;
    // One side is tiny and the other heap.  TempStorage would copy the tiny
    // one into a malloc'd StringStorage, so compare byte lengths first; that
    // settles nearly every such compare without allocating.  (Two heap strings
    // need no such check: TempStorage borrows their storage, and ss_equals
    // compares lengths first anyway.)
    if ((a.IsTinyString() || b.IsTinyString())
        && string_lengthB(a) != string_lengthB(b)) return false;
    TempStorage ta(a), tb(b);
    return ss_equals(ta, tb);
}

int string_compare(Value a, Value b) {
    TempStorage ta(a), tb(b);
    return ss_compare(ta, tb);
}

Value string_concat(Value a, Value b) {
    // Bypass ss_concat when either input is empty: ss_concat returns the
    // other input's storage by reference in that case, which would alias a
    // pointer already owned elsewhere (a GCString slot or our TempStorage)
    // and lead to double-free.
    if (string_lengthB(a) == 0) return b;
    if (string_lengthB(b) == 0) return a;
    TempStorage ta(a), tb(b);
    StringStorage* result = ss_concat(ta, tb, std::malloc);
    return adopt_ss(result);
}

// Repeat a string `repeats` whole times, followed by its first `extraChars`
// characters (code points), via ss_repeat (one allocation, one copy).
// Returns null if the result would be too large.
Value string_repeat(Value a, int repeats, int extraChars) {
    TempStorage ta(a);
    StringStorage* result = ss_repeat(ta, repeats, extraChars, std::malloc);
    if (!result) {
        // NULL means either an empty result or one too large to build.
        bool expectEmpty = !ta.get() || (repeats <= 0 && extraChars <= 0);
        return expectEmpty ? Value::emptyString : Value::null;
    }
    return adopt_ss(result);
}

int Value::StringIndexOf(Value needle, int start_pos) const {
    Value haystack = *this;
    TempStorage th(haystack), tn(needle);
    if (start_pos <= 0) return ss_indexOf(th, tn);
    return ss_indexOfFrom(th, tn, start_pos);
}

Value Value::Substring(int startIndex, int len) const {
    Value str = *this;
    TempStorage ts(str);
    if (startIndex < 0) startIndex += ss_lengthC(ts);
    StringStorage* result = ss_substringLen(ts, startIndex, len, std::malloc);
    return adopt_ss(result);
}

Value Value::StringSlice(int start, int end) const {
    Value str = *this;
    TempStorage ts(str);
    int slen = ss_lengthC(ts);
    if (start < 0) start += slen;
    if (end   < 0) end   += slen;
    if (start < 0) start = 0;
    if (end > slen) end = slen;
    if (start >= end) return Value::emptyString;
    StringStorage* result = ss_substringLen(ts, start, end - start, std::malloc);
    return adopt_ss(result);
}

Value string_sub(Value a, Value b) {
    if (!a.IsString() || !b.IsString()) return Value::null;
    TempStorage ta(a), tb(b);
    if (!tb.get() || ss_lengthB(tb) == 0) return a;
    if (ss_endsWith(ta, tb)) {
        int newLen = ss_lengthB(ta) - ss_lengthB(tb);
        StringStorage* result = ss_substringLen(ta, 0, newLen, std::malloc);
        return adopt_ss(result);
    }
    return a;
}

Value Value::StringInsert(int index, Value value) const {
    Value str = *this;
    if (!str.IsString()) return str;
    Value insertVal = value.IsString() ? value : value.ToStringValue();
    int strLenB    = string_lengthB(str);
    int strLenC    = str.Length();
    int insertLenB = string_lengthB(insertVal);

    if (index < 0) index += strLenC + 1;
    if (index < 0) index = 0;
    if (index > strLenC) index = strLenC;

    if (insertLenB == 0) return str;

    char tinyBufS[TINY_STRING_MAX_LEN + 1];
    char tinyBufI[TINY_STRING_MAX_LEN + 1];
    const char* sData = get_string_data_nullterm(&str, tinyBufS);
    const char* iData = get_string_data_nullterm(&insertVal, tinyBufI);
    if (!sData || !iData) return str;

    TempStorage ts(str);
    int byteIdx = ss_charToByteIndex(ts, index);

    int totalLenB = strLenB + insertLenB;
    char* buf = (char*)std::malloc((size_t)(totalLenB + 1));
    std::memcpy(buf, sData, (size_t)byteIdx);
    std::memcpy(buf + byteIdx, iData, (size_t)insertLenB);
    std::memcpy(buf + byteIdx + insertLenB, sData + byteIdx, (size_t)(strLenB - byteIdx));
    buf[totalLenB] = '\0';

    Value result = make_string_n(buf, totalLenB);
    std::free(buf);
    return result;
}

Value Value::Upper() const {
    Value str = *this;
    if (!str.IsString()) return str;
    TempStorage ts(str);
    StringStorage* result = ss_toUpper(ts, std::malloc);
    // ss_toUpper returns the input storage when it has no caseable chars;
    // returning `str` directly avoids aliasing the borrowed (heap) or
    // TempStorage-owned (tiny) pointer through adopt_ss.
    if (result == ts.get()) return str;
    return adopt_ss(result);
}

Value Value::Lower() const {
    Value str = *this;
    if (!str.IsString()) return str;
    TempStorage ts(str);
    StringStorage* result = ss_toLower(ts, std::malloc);
    if (result == ts.get()) return str;
    return adopt_ss(result);
}

Value Value::string_from_code_point(int codePoint) {
    char buf[8];
    int n = 0;
    if (codePoint < 0x80) {
        buf[n++] = (char)codePoint;
    } else if (codePoint < 0x800) {
        buf[n++] = (char)(0xC0 | (codePoint >> 6));
        buf[n++] = (char)(0x80 | (codePoint & 0x3F));
    } else if (codePoint < 0x10000) {
        buf[n++] = (char)(0xE0 | (codePoint >> 12));
        buf[n++] = (char)(0x80 | ((codePoint >> 6) & 0x3F));
        buf[n++] = (char)(0x80 | (codePoint & 0x3F));
    } else {
        buf[n++] = (char)(0xF0 | (codePoint >> 18));
        buf[n++] = (char)(0x80 | ((codePoint >> 12) & 0x3F));
        buf[n++] = (char)(0x80 | ((codePoint >> 6) & 0x3F));
        buf[n++] = (char)(0x80 | (codePoint & 0x3F));
    }
    return make_string_n(buf, n);
}

int Value::CodePoint() const {
    Value str = *this;
    if (!str.IsString()) return 0;
    TempStorage ts(str);
    if (!ts.get() || ss_lengthB(ts) == 0) return 0;
    return (int)ss_codePointAt(ts, 0);
}

// ss_* doesn't expose split-with-limit; do byte-level work for that case
// while delegating the unbounded case to ss_splitStr.

Value string_split(Value str, Value delimiter) {
    return str.SplitMax(delimiter, -1);
}

Value Value::SplitMax(Value delimiter, int maxCount) const {
    Value str = *this;
    if (!str.IsString() || !delimiter.IsString()) return Value::null;
    int slen, dlen;
    const char* sdata = get_string_data_zerocopy(&str, &slen);
    const char* ddata = get_string_data_zerocopy(&delimiter, &dlen);

    Value list = Value::make_list(8);

    if (dlen == 0) {
        // Empty delimiter: split into individual UTF-8 code points.
        int i = 0; int count = 0;
        while (i < slen) {
            if (maxCount > 0 && count >= maxCount - 1) {
                list.Push(make_string_n(sdata + i, slen - i));
                return list;
            }
            unsigned char c = (unsigned char)sdata[i];
            int cl = 1;
            if      ((c & 0xE0) == 0xC0) cl = 2;
            else if ((c & 0xF0) == 0xE0) cl = 3;
            else if ((c & 0xF8) == 0xF0) cl = 4;
            if (i + cl > slen) cl = slen - i;
            list.Push(make_string_n(sdata + i, cl));
            i += cl;
            count++;
        }
        return list;
    }

    int pos = 0; int found = 0;
    while (pos <= slen) {
        const char* hit = nullptr;
        if (maxCount <= 0 || found < maxCount - 1) {
            for (int i = pos; i + dlen <= slen; i++) {
                if (std::memcmp(sdata + i, ddata, (size_t)dlen) == 0) {
                    hit = sdata + i;
                    break;
                }
            }
        }
        if (!hit) {
            list.Push(make_string_n(sdata + pos, slen - pos));
            break;
        }
        int segLen = (int)(hit - (sdata + pos));
        list.Push(make_string_n(sdata + pos, segLen));
        pos += segLen + dlen;
        found++;
        if (pos > slen) break;
        if (pos == slen) { list.Push(Value::emptyString); break; }
    }
    return list;
}

Value string_replace(Value source, Value search, Value replacement) {
    if (!source.IsString() || !search.IsString() || !replacement.IsString())
        return Value::null;
    TempStorage ts(source), tf(search), tr(replacement);
    if (!tf.get() || ss_lengthB(tf) == 0) return source;
    StringStorage* result = ss_replace(ts, tf, tr, std::malloc);
    return adopt_ss(result);
}

Value Value::ReplaceMax(Value search, Value replacement, int maxCount) const {
    Value source = *this;
    if (maxCount <= 0) return string_replace(source, search, replacement);
    if (!source.IsString() || !search.IsString() || !replacement.IsString())
        return Value::null;
    int slen, flen, rlen;
    const char* sdata = get_string_data_zerocopy(&source, &slen);
    const char* fdata = get_string_data_zerocopy(&search, &flen);
    const char* rdata = get_string_data_zerocopy(&replacement, &rlen);
    if (flen == 0) return source;

    int matches = 0;
    for (int i = 0; i + flen <= slen; ) {
        if (std::memcmp(sdata + i, fdata, (size_t)flen) == 0) {
            matches++;
            if (matches >= maxCount) break;
            i += flen;
        } else i++;
    }
    if (matches == 0) return source;
    int outLen = slen + matches * (rlen - flen);
    char* buf = (char*)std::malloc((size_t)(outLen > 0 ? outLen : 1));
    int read = 0, write = 0, replaced = 0;
    while (read < slen) {
        bool willReplace = (read + flen <= slen)
            && (replaced < maxCount)
            && std::memcmp(sdata + read, fdata, (size_t)flen) == 0;
        if (willReplace) {
            std::memcpy(buf + write, rdata, (size_t)rlen);
            write += rlen; read += flen; replaced++;
        } else {
            buf[write++] = sdata[read++];
        }
    }
    Value result = make_string_n(buf, outLen);
    std::free(buf);
    return result;
}

// ── Instance wrappers over the free string helpers (mirror cs/Value.cs) ───
// These give the transpiler-facing API the same instance methods cs exposes;
// the free functions above remain the shared implementation used by operators.
Value Value::StringConcat(Value b) const { return string_concat(*this, b); }
int   Value::Compare(Value b) const      { return string_compare(*this, b); }
Value Value::Split(Value delimiter) const { return string_split(*this, delimiter); }
Value Value::Replace(Value from, Value to) const { return string_replace(*this, from, to); }

// ── Hashing ─────────────────────────────────────────────────────────────
// string_hash(const char*, int) lives in hashing.c.

uint32_t get_string_hash(Value v) {
    if (v.IsTinyString()) {
        char buf[TINY_STRING_MAX_LEN + 1];
        int len = (int)(v.bits & 0xFF);
        for (int i = 0; i < len; i++)
            buf[i] = (char)((v.bits >> (8 * (i + 1))) & 0xFF);
        return string_hash(buf, len);
    }
    if (v.IsHeapString())
        return ss_hash(const_cast<StringStorage*>(heap_string_storage(v)));
    return 0;
}

}  // namespace MiniScript
