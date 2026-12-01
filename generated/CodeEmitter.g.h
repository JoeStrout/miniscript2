// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CodeEmitter.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// CodeEmitter.cs - Base class and implementations for emitting bytecode or assembly
// Provides an abstraction layer for code generation output.

#include "Bytecode.g.h"
#include "value.h"
#include "FuncDef.g.h"

namespace MiniScript {

// DECLARATIONS

// Tracks a pending label reference that needs patching
struct LabelReference {
	public: Int32 CodeIndex; // index in _code where the instruction is
	public: Int32 LabelId; // label being referenced
	public: Opcode Op; // opcode (for re-encoding)
	public: Int32 A; // A operand (for re-encoding)
	public: Boolean IsABC; // true for 24-bit offset (JUMP), false for 16-bit (BRFALSE/BRTRUE)
}; // end of struct LabelReference

// Abstract base class for emitting code (bytecode or assembly text)
struct CodeEmitterBase {
	friend class CodeEmitterBaseStorage;
	protected: std::shared_ptr<CodeEmitterBaseStorage> storage;
  public:
	CodeEmitterBase(std::shared_ptr<CodeEmitterBaseStorage> stor) : storage(stor) {}
	CodeEmitterBase() : storage(nullptr) {}
	CodeEmitterBase(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const CodeEmitterBase& inst) { return inst.storage == nullptr; }
	private: CodeEmitterBaseStorage* get() const;
	template<typename WrapperType, typename StorageType>
	friend WrapperType As(CodeEmitterBase inst) {
		auto stor = std::dynamic_pointer_cast<StorageType>(inst.storage);
		if (stor == nullptr) return WrapperType(nullptr);
		return WrapperType(stor); 
	}

	public: FuncDef& PendingFunc() const;
	public: void set_PendingFunc(FuncDef _v) const;
	public: Int32 CurrentLine() const;
	public: void set_CurrentLine(Int32 _v) const;
	public: void Emit(Opcode op, String comment) const; // INS: opcode only
	public: void EmitA(Opcode op, Int32 a, String comment) const; // INS_A: 8-bit A field
	public: void EmitAB(Opcode op, Int32 a, Int32 bc, String comment) const; // INS_AB: 8-bit A + 16-bit BC
	public: void EmitBC(Opcode op, Int32 ab, Int32 c, String comment) const; // INS_BC: 16-bit AB + 8-bit C
	public: void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment) const; // INS_ABC: 8-bit A + 8-bit B + 8-bit C
	// The function definition being built

	// Source line number to associate with the next emitted instruction.
	// Set this before each statement's code generation.

	// Emit instructions with varying operand patterns
	// Method names match BytecodeUtil.INS_* patterns

	// Add a constant to the constant pool, return its index
	public: inline Int32 AddConstant(Value value) const;

	// Add a name to the global-reference table, return its index.  This is the
	// globals counterpart of AddConstant: the BC operand of GLOADC/GLOADV/GSTORE
	// indexes this table, not the constant pool.
	public: inline Int32 AddGlobalRef(Value name) const;
	public: Int32 CreateLabel() const;
	public: void PlaceLabel(Int32 labelId) const;
	public: void EmitJump(Opcode op, Int32 labelId, String comment) const;
	public: void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment) const;

	// Label management for jumps

	// Track register usage
	public: inline void ReserveRegister(Int32 registerNumber) const;

	// Finalize: set name, do any patching, return the PendingFunc
	public: inline virtual FuncDef Finalize(String name) const;
}; // end of struct CodeEmitterBase

template<typename WrapperType, typename StorageType> WrapperType As(CodeEmitterBase inst);

class CodeEmitterBaseStorage : public std::enable_shared_from_this<CodeEmitterBaseStorage> {
	friend struct CodeEmitterBase;
	public: virtual ~CodeEmitterBaseStorage() {}
	public: FuncDef PendingFunc;
	public: Int32 CurrentLine = 0;
	public: virtual void Emit(Opcode op, String comment) = 0; // INS: opcode only
	public: virtual void EmitA(Opcode op, Int32 a, String comment) = 0; // INS_A: 8-bit A field
	public: virtual void EmitAB(Opcode op, Int32 a, Int32 bc, String comment) = 0; // INS_AB: 8-bit A + 16-bit BC
	public: virtual void EmitBC(Opcode op, Int32 ab, Int32 c, String comment) = 0; // INS_BC: 16-bit AB + 8-bit C
	public: virtual void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment) = 0; // INS_ABC: 8-bit A + 8-bit B + 8-bit C
	// The function definition being built

	// Source line number to associate with the next emitted instruction.
	// Set this before each statement's code generation.

	// Emit instructions with varying operand patterns
	// Method names match BytecodeUtil.INS_* patterns

	// Add a constant to the constant pool, return its index
	public: Int32 AddConstant(Value value);

	// Add a name to the global-reference table, return its index.  This is the
	// globals counterpart of AddConstant: the BC operand of GLOADC/GLOADV/GSTORE
	// indexes this table, not the constant pool.
	public: Int32 AddGlobalRef(Value name);
	public: virtual Int32 CreateLabel() = 0;
	public: virtual void PlaceLabel(Int32 labelId) = 0;
	public: virtual void EmitJump(Opcode op, Int32 labelId, String comment) = 0;
	public: virtual void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment) = 0;

	// Label management for jumps

	// Track register usage
	public: void ReserveRegister(Int32 registerNumber);

	// Finalize: set name, do any patching, return the PendingFunc
	public: virtual FuncDef Finalize(String name);
}; // end of class CodeEmitterBaseStorage

class BytecodeEmitterStorage : public CodeEmitterBaseStorage {
	friend struct BytecodeEmitter;
	private: Dictionary<Int32, Int32> _labelAddresses; // labelId -> code address
	private: List<LabelReference> _labelRefs; // pending label references
	private: Int32 _nextLabelId;

	public: BytecodeEmitterStorage();

	public: void Emit(Opcode op, String comment);

	public: void EmitA(Opcode op, Int32 a, String comment);

	public: void EmitAB(Opcode op, Int32 a, Int32 bc, String comment);

	public: void EmitBC(Opcode op, Int32 ab, Int32 c, String comment);

	public: void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment);

	public: Int32 CreateLabel();

	public: void PlaceLabel(Int32 labelId);

	public: void EmitJump(Opcode op, Int32 labelId, String comment);

	public: void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment);

	public: FuncDef Finalize(String name);
}; // end of class BytecodeEmitterStorage

class AssemblyEmitterStorage : public CodeEmitterBaseStorage {
	friend struct AssemblyEmitter;
	private: List<String> _lines;
	private: Dictionary<Int32, String> _labelNames;
	private: Int32 _nextLabelId;

	public: AssemblyEmitterStorage();

	public: void Emit(Opcode op, String comment);

	public: void EmitA(Opcode op, Int32 a, String comment);

	public: void EmitAB(Opcode op, Int32 a, Int32 bc, String comment);

	public: void EmitBC(Opcode op, Int32 ab, Int32 c, String comment);

	public: void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment);

	public: Int32 CreateLabel();

	public: void PlaceLabel(Int32 labelId);

	public: void EmitJump(Opcode op, Int32 labelId, String comment);

	public: void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment);

	// Get the generated assembly text
	public: List<String> GetLines();

	// Get the assembly as a single string
	public: String GetAssembly();
}; // end of class AssemblyEmitterStorage

// Emits directly to bytecode (production use)
struct BytecodeEmitter : public CodeEmitterBase {
	friend class BytecodeEmitterStorage;
	BytecodeEmitter(std::shared_ptr<BytecodeEmitterStorage> stor);
	BytecodeEmitter() : CodeEmitterBase() {}
	BytecodeEmitter(std::nullptr_t) : CodeEmitterBase(nullptr) {}
	private: BytecodeEmitterStorage* get() const;

	private: Dictionary<Int32, Int32>& _labelAddresses() const; // labelId -> code address
	private: void set__labelAddresses(Dictionary<Int32, Int32> _v) const; // labelId -> code address
	private: List<LabelReference>& _labelRefs() const; // pending label references
	private: void set__labelRefs(List<LabelReference> _v) const; // pending label references
	private: Int32 _nextLabelId() const;
	private: void set__nextLabelId(Int32 _v) const;

	public: static BytecodeEmitter New() {
		return BytecodeEmitter(std::make_shared<BytecodeEmitterStorage>());
	}

	public: void Emit(Opcode op, String comment) const { return get()->Emit(op, comment); }

	public: void EmitA(Opcode op, Int32 a, String comment) const { return get()->EmitA(op, a, comment); }

	public: void EmitAB(Opcode op, Int32 a, Int32 bc, String comment) const { return get()->EmitAB(op, a, bc, comment); }

	public: void EmitBC(Opcode op, Int32 ab, Int32 c, String comment) const { return get()->EmitBC(op, ab, c, comment); }

	public: void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment) const { return get()->EmitABC(op, a, b, c, comment); }

	public: Int32 CreateLabel() const { return get()->CreateLabel(); }

	public: void PlaceLabel(Int32 labelId) const { return get()->PlaceLabel(labelId); }

	public: void EmitJump(Opcode op, Int32 labelId, String comment) const { return get()->EmitJump(op, labelId, comment); }

	public: void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment) const { return get()->EmitBranch(op, reg, labelId, comment); }

	public: FuncDef Finalize(String name) const { return get()->Finalize(name); }
}; // end of struct BytecodeEmitter

// Emits assembly text (for debugging and testing)
struct AssemblyEmitter : public CodeEmitterBase {
	friend class AssemblyEmitterStorage;
	AssemblyEmitter(std::shared_ptr<AssemblyEmitterStorage> stor);
	AssemblyEmitter() : CodeEmitterBase() {}
	AssemblyEmitter(std::nullptr_t) : CodeEmitterBase(nullptr) {}
	private: AssemblyEmitterStorage* get() const;

	private: List<String>& _lines() const;
	private: void set__lines(List<String> _v) const;
	private: Dictionary<Int32, String>& _labelNames() const;
	private: void set__labelNames(Dictionary<Int32, String> _v) const;
	private: Int32 _nextLabelId() const;
	private: void set__nextLabelId(Int32 _v) const;

	public: static AssemblyEmitter New() {
		return AssemblyEmitter(std::make_shared<AssemblyEmitterStorage>());
	}

	public: void Emit(Opcode op, String comment) const { return get()->Emit(op, comment); }

	public: void EmitA(Opcode op, Int32 a, String comment) const { return get()->EmitA(op, a, comment); }

	public: void EmitAB(Opcode op, Int32 a, Int32 bc, String comment) const { return get()->EmitAB(op, a, bc, comment); }

	public: void EmitBC(Opcode op, Int32 ab, Int32 c, String comment) const { return get()->EmitBC(op, ab, c, comment); }

	public: void EmitABC(Opcode op, Int32 a, Int32 b, Int32 c, String comment) const { return get()->EmitABC(op, a, b, c, comment); }

	public: Int32 CreateLabel() const { return get()->CreateLabel(); }

	public: void PlaceLabel(Int32 labelId) const { return get()->PlaceLabel(labelId); }

	public: void EmitJump(Opcode op, Int32 labelId, String comment) const { return get()->EmitJump(op, labelId, comment); }

	public: void EmitBranch(Opcode op, Int32 reg, Int32 labelId, String comment) const { return get()->EmitBranch(op, reg, labelId, comment); }

	// Get the generated assembly text
	public: inline List<String> GetLines() const;

	// Get the assembly as a single string
	public: inline String GetAssembly() const;
}; // end of struct AssemblyEmitter

// INLINE METHODS

inline CodeEmitterBaseStorage* CodeEmitterBase::get() const { return static_cast<CodeEmitterBaseStorage*>(storage.get()); }
inline FuncDef& CodeEmitterBase::PendingFunc() const { return get()->PendingFunc; }
inline void CodeEmitterBase::set_PendingFunc(FuncDef _v) const { get()->PendingFunc = _v; }
inline Int32 CodeEmitterBase::CurrentLine() const { return get()->CurrentLine; }
inline void CodeEmitterBase::set_CurrentLine(Int32 _v) const { get()->CurrentLine = _v; }
inline void CodeEmitterBase::Emit(Opcode op,String comment) const { return get()->Emit(op, comment); } // INS: opcode only
inline void CodeEmitterBase::EmitA(Opcode op,Int32 a,String comment) const { return get()->EmitA(op, a, comment); } // INS_A: 8-bit A field
inline void CodeEmitterBase::EmitAB(Opcode op,Int32 a,Int32 bc,String comment) const { return get()->EmitAB(op, a, bc, comment); } // INS_AB: 8-bit A + 16-bit BC
inline void CodeEmitterBase::EmitBC(Opcode op,Int32 ab,Int32 c,String comment) const { return get()->EmitBC(op, ab, c, comment); } // INS_BC: 16-bit AB + 8-bit C
inline void CodeEmitterBase::EmitABC(Opcode op,Int32 a,Int32 b,Int32 c,String comment) const { return get()->EmitABC(op, a, b, c, comment); } // INS_ABC: 8-bit A + 8-bit B + 8-bit C
inline Int32 CodeEmitterBase::AddConstant(Value value) const { return get()->AddConstant(value); }
inline Int32 CodeEmitterBase::AddGlobalRef(Value name) const { return get()->AddGlobalRef(name); }
inline Int32 CodeEmitterBase::CreateLabel() const { return get()->CreateLabel(); }
inline void CodeEmitterBase::PlaceLabel(Int32 labelId) const { return get()->PlaceLabel(labelId); }
inline void CodeEmitterBase::EmitJump(Opcode op,Int32 labelId,String comment) const { return get()->EmitJump(op, labelId, comment); }
inline void CodeEmitterBase::EmitBranch(Opcode op,Int32 reg,Int32 labelId,String comment) const { return get()->EmitBranch(op, reg, labelId, comment); }
inline void CodeEmitterBase::ReserveRegister(Int32 registerNumber) const { return get()->ReserveRegister(registerNumber); }
inline FuncDef CodeEmitterBase::Finalize(String name) const { return get()->Finalize(name); }

inline BytecodeEmitter::BytecodeEmitter(std::shared_ptr<BytecodeEmitterStorage> stor) : CodeEmitterBase(stor) {}
inline BytecodeEmitterStorage* BytecodeEmitter::get() const { return static_cast<BytecodeEmitterStorage*>(storage.get()); }
inline Dictionary<Int32, Int32>& BytecodeEmitter::_labelAddresses() const { return get()->_labelAddresses; } // labelId -> code address
inline void BytecodeEmitter::set__labelAddresses(Dictionary<Int32, Int32> _v) const { get()->_labelAddresses = _v; } // labelId -> code address
inline List<LabelReference>& BytecodeEmitter::_labelRefs() const { return get()->_labelRefs; } // pending label references
inline void BytecodeEmitter::set__labelRefs(List<LabelReference> _v) const { get()->_labelRefs = _v; } // pending label references
inline Int32 BytecodeEmitter::_nextLabelId() const { return get()->_nextLabelId; }
inline void BytecodeEmitter::set__nextLabelId(Int32 _v) const { get()->_nextLabelId = _v; }

inline AssemblyEmitter::AssemblyEmitter(std::shared_ptr<AssemblyEmitterStorage> stor) : CodeEmitterBase(stor) {}
inline AssemblyEmitterStorage* AssemblyEmitter::get() const { return static_cast<AssemblyEmitterStorage*>(storage.get()); }
inline List<String>& AssemblyEmitter::_lines() const { return get()->_lines; }
inline void AssemblyEmitter::set__lines(List<String> _v) const { get()->_lines = _v; }
inline Dictionary<Int32, String>& AssemblyEmitter::_labelNames() const { return get()->_labelNames; }
inline void AssemblyEmitter::set__labelNames(Dictionary<Int32, String> _v) const { get()->_labelNames = _v; }
inline Int32 AssemblyEmitter::_nextLabelId() const { return get()->_nextLabelId; }
inline void AssemblyEmitter::set__nextLabelId(Int32 _v) const { get()->_nextLabelId = _v; }
inline List<String> AssemblyEmitter::GetLines() const { return get()->GetLines(); }
inline String AssemblyEmitter::GetAssembly() const { return get()->GetAssembly(); }

} // end of namespace MiniScript
