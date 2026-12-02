// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: BytecodeFile.cs

#include "BytecodeFile.g.h"
#include "Bytecode.g.h"
#include "CoreIntrinsics.g.h"
#include "ErrorTypes.g.h"
#include "Interpreter.g.h"
#include "StringUtils.g.h"
#include "value_list.h"
#include "value_map.h"
#include <cstring>

namespace MiniScript {

const Int32 BytecodeFile::FormatVersion = 1;
const Byte BytecodeFile::TAG_NULL = 0;
const Byte BytecodeFile::TAG_NUMBER = 1;
const Byte BytecodeFile::TAG_STRING = 2;
const Byte BytecodeFile::TAG_LIST = 3;
const Byte BytecodeFile::TAG_MAP = 4;
const Byte BytecodeFile::TAG_FUNCREF = 5;
String BytecodeFile::Stamp() {
	UInt64 h = FnvStart();
	for (Int32 i = 0; i < (Int32)Opcode::OP__COUNT; i++) {
		h = FnvAdd(h, Utf8Bytes(BytecodeUtil::ToMnemonic((Opcode)i)), 0, -1);
		h = FnvAddByte(h, 0);
	}
	return StringUtils::Format("MiniScript {0} bytecode format {1} opcodes {2}",
		CoreIntrinsics::MiniScriptVersion, FormatVersion, Hex16(h));
}
UInt64 BytecodeFile::SourceHash(String source) {
	List<Byte> bytes = Utf8Bytes(source);
	Int32 start = 0;
	Int32 end = bytes.Count();
	if (end >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) start = 3;
	while (end > start && (bytes[end - 1] == 10 || bytes[end - 1] == 13)) end--;
	UInt64 h = FnvStart();
	for (Int32 i = start; i < end; i++) {
		if (bytes[i] != 13) h = FnvAddByte(h, bytes[i]);
	}
	return h;
}
List<Byte> BytecodeFile::Build(String source,String fileName,Value* error) {
	CompiledProgram program = Interpreter::CompileProgram(source, fileName, &*error);
	if (IsNull(program)) return nullptr;
	CompiledProgram module = Interpreter::CompileModule(source, fileName, &*error);
	if (IsNull(module)) {
		program.Release();
		return nullptr;
	}
	String problem;
	List<Byte> result = Save(program, module, source, &problem);
	program.Release();
	module.Release();
	if (IsNull(result)) *error = ErrorTypes::CompilerError(problem);
	return result;
}
List<Byte> BytecodeFile::Save(CompiledProgram program,CompiledProgram module,String source,String* problem) {
	*problem = "";
	BytecodeWriter w =  BytecodeWriter::New();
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
		if (IsNull(compiled)) continue;
		Int32 start = w.Position();
		if (!w.WriteFunctions(compiled.Functions())) {
			*problem = w.Problem();
			return nullptr;
		}
		w.PatchUInt32(tablePos + section * 8, (UInt32)start);
		w.PatchUInt32(tablePos + section * 8 + 4, (UInt32)(w.Position() - start));
	}
	w.PatchUInt32(lengthPos, (UInt32)w.Position());
	return w.Bytes();
}
CompiledProgram BytecodeFile::Load(List<Byte> bytes,Boolean asImport,String fileName,Boolean hasSource,String source,String* problem) {
	List<FuncDef> functions = LoadFunctions(bytes, asImport, fileName, hasSource, source, &*problem);
	if (IsNull(functions)) return nullptr;
	return  CompiledProgram::New(functions);
}
List<FuncDef> BytecodeFile::LoadFunctions(List<Byte> bytes,Boolean asImport,String fileName,Boolean hasSource,String source,String* problem) {
	*problem = "";
	BytecodeReader r =  BytecodeReader::New(bytes);
	if (bytes.Count() < 4 || r.ReadByte() != 77 || r.ReadByte() != 83
			|| r.ReadByte() != 66 || r.ReadByte() != 67) {
		*problem = "is not a MiniScript bytecode file";
		return nullptr;
	}
	String stamp = r.ReadString();
	if (r.Failed() || stamp != Stamp()) {
		*problem = "was compiled by a different version of MiniScript";
		return nullptr;
	}
	UInt64 sourceHash = r.ReadUInt64();
	UInt32 fileLength = r.ReadUInt32();
	UInt32 programOffset = r.ReadUInt32();
	UInt32 programLength = r.ReadUInt32();
	UInt32 moduleOffset = r.ReadUInt32();
	UInt32 moduleLength = r.ReadUInt32();
	if (r.Failed() || fileLength != (UInt32)bytes.Count()) {
		*problem = "is damaged";
		return nullptr;
	}
	if (hasSource && sourceHash != SourceHash(source)) {
		*problem = "is out of date with its source";
		return nullptr;
	}
	UInt32 offset = programOffset;
	UInt32 length = programLength;
	if (asImport) {
		offset = moduleOffset;
		length = moduleLength;
	}
	if (length == 0) {
		if (asImport) {
			*problem = "holds no compiled module";
		} else {
			*problem = "holds no compiled program";
		}
		return nullptr;
	}
	if ((UInt64)offset + (UInt64)length > (UInt64)bytes.Count()) {
		*problem = "is damaged";
		return nullptr;
	}
	r.Seek((Int32)offset);
	List<FuncDef> functions = r.ReadFunctions();
	if (r.Failed() || r.Position() != (Int32)(offset + length)) {
		*problem = "is damaged";
		return nullptr;
	}
	Rename(functions, asImport, fileName);
	return functions;
}
void BytecodeFile::Rename(List<FuncDef> functions,Boolean asImport,String newName) {
	FuncDef mainFunc = functions[0];
	String oldName = mainFunc.FileName();
	if (oldName == newName) return;
	String oldLoc = LocPrefix(oldName);
	String newLoc = LocPrefix(newName);
	for (Int32 i = 0; i < functions.Count(); i++) {
		FuncDef f = functions[i];
		if (f.FileName() == oldName) f.set_FileName(newName);
		if (f.SourceLoc().StartsWith(oldLoc)) {
			f.set_SourceLoc(newLoc + f.SourceLoc().Substring(oldLoc.Length()));
		}
	}
	if (asImport && mainFunc.Name() == oldName) mainFunc.set_Name(newName);
}
String BytecodeFile::LocPrefix(String fileName) {
	if (fileName == "") return "(current program) line ";
	return fileName + " line ";
}
List<Byte> BytecodeFile::Utf8Bytes(String s) {
	Int32 n = s.LengthB();
	List<Byte> result = List<Byte>::New(n);
	const char* p = s.c_str();
	for (Int32 i = 0; i < n; i++) result.Add((Byte)p[i]);
	return result;
}
UInt64 BytecodeFile::FnvStart() {
	return 0xCBF29CE484222325UL;
}
UInt64 BytecodeFile::FnvAddByte(UInt64 h,Byte b) {
	return (h ^ (UInt64)b) * 0x100000001B3UL;
}
UInt64 BytecodeFile::FnvAdd(UInt64 h,List<Byte> bytes,Int32 start,Int32 end) {
	if (end < 0) end = bytes.Count();
	for (Int32 i = start; i < end; i++) h = FnvAddByte(h, bytes[i]);
	return h;
}
String BytecodeFile::Hex16(UInt64 n) {
	String digits = "0123456789abcdef";
	List<String> parts =  List<String>::New(16);
	for (Int32 shift = 60; shift >= 0; shift -= 4) {
		Int32 d = (Int32)((n >> shift) & 0xF);
		parts.Add(digits.Substring(d, 1));
	}
	return String::Join("", parts);
}

BytecodeWriterStorage::BytecodeWriterStorage() {
}
Int32 BytecodeWriterStorage::Position() {
	return Bytes.Count();
}
void BytecodeWriterStorage::WriteByte(Byte b) {
	Bytes.Add(b);
}
void BytecodeWriterStorage::WriteUInt16(UInt16 n) {
	Bytes.Add((Byte)(n & 0xFF));
	Bytes.Add((Byte)((n >> 8) & 0xFF));
}
void BytecodeWriterStorage::WriteUInt32(UInt32 n) {
	Bytes.Add((Byte)(n & 0xFF));
	Bytes.Add((Byte)((n >> 8) & 0xFF));
	Bytes.Add((Byte)((n >> 16) & 0xFF));
	Bytes.Add((Byte)((n >> 24) & 0xFF));
}
void BytecodeWriterStorage::WriteUInt64(UInt64 n) {
	WriteUInt32((UInt32)(n & 0xFFFFFFFFUL));
	WriteUInt32((UInt32)(n >> 32));
}
void BytecodeWriterStorage::WriteInt32(Int32 n) {
	WriteUInt32((UInt32)n);
}
void BytecodeWriterStorage::WriteDouble(Double d) {
	UInt64 bits; memcpy(&bits, &d, sizeof(bits));
	WriteUInt64(bits);
}
void BytecodeWriterStorage::WriteString(String s) {
	List<Byte> utf8 = BytecodeFile::Utf8Bytes(s);
	WriteUInt32((UInt32)utf8.Count());
	for (Int32 i = 0; i < utf8.Count(); i++) Bytes.Add(utf8[i]);
}
void BytecodeWriterStorage::PatchUInt32(Int32 pos,UInt32 n) {
	Bytes[pos] = (Byte)(n & 0xFF);
	Bytes[pos + 1] = (Byte)((n >> 8) & 0xFF);
	Bytes[pos + 2] = (Byte)((n >> 16) & 0xFF);
	Bytes[pos + 3] = (Byte)((n >> 24) & 0xFF);
}
Boolean BytecodeWriterStorage::WriteFunctions(List<FuncDef> functions) {
	_functions = functions;
	WriteUInt32((UInt32)functions.Count());
	for (Int32 i = 0; i < functions.Count(); i++) {
		if (!WriteFunction(functions[i])) return Boolean(false);
	}
	return Boolean(true);
}
Boolean BytecodeWriterStorage::WriteFunction(FuncDef f) {
	if (!IsNull(f.NativeCallback())) {
		Problem = "a compiled program can't contain an intrinsic";
		return Boolean(false);
	}
	WriteString(f.Name());
	WriteString(f.Note());
	WriteString(f.SourceLoc());
	WriteString(f.FileName());
	WriteUInt16(f.MaxRegs());
	WriteUInt16((UInt16)f.SelfReg());
	WriteUInt16((UInt16)f.SuperReg());
	List<UInt32> code = f.Code();
	WriteUInt32((UInt32)code.Count());
	for (Int32 i = 0; i < code.Count(); i++) WriteUInt32(code[i]);
	if (!WriteValues(f.Constants())) return Boolean(false);
	if (!WriteValues(f.ParamNames())) return Boolean(false);
	if (!WriteValues(f.ParamDefaults())) return Boolean(false);
	if (!WriteValues(f.GlobalNames())) return Boolean(false);
	Int32 lineCount = f.LineTableCount();
	WriteUInt32((UInt32)lineCount);
	for (Int32 i = 0; i < lineCount; i++) {
		WriteInt32(f.LineTablePC(i));
		WriteInt32(f.LineTableLine(i));
	}
	return Boolean(true);
}
Boolean BytecodeWriterStorage::WriteValues(List<Value> values) {
	WriteUInt32((UInt32)values.Count());
	for (Int32 i = 0; i < values.Count(); i++) {
		if (!WriteValue(values[i])) return Boolean(false);
	}
	return Boolean(true);
}
Boolean BytecodeWriterStorage::WriteValue(Value v) {
	if (v.IsNull()) {
		WriteByte(BytecodeFile::TAG_NULL);
	} else if (v.IsNumber()) {
		WriteByte(BytecodeFile::TAG_NUMBER);
		WriteDouble(v.DoubleValue());
	} else if (v.IsString()) {
		WriteByte(BytecodeFile::TAG_STRING);
		WriteString(v.AsCString());
	} else if (v.IsList()) {
		WriteByte(BytecodeFile::TAG_LIST);
		WriteByte((Byte)(v.IsFrozen() ? 1 : 0));
		Int32 count = v.ListCount();
		WriteUInt32((UInt32)count);
		for (Int32 i = 0; i < count; i++) {
			if (!WriteValue(v.ListGet(i))) return Boolean(false);
		}
	} else if (v.IsMap()) {
		WriteByte(BytecodeFile::TAG_MAP);
		WriteByte((Byte)(v.IsFrozen() ? 1 : 0));
		WriteUInt32((UInt32)v.MapCount());
		Value iterKey, iterVal;
		MapIterator iter = v.Iterator();
		while (map_iterator_next(&iter, &iterKey, &iterVal)) {
			if (!WriteValue(iterKey)) return false;
			if (!WriteValue(iterVal)) return false;
		}
	} else if (v.IsFuncRef()) {
		// A function template: an index into the functions being written.
		// (A closure, with outer variables bound, exists only at run time.)
		if (!v.OuterVars().IsNull()) {
			Problem = "a compiled program can't contain a closure";
			return Boolean(false);
		}
		FuncDef target = v.FunctionDef();
		Int32 index = -1;
		for (Int32 i = 0; i < _functions.Count(); i++) {
			if (_functions[i].get_storage() == target.get_storage()) {
				index = i;
				break;
			}
		}
		if (index < 0) {
			Problem = "a compiled program refers to a function outside itself";
			return Boolean(false);
		}
		WriteByte(BytecodeFile::TAG_FUNCREF);
		WriteUInt32((UInt32)index);
	} else {
		Problem = StringUtils::Format("a compiled program can't contain a {0}", v.TypeName());
		return Boolean(false);
	}
	return Boolean(true);
}

BytecodeReaderStorage::BytecodeReaderStorage(List<Byte> bytes) {
	_bytes = bytes;
}
Int32 BytecodeReaderStorage::Position() {
	return _pos;
}
void BytecodeReaderStorage::Seek(Int32 pos) {
	_pos = pos;
}
Boolean BytecodeReaderStorage::Need(Int64 n) {
	if (Failed) return Boolean(false);
	if (n < 0 || (Int64)_pos + n > (Int64)_bytes.Count()) {
		Failed = Boolean(true);
		return Boolean(false);
	}
	return Boolean(true);
}
Byte BytecodeReaderStorage::ReadByte() {
	if (!Need(1)) return 0;
	Byte b = _bytes[_pos];
	_pos++;
	return b;
}
UInt16 BytecodeReaderStorage::ReadUInt16() {
	if (!Need(2)) return 0;
	UInt16 n = (UInt16)(_bytes[_pos] | (_bytes[_pos + 1] << 8));
	_pos += 2;
	return n;
}
UInt32 BytecodeReaderStorage::ReadUInt32() {
	if (!Need(4)) return 0;
	UInt32 n = (UInt32)_bytes[_pos] | ((UInt32)_bytes[_pos + 1] << 8)
		| ((UInt32)_bytes[_pos + 2] << 16) | ((UInt32)_bytes[_pos + 3] << 24);
	_pos += 4;
	return n;
}
UInt64 BytecodeReaderStorage::ReadUInt64() {
	UInt64 lo = ReadUInt32();
	UInt64 hi = ReadUInt32();
	return lo | (hi << 32);
}
Int32 BytecodeReaderStorage::ReadInt32() {
	return (Int32)ReadUInt32();
}
Double BytecodeReaderStorage::ReadDouble() {
	UInt64 bits = ReadUInt64();
	Double d; memcpy(&d, &bits, sizeof(d)); return d;
}
String BytecodeReaderStorage::ReadString() {
	UInt32 len = ReadUInt32();
	if (!Need((Int64)len)) return "";
	std::string buf;
	buf.reserve(len);
	for (Int32 i = 0; i < (Int32)len; i++) buf.push_back((char)_bytes[_pos + i]);
	String result(buf.data(), buf.size());
	_pos += (Int32)len;
	return result;
}
List<FuncDef> BytecodeReaderStorage::ReadFunctions() {
	UInt32 count = ReadUInt32();
	// Each function takes well over 4 bytes; a count too big to fit in what's
	// left of the file is damage, not something to allocate for.
	if (!Need((Int64)count * 4)) return nullptr;
	_functions =  List<FuncDef>::New((Int32)count);
	for (Int32 i = 0; i < (Int32)count; i++) _functions.Add( FuncDef::New());
	for (Int32 i = 0; i < (Int32)count; i++) {
		ReadFunction(_functions[i]);
		if (Failed) return nullptr;
	}
	if (count == 0) Failed = Boolean(true);
	return _functions;
}
void BytecodeReaderStorage::ReadFunction(FuncDef f) {
	f.set_Name(ReadString());
	f.set_Note(ReadString());
	f.set_SourceLoc(ReadString());
	f.set_FileName(ReadString());
	f.set_MaxRegs(ReadUInt16());
	f.set_SelfReg((Int16)ReadUInt16());
	f.set_SuperReg((Int16)ReadUInt16());
	UInt32 codeCount = ReadUInt32();
	if (!Need((Int64)codeCount * 4)) return;
	List<UInt32> code = f.Code();
	for (Int32 i = 0; i < (Int32)codeCount; i++) code.Add(ReadUInt32());
	ReadValues(f.Constants());
	ReadValues(f.ParamNames());
	ReadValues(f.ParamDefaults());
	List<Value> globalNames = f.GlobalNames();
	List<Int32> globalSlots = f.GlobalSlots();
	ReadValues(globalNames);
	for (Int32 i = 0; i < globalNames.Count(); i++) globalSlots.Add(-1);
	UInt32 lineCount = ReadUInt32();
	if (!Need((Int64)lineCount * 8)) return;
	for (Int32 i = 0; i < (Int32)lineCount; i++) {
		Int32 pc = ReadInt32();
		Int32 line = ReadInt32();
		f.AddLineTableEntry(pc, line);
	}
}
void BytecodeReaderStorage::ReadValues(List<Value> values) {
	UInt32 count = ReadUInt32();
	if (!Need((Int64)count)) return;   // at least a tag byte each
	for (Int32 i = 0; i < (Int32)count; i++) {
		values.Add(ReadValue());
		if (Failed) return;
	}
}
Value BytecodeReaderStorage::ReadValue() {
	Byte tag = ReadByte();
	if (Failed) return Value::Null;
	if (tag == BytecodeFile::TAG_NULL) return Value::Null;
	if (tag == BytecodeFile::TAG_NUMBER) return Value(ReadDouble());
	if (tag == BytecodeFile::TAG_STRING) return Value::make_string(ReadString());
	if (tag == BytecodeFile::TAG_LIST) {
		Boolean frozen = (ReadByte() != 0);
		UInt32 count = ReadUInt32();
		if (!Need((Int64)count)) return Value::Null;
		Value list = Value::make_list((Int32)count);
		for (Int32 i = 0; i < (Int32)count; i++) {
			list.Push(ReadValue());
			if (Failed) return Value::Null;
		}
		if (frozen) list.Freeze();
		return list;
	}
	if (tag == BytecodeFile::TAG_MAP) {
		Boolean frozen = (ReadByte() != 0);
		UInt32 count = ReadUInt32();
		if (!Need((Int64)count * 2)) return Value::Null;
		Value map = Value::make_map((Int32)count);
		for (Int32 i = 0; i < (Int32)count; i++) {
			Value key = ReadValue();
			Value val = ReadValue();
			if (Failed) return Value::Null;
			map.MapSet(key, val);
		}
		if (frozen) map.Freeze();
		return map;
	}
	if (tag == BytecodeFile::TAG_FUNCREF) {
		UInt32 index = ReadUInt32();
		if (Failed || index >= (UInt32)_functions.Count()) {
			Failed = Boolean(true);
			return Value::Null;
		}
		return Value::make_funcref(_functions[(Int32)index], Value::Null);
	}
	Failed = Boolean(true);
	return Value::Null;
}

} // end of namespace MiniScript
