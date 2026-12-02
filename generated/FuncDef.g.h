// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: FuncDef.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
#include "value.h"
#include <functional>

namespace MiniScript {
struct Context;  // forward declaration; defined in VM.g.h
struct IntrinsicResult;  // forward declaration
typedef std::function<IntrinsicResult(Context, IntrinsicResult)> NativeCallbackDelegate;
inline bool IsNull(const NativeCallbackDelegate& f) { return f == nullptr; }

// DECLARATIONS

class FuncDefStorage : public std::enable_shared_from_this<FuncDefStorage> {
	friend struct FuncDef;
	public: String Name = "";
	public: List<UInt32> Code = List<UInt32>::New();
	public: List<Value> Constants = List<Value>::New();
	public: UInt16 MaxRegs = 0; // how many registers to reserve for this function
	public: List<Value> ParamNames = List<Value>::New(); // parameter names (as Value strings)
	public: List<Value> ParamDefaults = List<Value>::New(); // default values for parameters
	public: Int16 SelfReg = -1; // register for 'self' (-1 if not used)
	public: Int16 SuperReg = -1; // register for 'super' (-1 if not used)
	public: String Note = "";
	public: String SourceLoc = "";
	public: String FileName = "";
	public: List<Value> GlobalNames = List<Value>::New();
	public: List<Int32> GlobalSlots = List<Int32>::New();
	public: Int64 GlobalCacheId = 0;

	// ── Global-reference table ────────────────────────────────────────────────
	// The names this function reaches as globals, in the order the BC operand of
	// GLOADC/GLOADV/GSTORE indexes them.  GlobalNames is filled at compile time
	// and never changes; GlobalSlots is its resolution into slots of some
	// particular Globals table, and is valid only while GlobalCacheId equals that
	// table's Id.  See notes/GLOBALS.md section 4.3 for why the cache is guarded
	// rather than baked in: the same FuncDef may be called against a different
	// namespace than the one it was compiled alongside, which is what makes
	// cross-interpreter seeding work.
	// Id 0 is never issued (Globals pre-increments), so 0 means "never resolved".

	// Intern a name into the global-reference table, returning its index.  Used
	// by the code generator and the assembler while building this function.
	public: Int32 AddGlobalRef(Value name);
	private: List<Int32> _lineRLEPC = List<Int32>::New();
	private: List<Int32> _lineRLELine = List<Int32>::New();

	// RLE line-number table: _lineRLEPC[i] is the first bytecode PC whose source
	// line is _lineRLELine[i].  The run continues until the next entry.
	// Use AddInstruction (not Code.Add) when building bytecode so that this
	// table is kept in sync.

	// Append one bytecode instruction together with its source line number.
	// Call this instead of Code.Add so the RLE line table is maintained.
	public: void AddInstruction(UInt32 instruction, Int32 lineNumber);

	// Direct access to the RLE line table, for saving and loading compiled code
	// (see BytecodeFile).  Entry i says that line LineTableLine(i) starts at
	// instruction LineTablePC(i).  Build code with AddInstruction instead.
	public: Int32 LineTableCount();
	public: Int32 LineTablePC(Int32 i);
	public: Int32 LineTableLine(Int32 i);
	public: void AddLineTableEntry(Int32 pc, Int32 lineNumber);

	// Return the source line number for the instruction at the given PC index.
	// Returns 0 if no line information is available.
	public: Int32 GetLineNumber(Int32 pc);
	public: NativeCallbackDelegate NativeCallback = nullptr;
	public: UInt32 AcceptsErrorMask = 0;
	public: Boolean AffectsState = Boolean(false);

	// Native callback for intrinsic functions. When non-null, this FuncDef
	// represents a built-in function: CALL invokes the callback directly
	// instead of executing bytecode.  Parameters are in stack[baseIndex+1..].

	// For native callbacks only: which parameters may receive an error value
	// (bit i set for parameter i), and whether the intrinsic affects state.  An
	// error passed to any other parameter never reaches the callback; the call
	// evaluates to that error instead, or terminates if AffectsState.  See
	// VM.RefusedErrorArg.

	public: FuncDefStorage();

	public: void ReserveRegister(Int32 registerNumber);

	// Returns a string like "functionName(a, b=1, c=0)"
	public: String ToString();

	// Conversion to bool: returns true if function has a name
	public: operator bool() const;
	
}; // end of class FuncDefStorage

// Native callback for intrinsic functions.

// Function definition: code, constants, and how many registers it needs
struct FuncDef {
	friend class FuncDefStorage;
	protected: std::shared_ptr<FuncDefStorage> storage;
  public:
	FuncDef(std::shared_ptr<FuncDefStorage> stor) : storage(stor) {}
	FuncDef() : storage(nullptr) {}
	FuncDef(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const FuncDef& inst) { return inst.storage == nullptr; }
	private: FuncDefStorage* get() const;

	public: String& Name() const;
	public: void set_Name(String _v) const;
	public: List<UInt32>& Code() const;
	public: void set_Code(List<UInt32> _v) const;
	public: List<Value>& Constants() const;
	public: void set_Constants(List<Value> _v) const;
	public: UInt16 MaxRegs() const; // how many registers to reserve for this function
	public: void set_MaxRegs(UInt16 _v) const; // how many registers to reserve for this function
	public: List<Value>& ParamNames() const; // parameter names (as Value strings)
	public: void set_ParamNames(List<Value> _v) const; // parameter names (as Value strings)
	public: List<Value>& ParamDefaults() const; // default values for parameters
	public: void set_ParamDefaults(List<Value> _v) const; // default values for parameters
	public: Int16 SelfReg() const; // register for 'self' (-1 if not used)
	public: void set_SelfReg(Int16 _v) const; // register for 'self' (-1 if not used)
	public: Int16 SuperReg() const; // register for 'super' (-1 if not used)
	public: void set_SuperReg(Int16 _v) const; // register for 'super' (-1 if not used)
	public: String& Note() const;
	public: void set_Note(String _v) const;
	public: String& SourceLoc() const;
	public: void set_SourceLoc(String _v) const;
	public: String& FileName() const;
	public: void set_FileName(String _v) const;
	public: List<Value>& GlobalNames() const;
	public: void set_GlobalNames(List<Value> _v) const;
	public: List<Int32>& GlobalSlots() const;
	public: void set_GlobalSlots(List<Int32> _v) const;
	public: Int64 GlobalCacheId() const;
	public: void set_GlobalCacheId(Int64 _v) const;

	// ── Global-reference table ────────────────────────────────────────────────
	// The names this function reaches as globals, in the order the BC operand of
	// GLOADC/GLOADV/GSTORE indexes them.  GlobalNames is filled at compile time
	// and never changes; GlobalSlots is its resolution into slots of some
	// particular Globals table, and is valid only while GlobalCacheId equals that
	// table's Id.  See notes/GLOBALS.md section 4.3 for why the cache is guarded
	// rather than baked in: the same FuncDef may be called against a different
	// namespace than the one it was compiled alongside, which is what makes
	// cross-interpreter seeding work.
	// Id 0 is never issued (Globals pre-increments), so 0 means "never resolved".

	// Intern a name into the global-reference table, returning its index.  Used
	// by the code generator and the assembler while building this function.
	public: inline Int32 AddGlobalRef(Value name) const;
	private: List<Int32>& _lineRLEPC() const;
	private: void set__lineRLEPC(List<Int32> _v) const;
	private: List<Int32>& _lineRLELine() const;
	private: void set__lineRLELine(List<Int32> _v) const;

	// RLE line-number table: _lineRLEPC[i] is the first bytecode PC whose source
	// line is _lineRLELine[i].  The run continues until the next entry.
	// Use AddInstruction (not Code.Add) when building bytecode so that this
	// table is kept in sync.

	// Append one bytecode instruction together with its source line number.
	// Call this instead of Code.Add so the RLE line table is maintained.
	public: inline void AddInstruction(UInt32 instruction, Int32 lineNumber) const;

	// Direct access to the RLE line table, for saving and loading compiled code
	// (see BytecodeFile).  Entry i says that line LineTableLine(i) starts at
	// instruction LineTablePC(i).  Build code with AddInstruction instead.
	public: inline Int32 LineTableCount() const;
	public: inline Int32 LineTablePC(Int32 i) const;
	public: inline Int32 LineTableLine(Int32 i) const;
	public: inline void AddLineTableEntry(Int32 pc, Int32 lineNumber) const;

	// Return the source line number for the instruction at the given PC index.
	// Returns 0 if no line information is available.
	public: inline Int32 GetLineNumber(Int32 pc) const;
	public: NativeCallbackDelegate& NativeCallback() const;
	public: void set_NativeCallback(NativeCallbackDelegate _v) const;
	public: UInt32 AcceptsErrorMask() const;
	public: void set_AcceptsErrorMask(UInt32 _v) const;
	public: Boolean AffectsState() const;
	public: void set_AffectsState(Boolean _v) const;

	// Native callback for intrinsic functions. When non-null, this FuncDef
	// represents a built-in function: CALL invokes the callback directly
	// instead of executing bytecode.  Parameters are in stack[baseIndex+1..].

	// For native callbacks only: which parameters may receive an error value
	// (bit i set for parameter i), and whether the intrinsic affects state.  An
	// error passed to any other parameter never reaches the callback; the call
	// evaluates to that error instead, or terminates if AffectsState.  See
	// VM.RefusedErrorArg.

	public: static FuncDef New() {
		return FuncDef(std::make_shared<FuncDefStorage>());
	}

	public: inline void ReserveRegister(Int32 registerNumber) const;

	// Returns a string like "functionName(a, b=1, c=0)"
	public: String ToString() const { return get()->ToString(); }

	// Conversion to bool: returns true if function has a name
	public: operator bool() const { return (bool)(*get()); }
	public: FuncDefStorage* get_storage() const { return storage.get(); }
}; // end of struct FuncDef

// INLINE METHODS

inline FuncDefStorage* FuncDef::get() const { return static_cast<FuncDefStorage*>(storage.get()); }
inline String& FuncDef::Name() const { return get()->Name; }
inline void FuncDef::set_Name(String _v) const { get()->Name = _v; }
inline List<UInt32>& FuncDef::Code() const { return get()->Code; }
inline void FuncDef::set_Code(List<UInt32> _v) const { get()->Code = _v; }
inline List<Value>& FuncDef::Constants() const { return get()->Constants; }
inline void FuncDef::set_Constants(List<Value> _v) const { get()->Constants = _v; }
inline UInt16 FuncDef::MaxRegs() const { return get()->MaxRegs; } // how many registers to reserve for this function
inline void FuncDef::set_MaxRegs(UInt16 _v) const { get()->MaxRegs = _v; } // how many registers to reserve for this function
inline List<Value>& FuncDef::ParamNames() const { return get()->ParamNames; } // parameter names (as Value strings)
inline void FuncDef::set_ParamNames(List<Value> _v) const { get()->ParamNames = _v; } // parameter names (as Value strings)
inline List<Value>& FuncDef::ParamDefaults() const { return get()->ParamDefaults; } // default values for parameters
inline void FuncDef::set_ParamDefaults(List<Value> _v) const { get()->ParamDefaults = _v; } // default values for parameters
inline Int16 FuncDef::SelfReg() const { return get()->SelfReg; } // register for 'self' (-1 if not used)
inline void FuncDef::set_SelfReg(Int16 _v) const { get()->SelfReg = _v; } // register for 'self' (-1 if not used)
inline Int16 FuncDef::SuperReg() const { return get()->SuperReg; } // register for 'super' (-1 if not used)
inline void FuncDef::set_SuperReg(Int16 _v) const { get()->SuperReg = _v; } // register for 'super' (-1 if not used)
inline String& FuncDef::Note() const { return get()->Note; }
inline void FuncDef::set_Note(String _v) const { get()->Note = _v; }
inline String& FuncDef::SourceLoc() const { return get()->SourceLoc; }
inline void FuncDef::set_SourceLoc(String _v) const { get()->SourceLoc = _v; }
inline String& FuncDef::FileName() const { return get()->FileName; }
inline void FuncDef::set_FileName(String _v) const { get()->FileName = _v; }
inline List<Value>& FuncDef::GlobalNames() const { return get()->GlobalNames; }
inline void FuncDef::set_GlobalNames(List<Value> _v) const { get()->GlobalNames = _v; }
inline List<Int32>& FuncDef::GlobalSlots() const { return get()->GlobalSlots; }
inline void FuncDef::set_GlobalSlots(List<Int32> _v) const { get()->GlobalSlots = _v; }
inline Int64 FuncDef::GlobalCacheId() const { return get()->GlobalCacheId; }
inline void FuncDef::set_GlobalCacheId(Int64 _v) const { get()->GlobalCacheId = _v; }
inline Int32 FuncDef::AddGlobalRef(Value name) const { return get()->AddGlobalRef(name); }
inline List<Int32>& FuncDef::_lineRLEPC() const { return get()->_lineRLEPC; }
inline void FuncDef::set__lineRLEPC(List<Int32> _v) const { get()->_lineRLEPC = _v; }
inline List<Int32>& FuncDef::_lineRLELine() const { return get()->_lineRLELine; }
inline void FuncDef::set__lineRLELine(List<Int32> _v) const { get()->_lineRLELine = _v; }
inline void FuncDef::AddInstruction(UInt32 instruction,Int32 lineNumber) const { return get()->AddInstruction(instruction, lineNumber); }
inline Int32 FuncDef::LineTableCount() const { return get()->LineTableCount(); }
inline Int32 FuncDef::LineTablePC(Int32 i) const { return get()->LineTablePC(i); }
inline Int32 FuncDef::LineTableLine(Int32 i) const { return get()->LineTableLine(i); }
inline void FuncDef::AddLineTableEntry(Int32 pc,Int32 lineNumber) const { return get()->AddLineTableEntry(pc, lineNumber); }
inline Int32 FuncDef::GetLineNumber(Int32 pc) const { return get()->GetLineNumber(pc); }
inline NativeCallbackDelegate& FuncDef::NativeCallback() const { return get()->NativeCallback; }
inline void FuncDef::set_NativeCallback(NativeCallbackDelegate _v) const { get()->NativeCallback = _v; }
inline UInt32 FuncDef::AcceptsErrorMask() const { return get()->AcceptsErrorMask; }
inline void FuncDef::set_AcceptsErrorMask(UInt32 _v) const { get()->AcceptsErrorMask = _v; }
inline Boolean FuncDef::AffectsState() const { return get()->AffectsState; }
inline void FuncDef::set_AffectsState(Boolean _v) const { get()->AffectsState = _v; }
inline void FuncDef::ReserveRegister(Int32 registerNumber) const { return get()->ReserveRegister(registerNumber); }
inline FuncDefStorage::operator bool() const {
	return Name != "";
}

} // end of namespace MiniScript
