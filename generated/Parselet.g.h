// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Parselet.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// Parselet.cs - Mini-parsers for the Pratt parser
// Each parselet is responsible for parsing one type of expression construct.

#include "AST.g.h"
#include "Lexer.g.h"
#include "LangConstants.g.h"

namespace MiniScript {

// DECLARATIONS

// IParser interface: defines the methods that parselets need from the parser.
// This breaks the circular dependency between Parser and Parselet.
class IParser {
  public:
	virtual ~IParser() = default;
	virtual Boolean Check(TokenType type) = 0;
	virtual Boolean Match(TokenType type) = 0;
	virtual Token Consume() = 0;
	virtual Token Expect(TokenType type, String errorMessage) = 0;
	virtual ASTNode ParseExpression(Precedence minPrecedence) = 0;
	virtual void ReportError(String message) = 0;
	virtual Boolean CanStartExpression(TokenType type) = 0;
}; // end of interface IParser

// Base class for all parselets
struct Parselet {
	friend class ParseletStorage;
	protected: std::shared_ptr<ParseletStorage> storage;
  public:
	Parselet(std::shared_ptr<ParseletStorage> stor) : storage(stor) {}
	Parselet() : storage(nullptr) {}
	Parselet(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const Parselet& inst) { return inst.storage == nullptr; }
	private: ParseletStorage* get() const;
	template<typename WrapperType, typename StorageType>
	friend WrapperType As(Parselet inst) {
		auto stor = std::dynamic_pointer_cast<StorageType>(inst.storage);
		if (stor == nullptr) return WrapperType(nullptr);
		return WrapperType(stor); 
	}

	public: Precedence Prec() const;
	public: void set_Prec(Precedence _v) const;
}; // end of struct Parselet

template<typename WrapperType, typename StorageType> WrapperType As(Parselet inst);

// PrefixParselet: abstract base for parselets that handle tokens
// starting an expression (numbers, identifiers, unary operators).
struct PrefixParselet : public Parselet {
	friend class PrefixParseletStorage;
	PrefixParselet(std::shared_ptr<PrefixParseletStorage> stor);
	PrefixParselet() : Parselet() {}
	PrefixParselet(std::nullptr_t) : Parselet(nullptr) {}
	private: PrefixParseletStorage* get() const;

	public: ASTNode Parse(IParser& parser, Token token) const;
}; // end of struct PrefixParselet

template<typename WrapperType, typename StorageType> WrapperType As(PrefixParselet inst);

// InfixParselet: abstract base for parselets that handle infix operators.
struct InfixParselet : public Parselet {
	friend class InfixParseletStorage;
	InfixParselet(std::shared_ptr<InfixParseletStorage> stor);
	InfixParselet() : Parselet() {}
	InfixParselet(std::nullptr_t) : Parselet(nullptr) {}
	private: InfixParseletStorage* get() const;

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const;
}; // end of struct InfixParselet

template<typename WrapperType, typename StorageType> WrapperType As(InfixParselet inst);

class ParseletStorage : public std::enable_shared_from_this<ParseletStorage> {
	friend struct Parselet;
	public: virtual ~ParseletStorage() {}
	public: Precedence Prec;
}; // end of class ParseletStorage

class PrefixParseletStorage : public ParseletStorage {
	friend struct PrefixParselet;
	public: virtual ASTNode Parse(IParser& parser, Token token) = 0;
}; // end of class PrefixParseletStorage

class InfixParseletStorage : public ParseletStorage {
	friend struct InfixParselet;
	public: virtual ASTNode Parse(IParser& parser, ASTNode left, Token token) = 0;
}; // end of class InfixParseletStorage

class NumberParseletStorage : public PrefixParseletStorage {
	friend struct NumberParselet;
	public: NumberParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class NumberParseletStorage

class SelfParseletStorage : public PrefixParseletStorage {
	friend struct SelfParselet;
	public: SelfParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class SelfParseletStorage

class SuperParseletStorage : public PrefixParseletStorage {
	friend struct SuperParselet;
	public: SuperParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class SuperParseletStorage

class ScopeParseletStorage : public PrefixParseletStorage {
	friend struct ScopeParselet;
	private: ScopeType _scope;
	public: ScopeParseletStorage(ScopeType scope);
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class ScopeParseletStorage

class ConstantParseletStorage : public PrefixParseletStorage {
	friend struct ConstantParselet;
	public: ConstantParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class ConstantParseletStorage

class StringParseletStorage : public PrefixParseletStorage {
	friend struct StringParselet;
	public: StringParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class StringParseletStorage

class IdentifierParseletStorage : public PrefixParseletStorage {
	friend struct IdentifierParselet;
	public: IdentifierParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class IdentifierParseletStorage

class UnaryOpParseletStorage : public PrefixParseletStorage {
	friend struct UnaryOpParselet;
	private: String _op;

	public: UnaryOpParseletStorage(String op, Precedence prec);

	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class UnaryOpParseletStorage

class AddressOfParseletStorage : public PrefixParseletStorage {
	friend struct AddressOfParselet;
	public: AddressOfParseletStorage();

	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class AddressOfParseletStorage

class GroupParseletStorage : public PrefixParseletStorage {
	friend struct GroupParselet;
	public: GroupParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class GroupParseletStorage

class ListParseletStorage : public PrefixParseletStorage {
	friend struct ListParselet;
	public: ListParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class ListParseletStorage

class MapParseletStorage : public PrefixParseletStorage {
	friend struct MapParselet;
	public: MapParseletStorage() {}
	public: ASTNode Parse(IParser& parser, Token token);
}; // end of class MapParseletStorage

class BinaryOpParseletStorage : public InfixParseletStorage {
	friend struct BinaryOpParselet;
	private: String _op;
	private: Boolean _rightAssoc;

	public: BinaryOpParseletStorage(String op, Precedence prec, Boolean rightAssoc);

	public: BinaryOpParseletStorage(String op, Precedence prec);

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token);
}; // end of class BinaryOpParseletStorage

class ComparisonParseletStorage : public InfixParseletStorage {
	friend struct ComparisonParselet;
	private: String _op;

	public: ComparisonParseletStorage(String op, Precedence prec);

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token);

	private: static Boolean IsComparisonToken(IParser& parser);

	private: static String TokenToComparisonOp(TokenType type);
}; // end of class ComparisonParseletStorage

class CallParseletStorage : public InfixParseletStorage {
	friend struct CallParselet;
	public: CallParseletStorage();

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token);
}; // end of class CallParseletStorage

class IndexParseletStorage : public InfixParseletStorage {
	friend struct IndexParselet;
	public: IndexParseletStorage();

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token);
}; // end of class IndexParseletStorage

class MemberParseletStorage : public InfixParseletStorage {
	friend struct MemberParselet;
	public: MemberParseletStorage();

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token);
}; // end of class MemberParseletStorage

// NumberParselet: handles number literals.
struct NumberParselet : public PrefixParselet {
	friend class NumberParseletStorage;
	NumberParselet(std::shared_ptr<NumberParseletStorage> stor);
	NumberParselet() : PrefixParselet() {}
	NumberParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: NumberParseletStorage* get() const;

	public: static NumberParselet New() {
		return NumberParselet(std::make_shared<NumberParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct NumberParselet

// SelfParselet: handles the 'self' keyword.
struct SelfParselet : public PrefixParselet {
	friend class SelfParseletStorage;
	SelfParselet(std::shared_ptr<SelfParseletStorage> stor);
	SelfParselet() : PrefixParselet() {}
	SelfParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: SelfParseletStorage* get() const;

	public: static SelfParselet New() {
		return SelfParselet(std::make_shared<SelfParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct SelfParselet

// SuperParselet: handles the 'super' keyword.
struct SuperParselet : public PrefixParselet {
	friend class SuperParseletStorage;
	SuperParselet(std::shared_ptr<SuperParseletStorage> stor);
	SuperParselet() : PrefixParselet() {}
	SuperParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: SuperParseletStorage* get() const;

	public: static SuperParselet New() {
		return SuperParselet(std::make_shared<SuperParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct SuperParselet

// ScopeParselet: handles 'locals', 'outer', and 'globals' keywords.
struct ScopeParselet : public PrefixParselet {
	friend class ScopeParseletStorage;
	ScopeParselet(std::shared_ptr<ScopeParseletStorage> stor);
	ScopeParselet() : PrefixParselet() {}
	ScopeParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: ScopeParseletStorage* get() const;

	private: ScopeType _scope() const;
	private: void set__scope(ScopeType _v) const;
	public: static ScopeParselet New(ScopeType scope) {
		return ScopeParselet(std::make_shared<ScopeParseletStorage>(scope));
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct ScopeParselet

// ConstantParselet: handles the 'true', 'false', and 'null' keywords.  These
// are keywords (not identifiers) so that they can't be assigned to, or used
// as parameter or loop variable names.  They still produce an IdentifierNode
// by name, which the code generator turns into the constant value.
struct ConstantParselet : public PrefixParselet {
	friend class ConstantParseletStorage;
	ConstantParselet(std::shared_ptr<ConstantParseletStorage> stor);
	ConstantParselet() : PrefixParselet() {}
	ConstantParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: ConstantParseletStorage* get() const;

	public: static ConstantParselet New() {
		return ConstantParselet(std::make_shared<ConstantParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct ConstantParselet

// StringParselet: handles string literals.
struct StringParselet : public PrefixParselet {
	friend class StringParseletStorage;
	StringParselet(std::shared_ptr<StringParseletStorage> stor);
	StringParselet() : PrefixParselet() {}
	StringParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: StringParseletStorage* get() const;

	public: static StringParselet New() {
		return StringParselet(std::make_shared<StringParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct StringParselet

// IdentifierParselet: handles identifiers, as variable references.  (A function
// call is handled by CallParselet as an infix on the result.)  Assignment is not
// an expression in MiniScript; it is handled only at the start of a statement,
// in Parser.ParseStatement.
struct IdentifierParselet : public PrefixParselet {
	friend class IdentifierParseletStorage;
	IdentifierParselet(std::shared_ptr<IdentifierParseletStorage> stor);
	IdentifierParselet() : PrefixParselet() {}
	IdentifierParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: IdentifierParseletStorage* get() const;

	public: static IdentifierParselet New() {
		return IdentifierParselet(std::make_shared<IdentifierParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct IdentifierParselet

// UnaryOpParselet: handles prefix unary operators like '-' and 'not'.
struct UnaryOpParselet : public PrefixParselet {
	friend class UnaryOpParseletStorage;
	UnaryOpParselet(std::shared_ptr<UnaryOpParseletStorage> stor);
	UnaryOpParselet() : PrefixParselet() {}
	UnaryOpParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: UnaryOpParseletStorage* get() const;

	private: String& _op() const;
	private: void set__op(String _v) const;

	public: static UnaryOpParselet New(String op, Precedence prec) {
		return UnaryOpParselet(std::make_shared<UnaryOpParseletStorage>(op, prec));
	}

	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct UnaryOpParselet

// AddressOfParselet: handles the @ (address-of) operator.
// Unlike other unary operators, @ should bind tightly to member-access/index
// chains (e.g. @foo.bar means @(foo.bar), not (@foo).bar).  We achieve this
// by parsing the operand at POWER precedence (just below CALL), which allows
// '.' and '[' to be consumed as part of the operand.
struct AddressOfParselet : public PrefixParselet {
	friend class AddressOfParseletStorage;
	AddressOfParselet(std::shared_ptr<AddressOfParseletStorage> stor);
	AddressOfParselet() : PrefixParselet() {}
	AddressOfParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: AddressOfParseletStorage* get() const;

	public: static AddressOfParselet New() {
		return AddressOfParselet(std::make_shared<AddressOfParseletStorage>());
	}

	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct AddressOfParselet

// GroupParselet: handles parenthesized expressions like '(2 + 3)'.
struct GroupParselet : public PrefixParselet {
	friend class GroupParseletStorage;
	GroupParselet(std::shared_ptr<GroupParseletStorage> stor);
	GroupParselet() : PrefixParselet() {}
	GroupParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: GroupParseletStorage* get() const;

	public: static GroupParselet New() {
		return GroupParselet(std::make_shared<GroupParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct GroupParselet

// ListParselet: handles list literals like '[1, 2, 3]'.
struct ListParselet : public PrefixParselet {
	friend class ListParseletStorage;
	ListParselet(std::shared_ptr<ListParseletStorage> stor);
	ListParselet() : PrefixParselet() {}
	ListParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: ListParseletStorage* get() const;

	public: static ListParselet New() {
		return ListParselet(std::make_shared<ListParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct ListParselet

// MapParselet: handles map literals like '{"a": 1}'.
struct MapParselet : public PrefixParselet {
	friend class MapParseletStorage;
	MapParselet(std::shared_ptr<MapParseletStorage> stor);
	MapParselet() : PrefixParselet() {}
	MapParselet(std::nullptr_t) : PrefixParselet(nullptr) {}
	private: MapParseletStorage* get() const;

	public: static MapParselet New() {
		return MapParselet(std::make_shared<MapParseletStorage>());
	}
	public: ASTNode Parse(IParser& parser, Token token) const { return get()->Parse(parser, token); }
}; // end of struct MapParselet

// BinaryOpParselet: handles binary operators like '+', '-', '*', etc.
struct BinaryOpParselet : public InfixParselet {
	friend class BinaryOpParseletStorage;
	BinaryOpParselet(std::shared_ptr<BinaryOpParseletStorage> stor);
	BinaryOpParselet() : InfixParselet() {}
	BinaryOpParselet(std::nullptr_t) : InfixParselet(nullptr) {}
	private: BinaryOpParseletStorage* get() const;

	private: String& _op() const;
	private: void set__op(String _v) const;
	private: Boolean _rightAssoc() const;
	private: void set__rightAssoc(Boolean _v) const;

	public: static BinaryOpParselet New(String op, Precedence prec, Boolean rightAssoc) {
		return BinaryOpParselet(std::make_shared<BinaryOpParseletStorage>(op, prec, rightAssoc));
	}

	public: static BinaryOpParselet New(String op, Precedence prec) {
		return BinaryOpParselet(std::make_shared<BinaryOpParseletStorage>(op, prec));
	}

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const { return get()->Parse(parser, left, token); }
}; // end of struct BinaryOpParselet

// ComparisonParselet: handles comparison operators with Python-style chaining.
// If only one comparison, returns BinaryOpNode; if chained, returns ComparisonChainNode.
struct ComparisonParselet : public InfixParselet {
	friend class ComparisonParseletStorage;
	ComparisonParselet(std::shared_ptr<ComparisonParseletStorage> stor);
	ComparisonParselet() : InfixParselet() {}
	ComparisonParselet(std::nullptr_t) : InfixParselet(nullptr) {}
	private: ComparisonParseletStorage* get() const;

	private: String& _op() const;
	private: void set__op(String _v) const;

	public: static ComparisonParselet New(String op, Precedence prec) {
		return ComparisonParselet(std::make_shared<ComparisonParseletStorage>(op, prec));
	}

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const { return get()->Parse(parser, left, token); }

	private: static Boolean IsComparisonToken(IParser& parser) { return ComparisonParseletStorage::IsComparisonToken(parser); }

	private: static String TokenToComparisonOp(TokenType type) { return ComparisonParseletStorage::TokenToComparisonOp(type); }
}; // end of struct ComparisonParselet

// CallParselet: handles function calls like 'foo(x, y)' and method calls like 'obj.method(x)'.
struct CallParselet : public InfixParselet {
	friend class CallParseletStorage;
	CallParselet(std::shared_ptr<CallParseletStorage> stor);
	CallParselet() : InfixParselet() {}
	CallParselet(std::nullptr_t) : InfixParselet(nullptr) {}
	private: CallParseletStorage* get() const;

	public: static CallParselet New() {
		return CallParselet(std::make_shared<CallParseletStorage>());
	}

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const { return get()->Parse(parser, left, token); }
}; // end of struct CallParselet

// IndexParselet: handles index access like 'list[0]' or 'map["key"]'.
struct IndexParselet : public InfixParselet {
	friend class IndexParseletStorage;
	IndexParselet(std::shared_ptr<IndexParseletStorage> stor);
	IndexParselet() : InfixParselet() {}
	IndexParselet(std::nullptr_t) : InfixParselet(nullptr) {}
	private: IndexParseletStorage* get() const;

	public: static IndexParselet New() {
		return IndexParselet(std::make_shared<IndexParseletStorage>());
	}

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const { return get()->Parse(parser, left, token); }
}; // end of struct IndexParselet

// MemberParselet: handles member access like 'obj.field'.
struct MemberParselet : public InfixParselet {
	friend class MemberParseletStorage;
	MemberParselet(std::shared_ptr<MemberParseletStorage> stor);
	MemberParselet() : InfixParselet() {}
	MemberParselet(std::nullptr_t) : InfixParselet(nullptr) {}
	private: MemberParseletStorage* get() const;

	public: static MemberParselet New() {
		return MemberParselet(std::make_shared<MemberParseletStorage>());
	}

	public: ASTNode Parse(IParser& parser, ASTNode left, Token token) const { return get()->Parse(parser, left, token); }
}; // end of struct MemberParselet

// INLINE METHODS

inline ParseletStorage* Parselet::get() const { return static_cast<ParseletStorage*>(storage.get()); }
inline Precedence Parselet::Prec() const { return get()->Prec; }
inline void Parselet::set_Prec(Precedence _v) const { get()->Prec = _v; }

inline PrefixParselet::PrefixParselet(std::shared_ptr<PrefixParseletStorage> stor) : Parselet(stor) {}
inline PrefixParseletStorage* PrefixParselet::get() const { return static_cast<PrefixParseletStorage*>(storage.get()); }
inline ASTNode PrefixParselet::Parse(IParser& parser,Token token) const { return get()->Parse(parser, token); }

inline InfixParselet::InfixParselet(std::shared_ptr<InfixParseletStorage> stor) : Parselet(stor) {}
inline InfixParseletStorage* InfixParselet::get() const { return static_cast<InfixParseletStorage*>(storage.get()); }
inline ASTNode InfixParselet::Parse(IParser& parser,ASTNode left,Token token) const { return get()->Parse(parser, left, token); }

inline NumberParselet::NumberParselet(std::shared_ptr<NumberParseletStorage> stor) : PrefixParselet(stor) {}
inline NumberParseletStorage* NumberParselet::get() const { return static_cast<NumberParseletStorage*>(storage.get()); }

inline SelfParselet::SelfParselet(std::shared_ptr<SelfParseletStorage> stor) : PrefixParselet(stor) {}
inline SelfParseletStorage* SelfParselet::get() const { return static_cast<SelfParseletStorage*>(storage.get()); }

inline SuperParselet::SuperParselet(std::shared_ptr<SuperParseletStorage> stor) : PrefixParselet(stor) {}
inline SuperParseletStorage* SuperParselet::get() const { return static_cast<SuperParseletStorage*>(storage.get()); }

inline ScopeParselet::ScopeParselet(std::shared_ptr<ScopeParseletStorage> stor) : PrefixParselet(stor) {}
inline ScopeParseletStorage* ScopeParselet::get() const { return static_cast<ScopeParseletStorage*>(storage.get()); }
inline ScopeType ScopeParselet::_scope() const { return get()->_scope; }
inline void ScopeParselet::set__scope(ScopeType _v) const { get()->_scope = _v; }

inline ConstantParselet::ConstantParselet(std::shared_ptr<ConstantParseletStorage> stor) : PrefixParselet(stor) {}
inline ConstantParseletStorage* ConstantParselet::get() const { return static_cast<ConstantParseletStorage*>(storage.get()); }

inline StringParselet::StringParselet(std::shared_ptr<StringParseletStorage> stor) : PrefixParselet(stor) {}
inline StringParseletStorage* StringParselet::get() const { return static_cast<StringParseletStorage*>(storage.get()); }

inline IdentifierParselet::IdentifierParselet(std::shared_ptr<IdentifierParseletStorage> stor) : PrefixParselet(stor) {}
inline IdentifierParseletStorage* IdentifierParselet::get() const { return static_cast<IdentifierParseletStorage*>(storage.get()); }

inline UnaryOpParselet::UnaryOpParselet(std::shared_ptr<UnaryOpParseletStorage> stor) : PrefixParselet(stor) {}
inline UnaryOpParseletStorage* UnaryOpParselet::get() const { return static_cast<UnaryOpParseletStorage*>(storage.get()); }
inline String& UnaryOpParselet::_op() const { return get()->_op; }
inline void UnaryOpParselet::set__op(String _v) const { get()->_op = _v; }

inline AddressOfParselet::AddressOfParselet(std::shared_ptr<AddressOfParseletStorage> stor) : PrefixParselet(stor) {}
inline AddressOfParseletStorage* AddressOfParselet::get() const { return static_cast<AddressOfParseletStorage*>(storage.get()); }

inline GroupParselet::GroupParselet(std::shared_ptr<GroupParseletStorage> stor) : PrefixParselet(stor) {}
inline GroupParseletStorage* GroupParselet::get() const { return static_cast<GroupParseletStorage*>(storage.get()); }

inline ListParselet::ListParselet(std::shared_ptr<ListParseletStorage> stor) : PrefixParselet(stor) {}
inline ListParseletStorage* ListParselet::get() const { return static_cast<ListParseletStorage*>(storage.get()); }

inline MapParselet::MapParselet(std::shared_ptr<MapParseletStorage> stor) : PrefixParselet(stor) {}
inline MapParseletStorage* MapParselet::get() const { return static_cast<MapParseletStorage*>(storage.get()); }

inline BinaryOpParselet::BinaryOpParselet(std::shared_ptr<BinaryOpParseletStorage> stor) : InfixParselet(stor) {}
inline BinaryOpParseletStorage* BinaryOpParselet::get() const { return static_cast<BinaryOpParseletStorage*>(storage.get()); }
inline String& BinaryOpParselet::_op() const { return get()->_op; }
inline void BinaryOpParselet::set__op(String _v) const { get()->_op = _v; }
inline Boolean BinaryOpParselet::_rightAssoc() const { return get()->_rightAssoc; }
inline void BinaryOpParselet::set__rightAssoc(Boolean _v) const { get()->_rightAssoc = _v; }

inline ComparisonParselet::ComparisonParselet(std::shared_ptr<ComparisonParseletStorage> stor) : InfixParselet(stor) {}
inline ComparisonParseletStorage* ComparisonParselet::get() const { return static_cast<ComparisonParseletStorage*>(storage.get()); }
inline String& ComparisonParselet::_op() const { return get()->_op; }
inline void ComparisonParselet::set__op(String _v) const { get()->_op = _v; }

inline CallParselet::CallParselet(std::shared_ptr<CallParseletStorage> stor) : InfixParselet(stor) {}
inline CallParseletStorage* CallParselet::get() const { return static_cast<CallParseletStorage*>(storage.get()); }

inline IndexParselet::IndexParselet(std::shared_ptr<IndexParseletStorage> stor) : InfixParselet(stor) {}
inline IndexParseletStorage* IndexParselet::get() const { return static_cast<IndexParseletStorage*>(storage.get()); }

inline MemberParselet::MemberParselet(std::shared_ptr<MemberParseletStorage> stor) : InfixParselet(stor) {}
inline MemberParseletStorage* MemberParselet::get() const { return static_cast<MemberParseletStorage*>(storage.get()); }

} // end of namespace MiniScript
