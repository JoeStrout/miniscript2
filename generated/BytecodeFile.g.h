// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: BytecodeFile.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// BytecodeFile.cs
// Saving compiled MiniScript code to bytes, and loading it back: the format
// of .msc ("MiniScript compiled") files.

#include "value.h"
#include "FuncDef.g.h"
#include "CompiledProgram.g.h"

namespace MiniScript {

// DECLARATIONS

// BytecodeFile: the .msc file format.  One file holds the compiled form of
// one source file, in up to two sections: the source compiled as a program
// (to run), and compiled as a module (to import).  The two differ throughout
// @main, since a program's top-level names are globals while a module's are
// locals, so neither can stand in for the other.
// This format is a cache, not an interchange format.  Every file is stamped
// with the exact MiniScript version, format version, and opcode set that made
// it (see Stamp), and a file with any other stamp is refused: we never read
// an old format, so we are never tied to one.  A file also records a hash of
// the source it was compiled from (see SourceHash), so that when the source
// is at hand, a file that no longer matches it is refused too.
// Compiled code is trusted input: the loader checks the file's structure
// (stamp, length, section bounds) but does not verify the bytecode itself.
// Layout (all integers little-endian):
//    "MSBC"                magic number (4 bytes)
//    stamp                 String (see Stamp)
//    sourceHash            UInt64 (see SourceHash)
//    fileLength            UInt32: total length of the file, in bytes
//    programOffset, programLength   UInt32 each; both 0 if no program section
//    moduleOffset, moduleLength     UInt32 each; both 0 if no module section
//    sections...
// A section is a function count (UInt32) followed by each function in order,
// [0] being @main.  A String is a UInt32 byte count plus that many bytes of
// UTF-8.  A Value is a type tag byte (see the TAG_ constants) plus its data.
class BytecodeFile {
	public: static const Int32 FormatVersion;
	public: static const Byte TAG_NULL;
	public: static const Byte TAG_NUMBER;
	public: static const Byte TAG_STRING;
	public: static const Byte TAG_LIST;
	public: static const Byte TAG_MAP;
	public: static const Byte TAG_FUNCREF;
	// Bump this whenever the layout above, or the encoding of a function or a
	// value, changes.  (Opcode changes are caught by Stamp automatically.)

	// Value type tags.

	// The stamp written into every file, which must match exactly for a file to
	// be loaded: the MiniScript version, the format version, and a fingerprint
	// of the opcode set (each opcode's mnemonic, in order), so that any change
	// to the opcodes invalidates old files without anyone having to remember.
	public: static String Stamp();

	// A hash of source text, for telling whether compiled code is current.
	// Differences that cannot change the compiled code are ignored: carriage
	// returns, a leading byte-order mark, and trailing line breaks (which
	// different ways of reading a file treat differently).
	public: static UInt64 SourceHash(String source);

	// Compile source both as a program and as a module, and return the bytes of
	// a .msc file holding both.  fileName is what error messages and stack
	// traces call the source (but see Load, which can rename it).  On a parse
	// or compile error, returns null and sets error (Value.Null on success).
	public: static List<Byte> Build(String source, String fileName, Value* error);

	// Save compiled code as the bytes of a .msc file.  program is the source
	// compiled as a program (Interpreter.CompileProgram), and module the same
	// source compiled as a module (Interpreter.CompileModule); either may be
	// null, to leave that section out.  source is the source they were both
	// compiled from.  Returns null (and sets problem) if the code holds
	// something that can't be saved, which compiled code never should.
	public: static List<Byte> Save(CompiledProgram program, CompiledProgram module, String source, String* problem);

	// Load compiled code from the bytes of a .msc file, as a program (asImport
	// false) or a module for import (asImport true).  fileName is what error
	// messages and stack traces should call the source: the compiled code is
	// adjusted to use it, so it behaves just as if it had been compiled under
	// that name.  If hasSource, source is the script's current source, and the
	// file is refused unless it was compiled from that same source; otherwise
	// source is ignored.
	// Returns null if the file can't be used, setting problem to a phrase
	// saying why, which fits after the file's name: "foo.msc is damaged".
	public: static CompiledProgram Load(List<Byte> bytes, Boolean asImport, String fileName, Boolean hasSource, String source, String* problem);

	// Like Load, but returns the functions ([0] being @main) rather than a
	// CompiledProgram.  Nothing roots them, so run them right away (as the
	// import intrinsic does), or use Load.
	public: static List<FuncDef> LoadFunctions(List<Byte> bytes, Boolean asImport, String fileName, Boolean hasSource, String source, String* problem);

	// Change the file name compiled into these functions (in each FileName and
	// SourceLoc, and a module's @main Name) to newName.  The name they were
	// compiled under is @main's FileName.
	private: static void Rename(List<FuncDef> functions, Boolean asImport, String newName);

	// The start of a SourceLoc for the given file name (see
	// CodeGenerator's function compilation, which makes them).
	private: static String LocPrefix(String fileName);

	// ── Helpers ───────────────────────────────────────────────────────────────

	// The UTF-8 encoding of a string.
	public: static List<Byte> Utf8Bytes(String s);

	// 64-bit FNV-1a hashing.
	private: static UInt64 FnvStart();
	private: static UInt64 FnvAddByte(UInt64 h, Byte b);
	// Add bytes[start..end) to the hash (end -1 meaning the end of the list).
	private: static UInt64 FnvAdd(UInt64 h, List<Byte> bytes, Int32 start, Int32 end);

	// A 64-bit number as 16 hex digits.
	private: static String Hex16(UInt64 n);
}; // end of struct BytecodeFile

class BytecodeWriterStorage : public std::enable_shared_from_this<BytecodeWriterStorage> {
	friend struct BytecodeWriter;
	public: List<Byte> Bytes = List<Byte>::New();
	public: String Problem = "";
	private: List<FuncDef> _functions;

	// Why the last WriteFunctions failed ("" if it didn't).

	// The functions being written, for writing funcrefs as indexes into it.

	public: BytecodeWriterStorage();

	public: Int32 Position();

	public: void WriteByte(Byte b);

	public: void WriteUInt16(UInt16 n);

	public: void WriteUInt32(UInt32 n);

	public: void WriteUInt64(UInt64 n);

	public: void WriteInt32(Int32 n);

	public: void WriteDouble(Double d);

	public: void WriteString(String s);

	// Overwrite a UInt32 written earlier at the given position.
	public: void PatchUInt32(Int32 pos, UInt32 n);

	// Write a list of functions, [0] being @main: one section of the file.
	// Returns false (and sets Problem) if any holds something we can't write.
	public: Boolean WriteFunctions(List<FuncDef> functions);

	private: Boolean WriteFunction(FuncDef f);

	private: Boolean WriteValues(List<Value> values);

	// Write a Value: a type tag, then its data.
	private: Boolean WriteValue(Value v);
}; // end of class BytecodeWriterStorage

class BytecodeReaderStorage : public std::enable_shared_from_this<BytecodeReaderStorage> {
	friend struct BytecodeReader;
	public: Boolean Failed = Boolean(false);
	private: List<Byte> _bytes;
	private: Int32 _pos = 0;
	private: List<FuncDef> _functions;

	// The functions being read, for resolving funcrefs.

	public: BytecodeReaderStorage(List<Byte> bytes);

	public: Int32 Position();

	public: void Seek(Int32 pos);

	// Make sure n more bytes are there to read; if not, fail.
	private: Boolean Need(Int64 n);

	public: Byte ReadByte();

	public: UInt16 ReadUInt16();

	public: UInt32 ReadUInt32();

	public: UInt64 ReadUInt64();

	public: Int32 ReadInt32();

	public: Double ReadDouble();

	public: String ReadString();

	// Read a list of functions, [0] being @main: one section of the file.
	public: List<FuncDef> ReadFunctions();

	private: void ReadFunction(FuncDef f);

	private: void ReadValues(List<Value> values);

	// Read a Value: a type tag, then its data.
	private: Value ReadValue();
}; // end of class BytecodeReaderStorage

// BytecodeWriter: builds the bytes of a .msc file (see BytecodeFile).
struct BytecodeWriter {
	friend class BytecodeWriterStorage;
	protected: std::shared_ptr<BytecodeWriterStorage> storage;
  public:
	BytecodeWriter(std::shared_ptr<BytecodeWriterStorage> stor) : storage(stor) {}
	BytecodeWriter() : storage(nullptr) {}
	BytecodeWriter(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const BytecodeWriter& inst) { return inst.storage == nullptr; }
	private: BytecodeWriterStorage* get() const;

	public: List<Byte>& Bytes() const;
	public: void set_Bytes(List<Byte> _v) const;
	public: String& Problem() const;
	public: void set_Problem(String _v) const;
	private: List<FuncDef>& _functions() const;
	private: void set__functions(List<FuncDef> _v) const;

	// Why the last WriteFunctions failed ("" if it didn't).

	// The functions being written, for writing funcrefs as indexes into it.

	public: static BytecodeWriter New() {
		return BytecodeWriter(std::make_shared<BytecodeWriterStorage>());
	}

	public: inline Int32 Position() const;

	public: inline void WriteByte(Byte b) const;

	public: inline void WriteUInt16(UInt16 n) const;

	public: inline void WriteUInt32(UInt32 n) const;

	public: inline void WriteUInt64(UInt64 n) const;

	public: inline void WriteInt32(Int32 n) const;

	public: inline void WriteDouble(Double d) const;

	public: inline void WriteString(String s) const;

	// Overwrite a UInt32 written earlier at the given position.
	public: inline void PatchUInt32(Int32 pos, UInt32 n) const;

	// Write a list of functions, [0] being @main: one section of the file.
	// Returns false (and sets Problem) if any holds something we can't write.
	public: inline Boolean WriteFunctions(List<FuncDef> functions) const;

	private: inline Boolean WriteFunction(FuncDef f) const;

	private: inline Boolean WriteValues(List<Value> values) const;

	// Write a Value: a type tag, then its data.
	private: inline Boolean WriteValue(Value v) const;
}; // end of struct BytecodeWriter

// BytecodeReader: reads the bytes of a .msc file (see BytecodeFile).
// Reading past the end, or anything else unexpected, sets Failed, after
// which every read returns zero (or an empty string, etc.).
struct BytecodeReader {
	friend class BytecodeReaderStorage;
	protected: std::shared_ptr<BytecodeReaderStorage> storage;
  public:
	BytecodeReader(std::shared_ptr<BytecodeReaderStorage> stor) : storage(stor) {}
	BytecodeReader() : storage(nullptr) {}
	BytecodeReader(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const BytecodeReader& inst) { return inst.storage == nullptr; }
	private: BytecodeReaderStorage* get() const;

	public: Boolean Failed() const;
	public: void set_Failed(Boolean _v) const;
	private: List<Byte>& _bytes() const;
	private: void set__bytes(List<Byte> _v) const;
	private: Int32 _pos() const;
	private: void set__pos(Int32 _v) const;
	private: List<FuncDef>& _functions() const;
	private: void set__functions(List<FuncDef> _v) const;

	// The functions being read, for resolving funcrefs.

	public: static BytecodeReader New(List<Byte> bytes) {
		return BytecodeReader(std::make_shared<BytecodeReaderStorage>(bytes));
	}

	public: inline Int32 Position() const;

	public: inline void Seek(Int32 pos) const;

	// Make sure n more bytes are there to read; if not, fail.
	private: inline Boolean Need(Int64 n) const;

	public: inline Byte ReadByte() const;

	public: inline UInt16 ReadUInt16() const;

	public: inline UInt32 ReadUInt32() const;

	public: inline UInt64 ReadUInt64() const;

	public: inline Int32 ReadInt32() const;

	public: inline Double ReadDouble() const;

	public: inline String ReadString() const;

	// Read a list of functions, [0] being @main: one section of the file.
	public: inline List<FuncDef> ReadFunctions() const;

	private: inline void ReadFunction(FuncDef f) const;

	private: inline void ReadValues(List<Value> values) const;

	// Read a Value: a type tag, then its data.
	private: inline Value ReadValue() const;
}; // end of struct BytecodeReader

// INLINE METHODS

inline BytecodeWriterStorage* BytecodeWriter::get() const { return static_cast<BytecodeWriterStorage*>(storage.get()); }
inline List<Byte>& BytecodeWriter::Bytes() const { return get()->Bytes; }
inline void BytecodeWriter::set_Bytes(List<Byte> _v) const { get()->Bytes = _v; }
inline String& BytecodeWriter::Problem() const { return get()->Problem; }
inline void BytecodeWriter::set_Problem(String _v) const { get()->Problem = _v; }
inline List<FuncDef>& BytecodeWriter::_functions() const { return get()->_functions; }
inline void BytecodeWriter::set__functions(List<FuncDef> _v) const { get()->_functions = _v; }
inline Int32 BytecodeWriter::Position() const { return get()->Position(); }
inline void BytecodeWriter::WriteByte(Byte b) const { return get()->WriteByte(b); }
inline void BytecodeWriter::WriteUInt16(UInt16 n) const { return get()->WriteUInt16(n); }
inline void BytecodeWriter::WriteUInt32(UInt32 n) const { return get()->WriteUInt32(n); }
inline void BytecodeWriter::WriteUInt64(UInt64 n) const { return get()->WriteUInt64(n); }
inline void BytecodeWriter::WriteInt32(Int32 n) const { return get()->WriteInt32(n); }
inline void BytecodeWriter::WriteDouble(Double d) const { return get()->WriteDouble(d); }
inline void BytecodeWriter::WriteString(String s) const { return get()->WriteString(s); }
inline void BytecodeWriter::PatchUInt32(Int32 pos,UInt32 n) const { return get()->PatchUInt32(pos, n); }
inline Boolean BytecodeWriter::WriteFunctions(List<FuncDef> functions) const { return get()->WriteFunctions(functions); }
inline Boolean BytecodeWriter::WriteFunction(FuncDef f) const { return get()->WriteFunction(f); }
inline Boolean BytecodeWriter::WriteValues(List<Value> values) const { return get()->WriteValues(values); }
inline Boolean BytecodeWriter::WriteValue(Value v) const { return get()->WriteValue(v); }

inline BytecodeReaderStorage* BytecodeReader::get() const { return static_cast<BytecodeReaderStorage*>(storage.get()); }
inline Boolean BytecodeReader::Failed() const { return get()->Failed; }
inline void BytecodeReader::set_Failed(Boolean _v) const { get()->Failed = _v; }
inline List<Byte>& BytecodeReader::_bytes() const { return get()->_bytes; }
inline void BytecodeReader::set__bytes(List<Byte> _v) const { get()->_bytes = _v; }
inline Int32 BytecodeReader::_pos() const { return get()->_pos; }
inline void BytecodeReader::set__pos(Int32 _v) const { get()->_pos = _v; }
inline List<FuncDef>& BytecodeReader::_functions() const { return get()->_functions; }
inline void BytecodeReader::set__functions(List<FuncDef> _v) const { get()->_functions = _v; }
inline Int32 BytecodeReader::Position() const { return get()->Position(); }
inline void BytecodeReader::Seek(Int32 pos) const { return get()->Seek(pos); }
inline Boolean BytecodeReader::Need(Int64 n) const { return get()->Need(n); }
inline Byte BytecodeReader::ReadByte() const { return get()->ReadByte(); }
inline UInt16 BytecodeReader::ReadUInt16() const { return get()->ReadUInt16(); }
inline UInt32 BytecodeReader::ReadUInt32() const { return get()->ReadUInt32(); }
inline UInt64 BytecodeReader::ReadUInt64() const { return get()->ReadUInt64(); }
inline Int32 BytecodeReader::ReadInt32() const { return get()->ReadInt32(); }
inline Double BytecodeReader::ReadDouble() const { return get()->ReadDouble(); }
inline String BytecodeReader::ReadString() const { return get()->ReadString(); }
inline List<FuncDef> BytecodeReader::ReadFunctions() const { return get()->ReadFunctions(); }
inline void BytecodeReader::ReadFunction(FuncDef f) const { return get()->ReadFunction(f); }
inline void BytecodeReader::ReadValues(List<Value> values) const { return get()->ReadValues(values); }
inline Value BytecodeReader::ReadValue() const { return get()->ReadValue(); }

} // end of namespace MiniScript
