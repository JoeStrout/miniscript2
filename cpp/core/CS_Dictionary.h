// Dictionary template used with transpiled C# --> C++ code.
// Matches the API and behavior of System.Collections.Generic.Dictionary
// as closely as possible.  Memory management is via std::shared_ptr and std::vector.
//
// Dictionary is a lightweight handle (shared_ptr to DictionaryStorage), so
// copies share the same underlying data — matching C# reference semantics.
//
// Uses chained hashing with a separate buckets vector and an append-only
// entries vector.  New entries are always appended at entries[count++],
// so iteration over entries[0..count-1] yields insertion order.  Each
// bucket holds the index of the first entry in its chain; entries are
// linked via their `next` field (-1 = end of chain, -2 = removed/hole).
//
// On resize, entries are copied in index order and holes are compacted,
// preserving insertion order.  On remove, the entry is unlinked from its
// bucket chain and marked as a hole (next = -2); freeCount tracks the
// number of holes so that Count() returns count - freeCount.  A hole's key
// and value are reset at once, so a removed entry holds no memory.  When the
// table fills up mostly with holes, resize compacts it at the same capacity
// rather than doubling; otherwise a table with steady inserts and removes
// (but few live entries) would double without limit.
//
// See also: value_map.c, which uses the same algorithm for the runtime
// MiniScript map type (with GC-allocated arrays instead of std::vector).

#pragma once
#include <memory>
#include <vector>
#include <initializer_list>
#include <utility>  // for std::pair

namespace MiniScript {

// Forward declaration
class String;
struct Value;  // defined in value.h; needed for the Hash/DictKeyEqual overloads below

// This module is part of Layer 2B (Host C# Compatibility Layer)
#define CORE_LAYER_2B

// Forward declaration
template<typename TKey, typename TValue> class Dictionary;

// Entry for hash table
template<typename TKey, typename TValue>
struct DictEntry {
	TKey key;
	TValue value;
	int next;  // Index of next entry in chain, or -1
	int hashCode;

	DictEntry() : next(-1), hashCode(0) {}
};

// Hash functions for different key types
inline int Hash(int value) {
	return value & 0x7FFFFFFF;  // Ensure non-negative
}

// Hash for enum types (like TokenType)
template<typename T, typename std::enable_if<std::is_enum<T>::value, int>::type = 0>
inline int Hash(T value) {
	return Hash(static_cast<int>(value));
}

// Hash(const String&) is defined in CS_String.h to avoid circular dependencies

// Hash(Value) is defined in value.h, where the Value-specific implementation
// lives. Forward-declared here so the Dictionary template (instantiated for
// Dictionary<Value, Value> in GCItems) can find it via ordinary lookup at the
// template definition point.
int Hash(Value v);

// Key equality hook used by Dictionary. Default uses operator==; overload for
// specific key types (e.g. Value in value.h) to get content-aware equality.
template<typename T>
inline bool DictKeyEqual(const T& a, const T& b) { return a == b; }
bool DictKeyEqual(Value a, Value b);

// Shared storage for Dictionary — holds all mutable state so that
// copied Dictionary handles see the same data (C# reference semantics).
template<typename TKey, typename TValue>
class DictionaryStorage {
	friend class Dictionary<TKey, TValue>;
  public:
	DictionaryStorage() : count(0), freeCount(0) {}
  private:
	std::vector<int> buckets;
	std::vector<DictEntry<TKey, TValue> > entries;
	int count;      // high-water mark: next free index in entries[]
	int freeCount;  // number of removed entries (holes)

	void createStorage(int initialCapacity) {
		if (initialCapacity < 4) initialCapacity = 4;
		buckets.assign(initialCapacity, -1);
		entries.resize(initialCapacity);
		count = 0;
		freeCount = 0;
	}

	void resize() {
		int oldCapacity = static_cast<int>(buckets.size());
		// If at least half the used entries are holes, compacting alone brings
		// the load down to 3/8 or less, so keep the capacity.
		int newCapacity = (freeCount * 2 >= count) ? oldCapacity : oldCapacity * 2;
		if (newCapacity < 4) newCapacity = 4;

		std::vector<int> newBuckets(newCapacity, -1);
		std::vector<DictEntry<TKey, TValue> > newEntries(newCapacity);

		// Rehash entries in index order to preserve insertion order
		int newIndex = 0;
		for (int i = 0; i < count; i++) {
			if (entries[i].next == -2) continue;  // skip removed entries
			int newBucket = entries[i].hashCode % newCapacity;
			newEntries[newIndex].key = entries[i].key;
			newEntries[newIndex].value = entries[i].value;
			newEntries[newIndex].hashCode = entries[i].hashCode;
			newEntries[newIndex].next = newBuckets[newBucket];
			newBuckets[newBucket] = newIndex;
			newIndex++;
		}

		buckets = std::move(newBuckets);
		entries = std::move(newEntries);
		count = newIndex;
		freeCount = 0;
	}

	int findEntry(const TKey& key) const {
		if (buckets.empty()) return -1;
		return findEntryH(key, Hash(key));
	}

	// findEntry, given hashCode == Hash(key) already computed by the caller.
	int findEntryH(const TKey& key, int hashCode) const {
		if (buckets.empty()) return -1;

		int capacity = static_cast<int>(buckets.size());
		int bucket = hashCode % capacity;

		for (int i = buckets[bucket]; i >= 0; i = entries[i].next) {
			if (entries[i].hashCode == hashCode && DictKeyEqual(entries[i].key, key)) {
				return i;
			}
		}
		return -1;
	}
};

// Dictionary - lightweight handle wrapping a shared DictionaryStorage
template<typename TKey, typename TValue>
class Dictionary {
private:
	std::shared_ptr<DictionaryStorage<TKey, TValue> > data;

	void ensureData() {
		if (!data) {
			data = std::make_shared<DictionaryStorage<TKey, TValue> >();
			data->createStorage(4);
		} else if (data->buckets.empty()) {
			data->createStorage(4);
		}
	}

public:
	// Constructor
	Dictionary() {}

    // Factory method - allocates (matches C# "new Dictionary<K,V>()").
    // `initialCapacity` is sized so that that many items can be inserted
    // without triggering a resize (table resizes at 75% load, so we scale
    // up by 4/3); minimum allocated capacity is 4.
    static Dictionary<TKey, TValue> New(int initialCapacity = 0) {
        Dictionary<TKey, TValue> result;
        result.data = std::make_shared<DictionaryStorage<TKey, TValue> >();
        int cap = initialCapacity * 4 / 3 + 1;
        if (cap < 4) cap = 4;
        result.data->createStorage(cap);
        return result;
    }

	// Copy constructor and assignment — shares the same storage
	Dictionary(const Dictionary<TKey, TValue>& other) = default;
	Dictionary<TKey, TValue>& operator=(const Dictionary<TKey, TValue>& other) = default;

	// nullptr constructor - creates null/unallocated dictionary
	Dictionary(std::nullptr_t) {}

	// nullptr assignment - resets to null/unallocated state
	Dictionary<TKey, TValue>& operator=(std::nullptr_t) {
		data = nullptr;
		return *this;
	}

	// Destructor
	~Dictionary() = default;

    // Check if dictionary is null (unallocated)
    friend bool IsNull(const Dictionary<TKey, TValue>& dict) {
        return dict.data == nullptr;
    }

	// Properties
	int Count() const {
		return data ? data->count - data->freeCount : 0;
	}

	bool Empty() const { return Count() == 0; }

private:
	// Insert a brand-new entry for `key`. ASSUMES the key does not already
	// exist in the dictionary; callers must guarantee this (e.g. operator[]
	// only calls this after findEntry has failed). Does not check for or
	// update an existing entry.
	void AddNewEntry(const TKey& key, const TValue& value) {
		ensureData();

		int hashCode = Hash(key);
		int capacity = static_cast<int>(data->buckets.size());
		int bucket = hashCode % capacity;

		// Add new entry - resize if needed (use threshold = 3/4 of capacity)
		if (data->count * 4 >= capacity * 3) {
			data->resize();
			capacity = static_cast<int>(data->buckets.size());
			bucket = hashCode % capacity;
		}

		int index = data->count;
		data->entries[index].key = key;
		data->entries[index].value = value;
		data->entries[index].hashCode = hashCode;
		data->entries[index].next = data->buckets[bucket];
		data->buckets[bucket] = index;
		data->count++;
	}

public:
	// Indexer - get value by key (returns default if not found)
	TValue& operator[](const TKey& key) {
		ensureData();
		int index = data->findEntry(key);
		if (index >= 0) {
			return data->entries[index].value;
		}
		// Key not found - add with default value, then look it up
		// again and return a reference to the value in the map
		// so that it can be assigned to.
		static TValue defaultValue = TValue();
		AddNewEntry(key, defaultValue);
		index = data->findEntry(key);
		if (index >= 0) {
			return data->entries[index].value;
		}
		return defaultValue;
	}

	// SetValue - add or update, MS1-compatible alias for `dict[key] = value`.
	void SetValue(const TKey& key, const TValue& value) {
		(*this)[key] = value;
	}

	const TValue& operator[](const TKey& key) const {
		if (!data) {
			static TValue defaultValue = TValue();
			return defaultValue;
		}
		int index = data->findEntry(key);
		if (index >= 0) {
			return data->entries[index].value;
		}
		static TValue defaultValue = TValue();
		return defaultValue;
	}

	// ContainsKey
	bool ContainsKey(const TKey& key) const {
		return data && data->findEntry(key) >= 0;
	}

	// TryGetValue - C# style
	bool TryGetValue(const TKey& key, TValue* value) const {
		if (!data) return false;
		int index = data->findEntry(key);
		if (index >= 0) {
			*value = data->entries[index].value;
			return true;
		}
		return false;
	}

	// TryGetValue, given hashCode == Hash(key) already computed by the caller:
	// for a caller that looks the same key up in several dictionaries (e.g.
	// walking an __isa chain), so it hashes the key only once.
	bool TryGetValueH(const TKey& key, int hashCode, TValue* value) const {
		if (!data) return false;
		int index = data->findEntryH(key, hashCode);
		if (index >= 0) {
			*value = data->entries[index].value;
			return true;
		}
		return false;
	}

	// Lookup - MiniScript 1.x-compatible: return the value stored for key, or
	// defaultValue if the key is not present.  A read-only convenience that does
	// not insert (unlike operator[]).
	TValue Lookup(const TKey& key, const TValue& defaultValue) const {
		if (data) {
			int index = data->findEntry(key);
			if (index >= 0) return data->entries[index].value;
		}
		return defaultValue;
	}

	// Remove
	bool Remove(const TKey& key) {
		if (!data) return false;

		int hashCode = Hash(key);
		int capacity = static_cast<int>(data->buckets.size());
		int bucket = hashCode % capacity;

		int last = -1;
		for (int i = data->buckets[bucket]; i >= 0; last = i, i = data->entries[i].next) {
			if (data->entries[i].hashCode == hashCode && DictKeyEqual(data->entries[i].key, key)) {
				if (last < 0) {
					data->buckets[bucket] = data->entries[i].next;
				} else {
					data->entries[last].next = data->entries[i].next;
				}
				data->entries[i].next = -2;  // Mark as removed
				data->entries[i].key = TKey();      // release what it held
				data->entries[i].value = TValue();
				data->freeCount++;
				return true;
			}
		}
		return false;
	}

	// Clear
	void Clear() {
		if (!data) return;

		int capacity = static_cast<int>(data->buckets.size());
		for (int i = 0; i < capacity; i++) {
			data->buckets[i] = -1;
		}
		// Release what the entries held (they are not reused until overwritten).
		for (int i = 0; i < data->count; i++) {
			data->entries[i].key = TKey();
			data->entries[i].value = TValue();
			data->entries[i].next = -1;
		}
		data->count = 0;
		data->freeCount = 0;
	}

	// Iterator support - simple key iteration
	class KeyIterator {
	private:
		const DictionaryStorage<TKey, TValue>* storage;
		int index;

		void findNext() {
			if (!storage) return;
			while (index < storage->count && storage->entries[index].next < -1) {
				index++;
			}
		}

	public:
		KeyIterator(const DictionaryStorage<TKey, TValue>* s, int idx) : storage(s), index(idx) {
			findNext();
		}

		TKey operator*() const {
			return storage->entries[index].key;
		}

		KeyIterator& operator++() {
			index++;
			findNext();
			return *this;
		}

		bool operator!=(const KeyIterator& other) const {
			return index != other.index;
		}
	};

	class KeyCollection {
	private:
		const DictionaryStorage<TKey, TValue>* storage;
	public:
		KeyCollection(const DictionaryStorage<TKey, TValue>* s) : storage(s) {}
		KeyIterator begin() const { return KeyIterator(storage, 0); }
		KeyIterator end() const {
			return KeyIterator(storage, storage ? storage->count : 0);
		}
	};

	KeyCollection Keys() const {
		return KeyCollection(data.get());
	}

	// Legacy alias - prefer Keys()
	KeyCollection GetKeys() const { return Keys(); }

	// Iterator support - simple value iteration
	class ValueIterator {
	private:
		const DictionaryStorage<TKey, TValue>* storage;
		int index;

		void findNext() {
			if (!storage) return;
			while (index < storage->count && storage->entries[index].next < -1) {
				index++;
			}
		}

	public:
		ValueIterator(const DictionaryStorage<TKey, TValue>* s, int idx) : storage(s), index(idx) {
			findNext();
		}

		TValue operator*() const {
			return storage->entries[index].value;
		}

		ValueIterator& operator++() {
			index++;
			findNext();
			return *this;
		}

		bool operator!=(const ValueIterator& other) const {
			return index != other.index;
		}
	};

	class ValueCollection {
	private:
		const DictionaryStorage<TKey, TValue>* storage;
	public:
		ValueCollection(const DictionaryStorage<TKey, TValue>* s) : storage(s) {}
		ValueIterator begin() const { return ValueIterator(storage, 0); }
		ValueIterator end() const {
			return ValueIterator(storage, storage ? storage->count : 0);
		}
	};

	ValueCollection Values() const {
		return ValueCollection(data.get());
	}

	// Legacy alias - prefer Values()
	ValueCollection GetValues() const { return Values(); }

	// Compatibility methods (poolNum ignored with shared_ptr)
	uint8_t getPoolNum() const { return 0; }
	bool isValid() const { return true; }  // Always valid with shared_ptr
};

// MS1-compatible alias for the common map type. In MS1 (MiniScriptTypes.h) this
// was Dictionary<Value, Value, HashValue>; MS2 needs no HASH template parameter
// because Hash(Value)/DictKeyEqual(Value) are resolved as free-function overloads
// (see above). Naming the specialization here does not instantiate it, so the
// forward-declared Value is sufficient.
typedef Dictionary<Value, Value> ValueDict;

}  // namespace MiniScript
