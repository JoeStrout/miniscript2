// BytecodeFile.cs
//
// Saving compiled MiniScript code to bytes, and loading it back: the format
// of .msc ("MiniScript compiled") files.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "FuncDef.g.h"
// H: #include "CompiledProgram.g.h"
// CPP: #include "Bytecode.g.h"
// CPP: #include "CoreIntrinsics.g.h"
// CPP: #include "ErrorTypes.g.h"
// CPP: #include "Interpreter.g.h"
// CPP: #include "StringUtils.g.h"
// CPP: #include "value_list.h"
// CPP: #include "value_map.h"
// CPP: #include <cstring>

namespace MiniScript {

//
// BytecodeFile: the .msc file format.  One file holds the compiled form of
// one source file, in up to two sections: the source compiled as a program
// (to run), and compiled as a module (to import).  The two differ throughout
// @main, since a program's top-level names are globals while a module's are
// locals, so neither can stand in for the other.
//
// This format is a cache, not an interchange format.  Every file is stamped
// with the exact MiniScript version, format version, and opcode set that made
// it (see Stamp), and a file with any other stamp is refused: we never read
// an old format, so we are never tied to one.  A file also records a hash of
// the source it was compiled from (see SourceHash), so that when the source
// is at hand, a file that no longer matches it is refused too.
//
// Compiled code is trusted input: the loader checks the file's structure
// (stamp, length, section bounds) but does not verify the bytecode itself.
//
// Layout (all integers little-endian):
//
//    "MSBC"                magic number (4 bytes)
//    stamp                 String (see Stamp)
//    sourceHash            UInt64 (see SourceHash)
//    fileLength            UInt32: total length of the file, in bytes
//    programOffset, programLength   UInt32 each; both 0 if no program section
//    moduleOffset, moduleLength     UInt32 each; both 0 if no module section
//    sections...
//
// A section is a function count (UInt32) followed by each function in order,
// [0] being @main.  A String is a UInt32 byte count plus that many bytes of
// UTF-8.  A Value is a type tag byte (see the TAG_ constants) plus its data.
//
public static class BytecodeFile {
	// Bump this whenever the layout above, or the encoding of a function or a
	// value, changes.  (Opcode changes are caught by Stamp automatically.)
	public const Int32 FormatVersion = 1;

	// Value type tags.
	public const Byte TAG_NULL = 0;
	public const Byte TAG_NUMBER = 1;
	public const Byte TAG_STRING = 2;
	public const Byte TAG_LIST = 3;
	public const Byte TAG_MAP = 4;
	public const Byte TAG_FUNCREF = 5;

	// The stamp written into every file, which must match exactly for a file to
	// be loaded: the MiniScript version, the format version, and a fingerprint
	// of the opcode set (each opcode's mnemonic, in order), so that any change
	// to the opcodes invalidates old files without anyone having to remember.
	public static String Stamp() {
		UInt64 h = FnvStart();
		for (Int32 i = 0; i < (Int32)Opcode.OP__COUNT; i++) {
			h = FnvAdd(h, Utf8Bytes(BytecodeUtil.ToMnemonic((Opcode)i)), 0, -1);
			h = FnvAddByte(h, 0);
		}
		return StringUtils.Format("MiniScript {0} bytecode format {1} opcodes {2}",
			CoreIntrinsics.MiniScriptVersion, FormatVersion, Hex16(h));
	}

	// A hash of source text, for telling whether compiled code is current.
	// Differences that cannot change the compiled code are ignored: carriage
	// returns, a leading byte-order mark, and trailing line breaks (which
	// different ways of reading a file treat differently).
	public static UInt64 SourceHash(String source) {
		List<Byte> bytes = Utf8Bytes(source);
		Int32 start = 0;
		Int32 end = bytes.Count;
		if (end >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) start = 3;
		while (end > start && (bytes[end - 1] == 10 || bytes[end - 1] == 13)) end--;
		UInt64 h = FnvStart();
		for (Int32 i = start; i < end; i++) {
			if (bytes[i] != 13) h = FnvAddByte(h, bytes[i]);
		}
		return h;
	}

	//
	// Compile source both as a program and as a module, and return the bytes of
	// a .msc file holding both.  fileName is what error messages and stack
	// traces call the source (but see Load, which can rename it).  On a parse
	// or compile error, returns null and sets error (Value.Null on success).
	//
	public static List<Byte> Build(String source, String fileName, out Value error) {
		CompiledProgram program = Interpreter.CompileProgram(source, fileName, out error);
		if (program == null) return null;
		CompiledProgram module = Interpreter.CompileModule(source, fileName, out error);
		if (module == null) {
			program.Release();
			return null;
		}
		String problem;
		List<Byte> result = Save(program, module, source, out problem);
		program.Release();
		module.Release();
		if (result == null) error = ErrorTypes.CompilerError(problem);
		return result;
	}

	//
	// Save compiled code as the bytes of a .msc file.  program is the source
	// compiled as a program (Interpreter.CompileProgram), and module the same
	// source compiled as a module (Interpreter.CompileModule); either may be
	// null, to leave that section out.  source is the source they were both
	// compiled from.  Returns null (and sets problem) if the code holds
	// something that can't be saved, which compiled code never should.
	//
	public static List<Byte> Save(CompiledProgram program, CompiledProgram module, String source, out String problem) {
		problem = "";
		BytecodeWriter w = new BytecodeWriter();
		w.WriteByte(77); w.WriteByte(83); w.WriteByte(66); w.WriteByte(67);   // "MSBC"
		w.WriteString(Stamp());
		w.WriteUInt64(SourceHash(source));
		Int32 lengthPos = w.Position();
		w.WriteUInt32(0);
		Int32 tablePos = w.Position();
		for (Int32 i = 0; i < 4; i++) w.WriteUInt32(0);

		for (Int32 section = 0; section < 2; section++) {
			CompiledProgram compiled = program;
			if (section == 1) compiled = module;
			if (compiled == null) continue;
			Int32 start = w.Position();
			if (!w.WriteFunctions(compiled.Functions)) {
				problem = w.Problem;
				return null;
			}
			w.PatchUInt32(tablePos + section * 8, (UInt32)start);
			w.PatchUInt32(tablePos + section * 8 + 4, (UInt32)(w.Position() - start));
		}
		w.PatchUInt32(lengthPos, (UInt32)w.Position());
		return w.Bytes;
	}

	//
	// Load compiled code from the bytes of a .msc file, as a program (asImport
	// false) or a module for import (asImport true).  fileName is what error
	// messages and stack traces should call the source: the compiled code is
	// adjusted to use it, so it behaves just as if it had been compiled under
	// that name.  If hasSource, source is the script's current source, and the
	// file is refused unless it was compiled from that same source; otherwise
	// source is ignored.
	//
	// Returns null if the file can't be used, setting problem to a phrase
	// saying why, which fits after the file's name: "foo.msc is damaged".
	//
	public static CompiledProgram Load(List<Byte> bytes, Boolean asImport, String fileName, Boolean hasSource, String source, out String problem) {
		List<FuncDef> functions = LoadFunctions(bytes, asImport, fileName, hasSource, source, out problem);
		if (functions == null) return null;
		return new CompiledProgram(functions);
	}

	//
	// Like Load, but returns the functions ([0] being @main) rather than a
	// CompiledProgram.  Nothing roots them, so run them right away (as the
	// import intrinsic does), or use Load.
	//
	public static List<FuncDef> LoadFunctions(List<Byte> bytes, Boolean asImport, String fileName, Boolean hasSource, String source, out String problem) {
		problem = "";
		BytecodeReader r = new BytecodeReader(bytes);
		if (bytes.Count < 4 || r.ReadByte() != 77 || r.ReadByte() != 83
				|| r.ReadByte() != 66 || r.ReadByte() != 67) {
			problem = "is not a MiniScript bytecode file";
			return null;
		}
		String stamp = r.ReadString();
		if (r.Failed || stamp != Stamp()) {
			problem = "was compiled by a different version of MiniScript";
			return null;
		}
		UInt64 sourceHash = r.ReadUInt64();
		UInt32 fileLength = r.ReadUInt32();
		UInt32 programOffset = r.ReadUInt32();
		UInt32 programLength = r.ReadUInt32();
		UInt32 moduleOffset = r.ReadUInt32();
		UInt32 moduleLength = r.ReadUInt32();
		if (r.Failed || fileLength != (UInt32)bytes.Count) {
			problem = "is damaged";
			return null;
		}
		if (hasSource && sourceHash != SourceHash(source)) {
			problem = "is out of date with its source";
			return null;
		}
		UInt32 offset = programOffset;
		UInt32 length = programLength;
		if (asImport) {
			offset = moduleOffset;
			length = moduleLength;
		}
		if (length == 0) {
			if (asImport) {
				problem = "holds no compiled module";
			} else {
				problem = "holds no compiled program";
			}
			return null;
		}
		if ((UInt64)offset + (UInt64)length > (UInt64)bytes.Count) {
			problem = "is damaged";
			return null;
		}
		r.Seek((Int32)offset);
		List<FuncDef> functions = r.ReadFunctions();
		if (r.Failed || r.Position() != (Int32)(offset + length)) {
			problem = "is damaged";
			return null;
		}
		Rename(functions, asImport, fileName);
		return functions;
	}

	// Change the file name compiled into these functions (in each FileName and
	// SourceLoc, and a module's @main Name) to newName.  The name they were
	// compiled under is @main's FileName.
	private static void Rename(List<FuncDef> functions, Boolean asImport, String newName) {
		FuncDef mainFunc = functions[0];
		String oldName = mainFunc.FileName;
		if (oldName == newName) return;
		String oldLoc = LocPrefix(oldName);
		String newLoc = LocPrefix(newName);
		for (Int32 i = 0; i < functions.Count; i++) {
			FuncDef f = functions[i];
			if (f.FileName == oldName) f.FileName = newName;
			if (f.SourceLoc.StartsWith(oldLoc)) {
				f.SourceLoc = newLoc + f.SourceLoc.Substring(oldLoc.Length);
			}
		}
		if (asImport && mainFunc.Name == oldName) mainFunc.Name = newName;
	}

	// The start of a SourceLoc for the given file name (see
	// CodeGenerator's function compilation, which makes them).
	private static String LocPrefix(String fileName) {
		if (fileName == "") return "(current program) line ";
		return fileName + " line ";
	}

	// ── Helpers ───────────────────────────────────────────────────────────────

	// The UTF-8 encoding of a string.
	public static List<Byte> Utf8Bytes(String s) {
		//*** BEGIN CS_ONLY ***
		return new List<Byte>(System.Text.Encoding.UTF8.GetBytes(s));
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		Int32 n = s.LengthB();
		List<Byte> result = List<Byte>::New(n);
		const char* p = s.c_str();
		for (Int32 i = 0; i < n; i++) result.Add((Byte)p[i]);
		return result;
		*** END CPP_ONLY ***/
	}

	// 64-bit FNV-1a hashing.
	private static UInt64 FnvStart() {
		return 0xCBF29CE484222325UL;
	}
	private static UInt64 FnvAddByte(UInt64 h, Byte b) {
		return (h ^ (UInt64)b) * 0x100000001B3UL;
	}
	// Add bytes[start..end) to the hash (end -1 meaning the end of the list).
	private static UInt64 FnvAdd(UInt64 h, List<Byte> bytes, Int32 start, Int32 end) {
		if (end < 0) end = bytes.Count;
		for (Int32 i = start; i < end; i++) h = FnvAddByte(h, bytes[i]);
		return h;
	}

	// A 64-bit number as 16 hex digits.
	private static String Hex16(UInt64 n) {
		String digits = "0123456789abcdef";
		List<String> parts = new List<String>(16);
		for (Int32 shift = 60; shift >= 0; shift -= 4) {
			Int32 d = (Int32)((n >> shift) & 0xF);
			parts.Add(digits.Substring(d, 1));
		}
		return String.Join("", parts);
	}
}

//
// BytecodeWriter: builds the bytes of a .msc file (see BytecodeFile).
//
public class BytecodeWriter {
	public List<Byte> Bytes = new List<Byte>();

	// Why the last WriteFunctions failed ("" if it didn't).
	public String Problem = "";

	// The functions being written, for writing funcrefs as indexes into it.
	private List<FuncDef> _functions;

	public BytecodeWriter() {
	}

	public Int32 Position() {
		return Bytes.Count;
	}

	public void WriteByte(Byte b) {
		Bytes.Add(b);
	}

	public void WriteUInt16(UInt16 n) {
		Bytes.Add((Byte)(n & 0xFF));
		Bytes.Add((Byte)((n >> 8) & 0xFF));
	}

	public void WriteUInt32(UInt32 n) {
		Bytes.Add((Byte)(n & 0xFF));
		Bytes.Add((Byte)((n >> 8) & 0xFF));
		Bytes.Add((Byte)((n >> 16) & 0xFF));
		Bytes.Add((Byte)((n >> 24) & 0xFF));
	}

	public void WriteUInt64(UInt64 n) {
		WriteUInt32((UInt32)(n & 0xFFFFFFFFUL));
		WriteUInt32((UInt32)(n >> 32));
	}

	public void WriteInt32(Int32 n) {
		WriteUInt32((UInt32)n);
	}

	public void WriteDouble(Double d) {
		UInt64 bits = (UInt64)BitConverter.DoubleToInt64Bits(d); // CPP: UInt64 bits; memcpy(&bits, &d, sizeof(bits));
		WriteUInt64(bits);
	}

	public void WriteString(String s) {
		List<Byte> utf8 = BytecodeFile.Utf8Bytes(s);
		WriteUInt32((UInt32)utf8.Count);
		for (Int32 i = 0; i < utf8.Count; i++) Bytes.Add(utf8[i]);
	}

	// Overwrite a UInt32 written earlier at the given position.
	public void PatchUInt32(Int32 pos, UInt32 n) {
		Bytes[pos] = (Byte)(n & 0xFF);
		Bytes[pos + 1] = (Byte)((n >> 8) & 0xFF);
		Bytes[pos + 2] = (Byte)((n >> 16) & 0xFF);
		Bytes[pos + 3] = (Byte)((n >> 24) & 0xFF);
	}

	// Write a list of functions, [0] being @main: one section of the file.
	// Returns false (and sets Problem) if any holds something we can't write.
	public Boolean WriteFunctions(List<FuncDef> functions) {
		_functions = functions;
		WriteUInt32((UInt32)functions.Count);
		for (Int32 i = 0; i < functions.Count; i++) {
			if (!WriteFunction(functions[i])) return false;
		}
		return true;
	}

	private Boolean WriteFunction(FuncDef f) {
		if (f.NativeCallback != null) {
			Problem = "a compiled program can't contain an intrinsic";
			return false;
		}
		WriteString(f.Name);
		WriteString(f.Note);
		WriteString(f.SourceLoc);
		WriteString(f.FileName);
		WriteUInt16(f.MaxRegs);
		WriteUInt16((UInt16)f.SelfReg);
		WriteUInt16((UInt16)f.SuperReg);
		List<UInt32> code = f.Code;
		WriteUInt32((UInt32)code.Count);
		for (Int32 i = 0; i < code.Count; i++) WriteUInt32(code[i]);
		if (!WriteValues(f.Constants)) return false;
		if (!WriteValues(f.ParamNames)) return false;
		if (!WriteValues(f.ParamDefaults)) return false;
		if (!WriteValues(f.GlobalNames)) return false;
		Int32 lineCount = f.LineTableCount();
		WriteUInt32((UInt32)lineCount);
		for (Int32 i = 0; i < lineCount; i++) {
			WriteInt32(f.LineTablePC(i));
			WriteInt32(f.LineTableLine(i));
		}
		return true;
	}

	private Boolean WriteValues(List<Value> values) {
		WriteUInt32((UInt32)values.Count);
		for (Int32 i = 0; i < values.Count; i++) {
			if (!WriteValue(values[i])) return false;
		}
		return true;
	}

	// Write a Value: a type tag, then its data.
	private Boolean WriteValue(Value v) {
		if (v.IsNull()) {
			WriteByte(BytecodeFile.TAG_NULL);
		} else if (v.IsNumber()) {
			WriteByte(BytecodeFile.TAG_NUMBER);
			WriteDouble(v.DoubleValue());
		} else if (v.IsString()) {
			WriteByte(BytecodeFile.TAG_STRING);
			WriteString(v.AsCString());
		} else if (v.IsList()) {
			WriteByte(BytecodeFile.TAG_LIST);
			WriteByte((Byte)(v.IsFrozen() ? 1 : 0));
			Int32 count = v.ListCount();
			WriteUInt32((UInt32)count);
			for (Int32 i = 0; i < count; i++) {
				if (!WriteValue(v.ListGet(i))) return false;
			}
		} else if (v.IsMap()) {
			WriteByte(BytecodeFile.TAG_MAP);
			WriteByte((Byte)(v.IsFrozen() ? 1 : 0));
			WriteUInt32((UInt32)v.MapCount());
			// CPP: Value iterKey, iterVal;
			MapIterator iter = v.Iterator();
			while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
				if (!WriteValue(iter.Key)) return false; // CPP: if (!WriteValue(iterKey)) return false;
				if (!WriteValue(iter.Val)) return false; // CPP: if (!WriteValue(iterVal)) return false;
			}
		} else if (v.IsFuncRef()) {
			// A function template: an index into the functions being written.
			// (A closure, with outer variables bound, exists only at run time.)
			if (!v.OuterVars().IsNull()) {
				Problem = "a compiled program can't contain a closure";
				return false;
			}
			FuncDef target = v.FunctionDef();
			Int32 index = -1;
			for (Int32 i = 0; i < _functions.Count; i++) {
				if (_functions[i] == target) { // CPP: if (_functions[i].get_storage() == target.get_storage()) {
					index = i;
					break;
				}
			}
			if (index < 0) {
				Problem = "a compiled program refers to a function outside itself";
				return false;
			}
			WriteByte(BytecodeFile.TAG_FUNCREF);
			WriteUInt32((UInt32)index);
		} else {
			Problem = StringUtils.Format("a compiled program can't contain a {0}", v.TypeName());
			return false;
		}
		return true;
	}
}

//
// BytecodeReader: reads the bytes of a .msc file (see BytecodeFile).
// Reading past the end, or anything else unexpected, sets Failed, after
// which every read returns zero (or an empty string, etc.).
//
public class BytecodeReader {
	public Boolean Failed = false;

	private List<Byte> _bytes;
	private Int32 _pos = 0;

	// The functions being read, for resolving funcrefs.
	private List<FuncDef> _functions;

	public BytecodeReader(List<Byte> bytes) {
		_bytes = bytes;
	}

	public Int32 Position() {
		return _pos;
	}

	public void Seek(Int32 pos) {
		_pos = pos;
	}

	// Make sure n more bytes are there to read; if not, fail.
	private Boolean Need(Int64 n) {
		if (Failed) return false;
		if (n < 0 || (Int64)_pos + n > (Int64)_bytes.Count) {
			Failed = true;
			return false;
		}
		return true;
	}

	public Byte ReadByte() {
		if (!Need(1)) return 0;
		Byte b = _bytes[_pos];
		_pos++;
		return b;
	}

	public UInt16 ReadUInt16() {
		if (!Need(2)) return 0;
		UInt16 n = (UInt16)(_bytes[_pos] | (_bytes[_pos + 1] << 8));
		_pos += 2;
		return n;
	}

	public UInt32 ReadUInt32() {
		if (!Need(4)) return 0;
		UInt32 n = (UInt32)_bytes[_pos] | ((UInt32)_bytes[_pos + 1] << 8)
			| ((UInt32)_bytes[_pos + 2] << 16) | ((UInt32)_bytes[_pos + 3] << 24);
		_pos += 4;
		return n;
	}

	public UInt64 ReadUInt64() {
		UInt64 lo = ReadUInt32();
		UInt64 hi = ReadUInt32();
		return lo | (hi << 32);
	}

	public Int32 ReadInt32() {
		return (Int32)ReadUInt32();
	}

	public Double ReadDouble() {
		UInt64 bits = ReadUInt64();
		return BitConverter.Int64BitsToDouble((Int64)bits); // CPP: Double d; memcpy(&d, &bits, sizeof(d)); return d;
	}

	public String ReadString() {
		UInt32 len = ReadUInt32();
		if (!Need((Int64)len)) return "";
		//*** BEGIN CS_ONLY ***
		Byte[] buf = new Byte[len];
		for (Int32 i = 0; i < (Int32)len; i++) buf[i] = _bytes[_pos + i];
		String result = System.Text.Encoding.UTF8.GetString(buf);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		std::string buf;
		buf.reserve(len);
		for (Int32 i = 0; i < (Int32)len; i++) buf.push_back((char)_bytes[_pos + i]);
		String result(buf.data(), buf.size());
		*** END CPP_ONLY ***/
		_pos += (Int32)len;
		return result;
	}

	// Read a list of functions, [0] being @main: one section of the file.
	public List<FuncDef> ReadFunctions() {
		UInt32 count = ReadUInt32();
		// Each function takes well over 4 bytes; a count too big to fit in what's
		// left of the file is damage, not something to allocate for.
		if (!Need((Int64)count * 4)) return null;
		_functions = new List<FuncDef>((Int32)count);
		for (Int32 i = 0; i < (Int32)count; i++) _functions.Add(new FuncDef());
		for (Int32 i = 0; i < (Int32)count; i++) {
			ReadFunction(_functions[i]);
			if (Failed) return null;
		}
		if (count == 0) Failed = true;
		return _functions;
	}

	private void ReadFunction(FuncDef f) {
		f.Name = ReadString();
		f.Note = ReadString();
		f.SourceLoc = ReadString();
		f.FileName = ReadString();
		f.MaxRegs = ReadUInt16();
		f.SelfReg = (Int16)ReadUInt16();
		f.SuperReg = (Int16)ReadUInt16();
		UInt32 codeCount = ReadUInt32();
		if (!Need((Int64)codeCount * 4)) return;
		List<UInt32> code = f.Code;
		for (Int32 i = 0; i < (Int32)codeCount; i++) code.Add(ReadUInt32());
		ReadValues(f.Constants);
		ReadValues(f.ParamNames);
		ReadValues(f.ParamDefaults);
		List<Value> globalNames = f.GlobalNames;
		List<Int32> globalSlots = f.GlobalSlots;
		ReadValues(globalNames);
		for (Int32 i = 0; i < globalNames.Count; i++) globalSlots.Add(-1);
		UInt32 lineCount = ReadUInt32();
		if (!Need((Int64)lineCount * 8)) return;
		for (Int32 i = 0; i < (Int32)lineCount; i++) {
			Int32 pc = ReadInt32();
			Int32 line = ReadInt32();
			f.AddLineTableEntry(pc, line);
		}
	}

	private void ReadValues(List<Value> values) {
		UInt32 count = ReadUInt32();
		if (!Need((Int64)count)) return;   // at least a tag byte each
		for (Int32 i = 0; i < (Int32)count; i++) {
			values.Add(ReadValue());
			if (Failed) return;
		}
	}

	// Read a Value: a type tag, then its data.
	private Value ReadValue() {
		Byte tag = ReadByte();
		if (Failed) return Value.Null;
		if (tag == BytecodeFile.TAG_NULL) return Value.Null;
		if (tag == BytecodeFile.TAG_NUMBER) return new Value(ReadDouble());
		if (tag == BytecodeFile.TAG_STRING) return Value.make_string(ReadString());
		if (tag == BytecodeFile.TAG_LIST) {
			Boolean frozen = (ReadByte() != 0);
			UInt32 count = ReadUInt32();
			if (!Need((Int64)count)) return Value.Null;
			Value list = Value.make_list((Int32)count);
			for (Int32 i = 0; i < (Int32)count; i++) {
				list.Push(ReadValue());
				if (Failed) return Value.Null;
			}
			if (frozen) list.Freeze();
			return list;
		}
		if (tag == BytecodeFile.TAG_MAP) {
			Boolean frozen = (ReadByte() != 0);
			UInt32 count = ReadUInt32();
			if (!Need((Int64)count * 2)) return Value.Null;
			Value map = Value.make_map((Int32)count);
			for (Int32 i = 0; i < (Int32)count; i++) {
				Value key = ReadValue();
				Value val = ReadValue();
				if (Failed) return Value.Null;
				map.MapSet(key, val);
			}
			if (frozen) map.Freeze();
			return map;
		}
		if (tag == BytecodeFile.TAG_FUNCREF) {
			UInt32 index = ReadUInt32();
			if (Failed || index >= (UInt32)_functions.Count) {
				Failed = true;
				return Value.Null;
			}
			return Value.make_funcref(_functions[(Int32)index], Value.Null);
		}
		Failed = true;
		return Value.Null;
	}
}

}
