// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Assembler.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
#include "value.h"
#include "value_string.h"
#include "Bytecode.g.h"
#include "FuncDef.g.h"

namespace MiniScript {

// DECLARATIONS

class AssemblerStorage : public std::enable_shared_from_this<AssemblerStorage> {
	friend struct Assembler;

	public: AssemblerStorage();
	public: List<FuncDef> Functions = List<FuncDef>::New(); // all functions
	public: FuncDef Current = FuncDef::New(); // function we are currently building
	private: List<String> _labelNames = List<String>::New(); // label names within current function
	private: List<Int32> _labelAddresses = List<Int32>::New(); // corresponding instruction addresses within current function
	public: Boolean HasError;
	public: String ErrorMessage;
	public: Int32 CurrentLineNumber;
	public: String CurrentLine;

	// Multiple functions support

	// Error handling state

	// Helper to find a function by name (returns -1 if not found)
	public: Int32 FindFunctionIndex(String name);

	// Helper to find a function by name.
	// C#: returns null if not found; C++: returns an empty FuncDef.
	public: FuncDef FindFunction(String name);

	// Helper to check if a function exists
	public: Boolean HasFunction(String name);

	public: static List<String> GetTokens(String line);
	
	private: void SetCurrentLine(Int32 lineNumber, String line);
	
	public: void ClearError();
	
	private: void Error(String errMsg);
	
	// Assemble a single source line, add to our current function,
	// and also return its value (mainly for unit testing).
	public: UInt32 AddLine(String line);
	
	public: UInt32 AddLine(String line, Int32 lineNumber);
	
	// Resolve a branch target (label name or numeric literal) into a relative
	// offset, and range-check it against [minVal, maxVal].
	private: Int32 ResolveBranchOffset(String target, Int32 minVal, Int32 maxVal, String rangeName);

	// Map mnemonic to opcode for simple rA_rB_rC arithmetic/logic ops.
	private: static Opcode ArithmeticOpcode(String mnemonic);

	// Helper to parse register like "r5" -> 5
	private: Byte ParseRegister(String reg);

	// Core integer parser: parses digits, checks against [minVal, maxVal].
	private: Int64 ParseIntRange(String num, Int64 minVal, Int64 maxVal, String rangeName);

	private: Byte ParseByte(String num);

	// An 8-bit operand the VM reads back as signed (the iC field of the
	// comparison opcodes).  Accepts -128..127 and stores the two's-complement
	// byte, so a negative immediate survives the round trip.
	private: Byte ParseSByte(String num);

	private: Int16 ParseInt16(String num);

	private: Int32 ParseInt24(String num);

	private: Int32 ParseInt32(String num);

	// Helper to determine if a token is a label (ends with colon)
	private: static Boolean IsLabel(String token);

	// Helper to determine if a token is a function label (starts with @ and ends with colon)
	private: static Boolean IsFunctionLabel(String token);
	
	// Extract just the label part, e.g. "someLabel:" --> "someLabel"
	private: static String ParseLabel(String token);

	// Add a new empty function to our function list.
	// Return true on success, false if failed (because function already exists).
	private: bool AddFunction(String functionName);

	// Helper to find the address of a label
	private: Int32 FindLabelAddress(String labelName);

	// Helper to add a constant to the constants table and return its index
	private: Int32 AddConstant(Value value);

	// Helper to check if a token is a string literal (surrounded by quotes)
	private: static Boolean IsStringLiteral(String token);

	// Helper to check if a token needs to be stored as a constant
	// (string literals, floating point numbers, or integers too large for Int16)
	private: static Boolean NeedsConstant(String token);

	// Helper to create a Value from a token
	private: Value ParseAsConstant(String token);

	// Helper to parse a double from a string (basic implementation)
	private: Double ParseDouble(String str);

	// Multi-function assembly with support for @function: labels
	public: void Assemble(List<String> sourceLines);

	// Assemble a single function from sourceLines, starting at startLine,
	// and proceeding until we hit another function label or run out of lines.
	// Return the line number after this function ends.
	private: Int32 AssembleFunction(List<String> sourceLines, Int32 startLine);

}; // end of class AssemblerStorage

struct Assembler {
	friend class AssemblerStorage;
	protected: std::shared_ptr<AssemblerStorage> storage;
  public:
	Assembler(std::shared_ptr<AssemblerStorage> stor) : storage(stor) {}
	Assembler() : storage(nullptr) {}
	Assembler(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const Assembler& inst) { return inst.storage == nullptr; }
	private: AssemblerStorage* get() const;

	public: static Assembler New() {
		return Assembler(std::make_shared<AssemblerStorage>());
	}
	public: List<FuncDef>& Functions() const; // all functions
	public: void set_Functions(List<FuncDef> _v) const; // all functions
	public: FuncDef& Current() const; // function we are currently building
	public: void set_Current(FuncDef _v) const; // function we are currently building
	private: List<String>& _labelNames() const; // label names within current function
	private: void set__labelNames(List<String> _v) const; // label names within current function
	private: List<Int32>& _labelAddresses() const; // corresponding instruction addresses within current function
	private: void set__labelAddresses(List<Int32> _v) const; // corresponding instruction addresses within current function
	public: Boolean HasError() const;
	public: void set_HasError(Boolean _v) const;
	public: String& ErrorMessage() const;
	public: void set_ErrorMessage(String _v) const;
	public: Int32 CurrentLineNumber() const;
	public: void set_CurrentLineNumber(Int32 _v) const;
	public: String& CurrentLine() const;
	public: void set_CurrentLine(String _v) const;

	// Multiple functions support

	// Error handling state

	// Helper to find a function by name (returns -1 if not found)
	public: inline Int32 FindFunctionIndex(String name) const;

	// Helper to find a function by name.
	// C#: returns null if not found; C++: returns an empty FuncDef.
	public: inline FuncDef FindFunction(String name) const;

	// Helper to check if a function exists
	public: inline Boolean HasFunction(String name) const;

	public: static List<String> GetTokens(String line) { return AssemblerStorage::GetTokens(line); }
	
	private: inline void SetCurrentLine(Int32 lineNumber, String line) const;
	
	public: inline void ClearError() const;
	
	private: inline void Error(String errMsg) const;
	
	// Assemble a single source line, add to our current function,
	// and also return its value (mainly for unit testing).
	public: inline UInt32 AddLine(String line) const;
	
	public: inline UInt32 AddLine(String line, Int32 lineNumber) const;
	
	// Resolve a branch target (label name or numeric literal) into a relative
	// offset, and range-check it against [minVal, maxVal].
	private: inline Int32 ResolveBranchOffset(String target, Int32 minVal, Int32 maxVal, String rangeName) const;

	// Map mnemonic to opcode for simple rA_rB_rC arithmetic/logic ops.
	private: static Opcode ArithmeticOpcode(String mnemonic) { return AssemblerStorage::ArithmeticOpcode(mnemonic); }

	// Helper to parse register like "r5" -> 5
	private: inline Byte ParseRegister(String reg) const;

	// Core integer parser: parses digits, checks against [minVal, maxVal].
	private: inline Int64 ParseIntRange(String num, Int64 minVal, Int64 maxVal, String rangeName) const;

	private: inline Byte ParseByte(String num) const;

	// An 8-bit operand the VM reads back as signed (the iC field of the
	// comparison opcodes).  Accepts -128..127 and stores the two's-complement
	// byte, so a negative immediate survives the round trip.
	private: inline Byte ParseSByte(String num) const;

	private: inline Int16 ParseInt16(String num) const;

	private: inline Int32 ParseInt24(String num) const;

	private: inline Int32 ParseInt32(String num) const;

	// Helper to determine if a token is a label (ends with colon)
	private: static Boolean IsLabel(String token) { return AssemblerStorage::IsLabel(token); }

	// Helper to determine if a token is a function label (starts with @ and ends with colon)
	private: static Boolean IsFunctionLabel(String token) { return AssemblerStorage::IsFunctionLabel(token); }
	
	// Extract just the label part, e.g. "someLabel:" --> "someLabel"
	private: static String ParseLabel(String token) { return AssemblerStorage::ParseLabel(token); }

	// Add a new empty function to our function list.
	// Return true on success, false if failed (because function already exists).
	private: inline bool AddFunction(String functionName) const;

	// Helper to find the address of a label
	private: inline Int32 FindLabelAddress(String labelName) const;

	// Helper to add a constant to the constants table and return its index
	private: inline Int32 AddConstant(Value value) const;

	// Helper to check if a token is a string literal (surrounded by quotes)
	private: static Boolean IsStringLiteral(String token) { return AssemblerStorage::IsStringLiteral(token); }

	// Helper to check if a token needs to be stored as a constant
	// (string literals, floating point numbers, or integers too large for Int16)
	private: static Boolean NeedsConstant(String token) { return AssemblerStorage::NeedsConstant(token); }

	// Helper to create a Value from a token
	private: inline Value ParseAsConstant(String token) const;

	// Helper to parse a double from a string (basic implementation)
	private: inline Double ParseDouble(String str) const;

	// Multi-function assembly with support for @function: labels
	public: inline void Assemble(List<String> sourceLines) const;

	// Assemble a single function from sourceLines, starting at startLine,
	// and proceeding until we hit another function label or run out of lines.
	// Return the line number after this function ends.
	private: inline Int32 AssembleFunction(List<String> sourceLines, Int32 startLine) const;
}; // end of struct Assembler

// INLINE METHODS

inline AssemblerStorage* Assembler::get() const { return static_cast<AssemblerStorage*>(storage.get()); }
inline List<FuncDef>& Assembler::Functions() const { return get()->Functions; } // all functions
inline void Assembler::set_Functions(List<FuncDef> _v) const { get()->Functions = _v; } // all functions
inline FuncDef& Assembler::Current() const { return get()->Current; } // function we are currently building
inline void Assembler::set_Current(FuncDef _v) const { get()->Current = _v; } // function we are currently building
inline List<String>& Assembler::_labelNames() const { return get()->_labelNames; } // label names within current function
inline void Assembler::set__labelNames(List<String> _v) const { get()->_labelNames = _v; } // label names within current function
inline List<Int32>& Assembler::_labelAddresses() const { return get()->_labelAddresses; } // corresponding instruction addresses within current function
inline void Assembler::set__labelAddresses(List<Int32> _v) const { get()->_labelAddresses = _v; } // corresponding instruction addresses within current function
inline Boolean Assembler::HasError() const { return get()->HasError; }
inline void Assembler::set_HasError(Boolean _v) const { get()->HasError = _v; }
inline String& Assembler::ErrorMessage() const { return get()->ErrorMessage; }
inline void Assembler::set_ErrorMessage(String _v) const { get()->ErrorMessage = _v; }
inline Int32 Assembler::CurrentLineNumber() const { return get()->CurrentLineNumber; }
inline void Assembler::set_CurrentLineNumber(Int32 _v) const { get()->CurrentLineNumber = _v; }
inline String& Assembler::CurrentLine() const { return get()->CurrentLine; }
inline void Assembler::set_CurrentLine(String _v) const { get()->CurrentLine = _v; }
inline Int32 Assembler::FindFunctionIndex(String name) const { return get()->FindFunctionIndex(name); }
inline FuncDef Assembler::FindFunction(String name) const { return get()->FindFunction(name); }
inline Boolean Assembler::HasFunction(String name) const { return get()->HasFunction(name); }
inline void Assembler::SetCurrentLine(Int32 lineNumber,String line) const { return get()->SetCurrentLine(lineNumber, line); }
inline void Assembler::ClearError() const { return get()->ClearError(); }
inline void Assembler::Error(String errMsg) const { return get()->Error(errMsg); }
inline UInt32 Assembler::AddLine(String line) const { return get()->AddLine(line); }
inline UInt32 Assembler::AddLine(String line,Int32 lineNumber) const { return get()->AddLine(line, lineNumber); }
inline Int32 Assembler::ResolveBranchOffset(String target,Int32 minVal,Int32 maxVal,String rangeName) const { return get()->ResolveBranchOffset(target, minVal, maxVal, rangeName); }
inline Byte Assembler::ParseRegister(String reg) const { return get()->ParseRegister(reg); }
inline Int64 Assembler::ParseIntRange(String num,Int64 minVal,Int64 maxVal,String rangeName) const { return get()->ParseIntRange(num, minVal, maxVal, rangeName); }
inline Byte Assembler::ParseByte(String num) const { return get()->ParseByte(num); }
inline Byte Assembler::ParseSByte(String num) const { return get()->ParseSByte(num); }
inline Int16 Assembler::ParseInt16(String num) const { return get()->ParseInt16(num); }
inline Int32 Assembler::ParseInt24(String num) const { return get()->ParseInt24(num); }
inline Int32 Assembler::ParseInt32(String num) const { return get()->ParseInt32(num); }
inline bool Assembler::AddFunction(String functionName) const { return get()->AddFunction(functionName); }
inline Int32 Assembler::FindLabelAddress(String labelName) const { return get()->FindLabelAddress(labelName); }
inline Int32 Assembler::AddConstant(Value value) const { return get()->AddConstant(value); }
inline Value Assembler::ParseAsConstant(String token) const { return get()->ParseAsConstant(token); }
inline Double Assembler::ParseDouble(String str) const { return get()->ParseDouble(str); }
inline void Assembler::Assemble(List<String> sourceLines) const { return get()->Assemble(sourceLines); }
inline Int32 Assembler::AssembleFunction(List<String> sourceLines,Int32 startLine) const { return get()->AssembleFunction(sourceLines, startLine); }

} // end of namespace MiniScript
