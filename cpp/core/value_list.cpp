// value_list.cpp — thin wrappers over GCManager.Lists.

#include "value_list.h"
#include "value_string.h"
#include "vm_error.h"
#include "GCManager.g.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace MiniScript {

using MiniScript::GCManager;
using MiniScript::GCList;


// ── Creation ────────────────────────────────────────────────────────────

Value Value::make_list(int initial_capacity) {
    return GCManager::NewList(initial_capacity);
}

Value make_empty_list(void) {
    return GCManager::NewList(0);
}

// ── Access ──────────────────────────────────────────────────────────────
//
// The paths below that create no list (reads, and ListSet/Push) borrow the
// list in place with GetRef rather than copying the GCList struct with Get;
// see the note in value_map.cpp.

int Value::ListCount() const {
    Value list_val = *this;
    if (!list_val.IsList()) return 0;
    GCList& l = GCManager::Lists.GetRef(list_val.ItemIndex());
    return l.Count();
}

int list_capacity(Value list_val) {
    if (!list_val.IsList()) return 0;
    GCList& l = GCManager::Lists.GetRef(list_val.ItemIndex());
    // No capacity accessor through the public API; report the element count.
    return l.Count();
}

Value Value::ListGet(int index) const {
    Value list_val = *this;
    if (!list_val.IsList()) return Value::null;
    GCList& l = GCManager::Lists.GetRef(list_val.ItemIndex());
    return l.Get(index);
}

void Value::ListSet(int index, Value item) const {
    Value list_val = *this;
    if (!list_val.IsList()) return;
    int idx = list_val.ItemIndex();
    // Borrowed, not copied: Set creates no list, and a materialization
    // (computed -> real) lands in the set itself, with nothing to write back.
    GCList& l = GCManager::Lists.GetRef(idx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    l.Set(index, item);
}

void Value::Push(Value item) const {
    Value list_val = *this;
    if (!list_val.IsList()) return;
    int idx = list_val.ItemIndex();
    // Borrowed, not copied: Push creates no list, and a materialization
    // (computed -> real) lands in the set itself, with nothing to write back.
    GCList& l = GCManager::Lists.GetRef(idx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    l.Push(item);
}

Value Value::Pop() const {
    Value list_val = *this;
    if (!list_val.IsList()) return Value::null;
    int idx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(idx);
    if (l.Count() == 0) return Value::null;
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return Value::null; }
    bool wasComputed = l.Computed;
    Value result = l.Pop();
    if (wasComputed) GCManager::Lists.Set(idx, l);  // write back length/materialization
    return result;
}

Value Value::Pull() const {
    Value list_val = *this;
    if (!list_val.IsList()) return Value::null;
    int idx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(idx);
    if (l.Count() == 0) return Value::null;
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return Value::null; }
    bool wasComputed = l.Computed;
    Value result = l.Pull();
    if (wasComputed) GCManager::Lists.Set(idx, l);  // write back materialization
    return result;
}

void Value::ListInsert(int index, Value item) const {
    Value list_val = *this;
    if (!list_val.IsList()) return;
    int idx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(idx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    bool wasComputed = l.Computed;
    l.Insert(index, item);
    if (wasComputed) GCManager::Lists.Set(idx, l);  // write back materialization
}

bool Value::ListRemove(int index) const {
    Value list_val = *this;
    if (!list_val.IsList()) return false;
    int idx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(idx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return false; }
    bool wasComputed = l.Computed;
    bool result = l.Remove(index);
    if (wasComputed) GCManager::Lists.Set(idx, l);  // write back materialization
    return result;
}

// ── Search ──────────────────────────────────────────────────────────────

int Value::ListIndexOf(Value item, int afterIdx) const {
    Value list_val = *this;
    if (!list_val.IsList()) return -1;
    GCList l = GCManager::Lists.Get(list_val.ItemIndex());
    return l.IndexOf(item, afterIdx);
}

bool list_contains(Value list_val, Value item) {
    return list_val.ListIndexOf(item, -1) >= 0;
}

// ── Utilities ───────────────────────────────────────────────────────────

void list_clear(Value list_val) {
    if (!list_val.IsList()) return;
    int idx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(idx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    l.Init();                       // replace with a fresh, empty (materialized) list
    GCManager::Lists.Set(idx, l);   // write back the new Items / cleared Computed flag
}

Value list_copy(Value list_val) {
    if (!list_val.IsList()) return Value::null;
    GCList src = GCManager::Lists.Get(list_val.ItemIndex());
    int n = src.Count();
    Value newList = Value::make_list(n);
    GCList dst = GCManager::Lists.Get(newList.ItemIndex());
    for (int i = 0; i < n; i++) dst.Push(src.Get(i));
    return newList;
}

Value Value::ListSlice(int start, int end) const {
    Value list_val = *this;
    if (!list_val.IsList()) return Value::make_list(0);
    GCList src = GCManager::Lists.Get(list_val.ItemIndex());
    int n = src.Count();
    if (start < 0) start += n;
    if (end   < 0) end   += n;
    if (start < 0) start = 0;
    if (end > n) end = n;
    if (start >= end) return Value::make_list(0);
    Value newList = Value::make_list(end - start);
    GCList dst = GCManager::Lists.Get(newList.ItemIndex());
    for (int i = start; i < end; i++) dst.Push(src.Get(i));
    return newList;
}

Value list_concat(Value a, Value b) {
    int na = a.IsList() ? GCManager::Lists.Get(a.ItemIndex()).Count() : 0;
    int nb = b.IsList() ? GCManager::Lists.Get(b.ItemIndex()).Count() : 0;
    Value result = Value::make_list(na + nb);
    GCList dst = GCManager::Lists.Get(result.ItemIndex());
    if (a.IsList()) {
        GCList la = GCManager::Lists.Get(a.ItemIndex());
        for (int i = 0; i < na; i++) dst.Push(la.Get(i));
    }
    if (b.IsList()) {
        GCList lb = GCManager::Lists.Get(b.ItemIndex());
        for (int i = 0; i < nb; i++) dst.Push(lb.Get(i));
    }
    return result;
}

// Instance wrapper mirroring cs/Value.cs; the free list_concat above remains
// the shared implementation used by operator+ (value_add).
Value Value::ListConcat(Value b) const { return list_concat(*this, b); }

// ── Sorting ─────────────────────────────────────────────────────────────

namespace {

int compare_values(Value a, Value b) {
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

} // namespace

void Value::Sort(bool ascending) const {
    Value list_val = *this;
    if (!list_val.IsList()) return;
    int lidx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(lidx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    bool wasComputed = l.Computed;
    l.Materialize();
    int n = l.Count();
    if (n >= 2) {
        std::vector<Value> tmp((size_t)n, Value::null);
        for (int i = 0; i < n; i++) tmp[i] = l.Get(i);
        std::sort(tmp.begin(), tmp.end(),
            [ascending](Value a, Value b) {
                int c = compare_values(a, b);
                return ascending ? c < 0 : c > 0;
            });
        for (int i = 0; i < n; i++) l.Set(i, tmp[i]);
    }
    if (wasComputed) GCManager::Lists.Set(lidx, l);  // write back materialization
}


void Value::SortByKey(Value byKey, bool ascending) const {
    Value list_val = *this;
    if (!list_val.IsList()) return;
    int lidx = list_val.ItemIndex();
    GCList l = GCManager::Lists.Get(lidx);
    if (l.Frozen) { vm_raise_runtime_error("Attempt to modify a frozen list"); return; }
    bool wasComputed = l.Computed;
    l.Materialize();
    int n = l.Count();
    if (n < 2) { if (wasComputed) GCManager::Lists.Set(lidx, l); return; }

    // Decorate with sort keys so we don't recompute per comparison.
    std::vector<Value> elems((size_t)n, Value::null);
    std::vector<Value> keys((size_t)n, Value::null);
    for (int i = 0; i < n; i++) {
        Value e = l.Get(i);
        elems[i] = e;
        if (e.IsMap()) keys[i] = e.MapGet(byKey);
        else if (e.IsList() && byKey.IsNumber()) keys[i] = e.ListGet((int)byKey.NumericVal());
    }
    std::vector<int> idx((size_t)n, 0);
    for (int i = 0; i < n; i++) idx[i] = i;
    std::sort(idx.begin(), idx.end(),
        [&keys, ascending](int a, int b) {
            int c = compare_values(keys[a], keys[b]);
            return ascending ? c < 0 : c > 0;
        });
    for (int i = 0; i < n; i++) l.Set(i, elems[idx[i]]);
    if (wasComputed) GCManager::Lists.Set(lidx, l);  // write back materialization
}

// ── Hash & display ──────────────────────────────────────────────────────

uint32_t list_hash(Value list_val, int depth) {
    if (!list_val.IsList()) return 0;
    // Hashes by content, to agree with RecursiveEqual (see value_hash in
    // value.h).  Past the depth limit, only the count contributes.
    int count = list_val.ListCount();
    uint32_t h = 0x4C495354u ^ (uint32_t)count;
    if (depth <= 0) return h;
    for (int i = 0; i < count; i++) h = h * 31 + value_hash(list_val.ListGet(i), depth - 1);
    return h;
}

Value list_to_string(Value list_val, void* vm) {
    return code_form(list_val, vm, 3);
}

}  // namespace MiniScript
