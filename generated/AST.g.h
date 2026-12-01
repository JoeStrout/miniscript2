// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: AST.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// AST.cs - Abstract Syntax Tree nodes for MiniScript
// These classes use the smart-pointer-wrapper pattern when transpiled to C++.

namespace MiniScript {

// DECLARATIONS

// Operator constants (stored as strings to ease debugging)
class Op {
	public: static const String PLUS;
	public: static const String MINUS;
	public: static const String TIMES;
	public: static const String DIVIDE;
	public: static const String MOD;
	public: static const String POWER;
	public: static const String ADDRESS_OF;
	public: static const String EQUALS;
	public: static const String NOT_EQUAL;
	public: static const String LESS_THAN;
	public: static const String GREATER_THAN;
	public: static const String LESS_EQUAL;
	public: static const String GREATER_EQUAL;
	public: static const String AND;
	public: static const String OR;
	public: static const String NOT;
	public: static const String NEW;
	public: static const String ISA;
}; // end of struct Op

// Visitor interface for AST traversal (e.g., code generation)
class IASTVisitor {
  public:
	virtual ~IASTVisitor() = default;
	virtual Int32 Visit(NumberNode node) = 0;
	virtual Int32 Visit(StringNode node) = 0;
	virtual Int32 Visit(IdentifierNode node) = 0;
	virtual Int32 Visit(AssignmentNode node) = 0;
	virtual Int32 Visit(UnaryOpNode node) = 0;
	virtual Int32 Visit(BinaryOpNode node) = 0;
	virtual Int32 Visit(CallNode node) = 0;
	virtual Int32 Visit(GroupNode node) = 0;
	virtual Int32 Visit(ListNode node) = 0;
	virtual Int32 Visit(MapNode node) = 0;
	virtual Int32 Visit(IndexNode node) = 0;
	virtual Int32 Visit(SliceNode node) = 0;
	virtual Int32 Visit(MemberNode node) = 0;
	virtual Int32 Visit(MethodCallNode node) = 0;
	virtual Int32 Visit(ExprCallNode node) = 0;
	virtual Int32 Visit(WhileNode node) = 0;
	virtual Int32 Visit(IfNode node) = 0;
	virtual Int32 Visit(ForNode node) = 0;
	virtual Int32 Visit(BreakNode node) = 0;
	virtual Int32 Visit(ContinueNode node) = 0;
	virtual Int32 Visit(FunctionNode node) = 0;
	virtual Int32 Visit(ReturnNode node) = 0;
	virtual Int32 Visit(IndexedAssignmentNode node) = 0;
	virtual Int32 Visit(SelfNode node) = 0;
	virtual Int32 Visit(SuperNode node) = 0;
	virtual Int32 Visit(ScopeNode node) = 0;
	virtual Int32 Visit(ComparisonChainNode node) = 0;
}; // end of interface IASTVisitor

// Scope type for the unified ScopeNode
enum class ScopeType : Int32 {
	Locals,
	Outer,
	Globals
}; // end of enum ScopeType

// Base class for all AST nodes.
// When transpiled to C++, these become shared_ptr-wrapped classes.
struct ASTNode {
	friend class ASTNodeStorage;
	protected: std::shared_ptr<ASTNodeStorage> storage;
  public:
	ASTNode(std::shared_ptr<ASTNodeStorage> stor) : storage(stor) {}
	ASTNode() : storage(nullptr) {}
	ASTNode(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const ASTNode& inst) { return inst.storage == nullptr; }
	private: ASTNodeStorage* get() const;
	template<typename WrapperType, typename StorageType>
	friend WrapperType As(ASTNode inst) {
		auto stor = std::dynamic_pointer_cast<StorageType>(inst.storage);
		if (stor == nullptr) return WrapperType(nullptr);
		return WrapperType(stor); 
	}

	public: Int32 Line() const; // source line number (set by parser)
	public: void set_Line(Int32 _v) const; // source line number (set by parser)
	public: String ToStr() const;
	public: ASTNode Simplify() const;
	public: Boolean MayReadVar(String varName) const;
	public: Boolean IsStatement() const;

	// Each node type should override this to provide a string representation

	// Simplify this node (constant folding and other optimizations)
	// Returns a simplified version of this node (may be a new node, or this node unchanged)

	// Could evaluating this node read the variable `varName`?
	// The code generator uses this to decide whether an assignment's RHS has to be
	// computed in a temporary register: "x = [x]" must read the old x before the new
	// one lands, and "x = x + 1" creating a local x must resolve x to the enclosing
	// scope.  Answering true is always safe (it just costs a register-to-register
	// move), so this is deliberately abstract rather than defaulting to false: a new
	// node type must state its answer instead of silently opting out and
	// miscompiling.  Note ScopeNode answers true unconditionally -- `locals` and
	// `globals` are live windows onto every register, so a read through one is
	// invisible to any name-matching walk.

	// Is this node a statement, i.e. something executed only for its effect?
	// Expressions answer false: when one is compiled as a bare statement its value
	// is discarded, so the code generator follows it with an ERRCHK -- an error
	// value nobody stored or passed on is an error nobody can catch, and should
	// stop the program.  Statements answer true; their result register holds
	// nothing meaningful, so checking it could halt a perfectly good program.
	// Neither answer is safe by default, which is why this is abstract (like
	// MayReadVar above): a new node type must state which it is.  The REPL uses
	// the same answer to decide whether a line produces implicit output.

	// Copy the source line from this node to the given node and return it.
	// Call as `return CopyLine(new SomeNode(...));` inside Simplify() overrides.
	protected: inline ASTNode CopyLine(ASTNode result) const;
	public: Int32 Accept(IASTVisitor& visitor) const;
}; // end of struct ASTNode

template<typename WrapperType, typename StorageType> WrapperType As(ASTNode inst);

class ASTNodeStorage : public std::enable_shared_from_this<ASTNodeStorage> {
	friend struct ASTNode;
	public: virtual ~ASTNodeStorage() {}
	public: Int32 Line = 0; // source line number (set by parser)
	public: virtual String ToStr() = 0;
	public: virtual ASTNode Simplify() = 0;
	public: virtual Boolean MayReadVar(String varName) = 0;
	public: virtual Boolean IsStatement() = 0;

	// Each node type should override this to provide a string representation

	// Simplify this node (constant folding and other optimizations)
	// Returns a simplified version of this node (may be a new node, or this node unchanged)

	// Could evaluating this node read the variable `varName`?
	// The code generator uses this to decide whether an assignment's RHS has to be
	// computed in a temporary register: "x = [x]" must read the old x before the new
	// one lands, and "x = x + 1" creating a local x must resolve x to the enclosing
	// scope.  Answering true is always safe (it just costs a register-to-register
	// move), so this is deliberately abstract rather than defaulting to false: a new
	// node type must state its answer instead of silently opting out and
	// miscompiling.  Note ScopeNode answers true unconditionally -- `locals` and
	// `globals` are live windows onto every register, so a read through one is
	// invisible to any name-matching walk.

	// Is this node a statement, i.e. something executed only for its effect?
	// Expressions answer false: when one is compiled as a bare statement its value
	// is discarded, so the code generator follows it with an ERRCHK -- an error
	// value nobody stored or passed on is an error nobody can catch, and should
	// stop the program.  Statements answer true; their result register holds
	// nothing meaningful, so checking it could halt a perfectly good program.
	// Neither answer is safe by default, which is why this is abstract (like
	// MayReadVar above): a new node type must state which it is.  The REPL uses
	// the same answer to decide whether a line produces implicit output.

	// Copy the source line from this node to the given node and return it.
	// Call as `return CopyLine(new SomeNode(...));` inside Simplify() overrides.
	protected: ASTNode CopyLine(ASTNode result);
	public: virtual Int32 Accept(IASTVisitor& visitor) = 0;

	// Visitor pattern: accept a visitor and return the result (e.g., register number)
}; // end of class ASTNodeStorage

class NumberNodeStorage : public ASTNodeStorage {
	friend struct NumberNode;
	public: Double Value;

	public: NumberNodeStorage(Double value);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class NumberNodeStorage

class StringNodeStorage : public ASTNodeStorage {
	friend struct StringNode;
	public: String Value;

	public: StringNodeStorage(String value);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class StringNodeStorage

class IdentifierNodeStorage : public ASTNodeStorage {
	friend struct IdentifierNode;
	public: String Name;

	public: IdentifierNodeStorage(String name);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class IdentifierNodeStorage

class AssignmentNodeStorage : public ASTNodeStorage {
	friend struct AssignmentNode;
	public: String Variable; // variable name being assigned to
	public: ASTNode Value; // expression being assigned

	public: AssignmentNodeStorage(String variable, ASTNode value);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class AssignmentNodeStorage

class IndexedAssignmentNodeStorage : public ASTNodeStorage {
	friend struct IndexedAssignmentNode;
	public: ASTNode Target; // the container (list/map) being assigned into
	public: ASTNode Index; // the index/key expression
	public: ASTNode Value; // the value being assigned (for compound assignment, just the RHS)
	public: String LHSName; // human-readable LHS (e.g. "foo.bar"), used for function naming
	public: String CompoundOp; // Op.PLUS etc. for `+=` and friends; null for plain `=`
	public: Boolean IsDotAccess; // LHS was written `foo.bar` (so a compound read calls a getter)

	// Compound assignment (`a[i] += v`) is kept as a single node rather than
	// expanded into `a[i] = a[i] + v`, so that Target and Index are evaluated
	// only once: the code generator reads and writes through the same registers.
	public: IndexedAssignmentNodeStorage(ASTNode target, ASTNode index, ASTNode value, String lhsName, String compoundOp, Boolean isDotAccess);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class IndexedAssignmentNodeStorage

class UnaryOpNodeStorage : public ASTNodeStorage {
	friend struct UnaryOpNode;
	public: String Op; // Op.MINUS, Op.NOT, etc.
	public: ASTNode Operand; // the expression being operated on

	public: UnaryOpNodeStorage(String op, ASTNode operand);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class UnaryOpNodeStorage

class BinaryOpNodeStorage : public ASTNodeStorage {
	friend struct BinaryOpNode;
	public: String Op; // Op.PLUS, etc.
	public: ASTNode Left; // left operand
	public: ASTNode Right; // right operand

	public: BinaryOpNodeStorage(String op, ASTNode left, ASTNode right);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class BinaryOpNodeStorage

class ComparisonChainNodeStorage : public ASTNodeStorage {
	friend struct ComparisonChainNode;
	public: List<ASTNode> Operands; // N+1 operands for N operators
	public: List<String> Operators; // comparison operators (Op.LESS_THAN, etc.)

	public: ComparisonChainNodeStorage(List<ASTNode> operands, List<String> operators);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ComparisonChainNodeStorage

class CallNodeStorage : public ASTNodeStorage {
	friend struct CallNode;
	public: String Function; // function name
	public: List<ASTNode> Arguments; // list of argument expressions

	public: CallNodeStorage(String function, List<ASTNode> arguments);

	public: CallNodeStorage(String function);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class CallNodeStorage

class GroupNodeStorage : public ASTNodeStorage {
	friend struct GroupNode;
	public: ASTNode Expression;

	public: GroupNodeStorage(ASTNode expression);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class GroupNodeStorage

class ListNodeStorage : public ASTNodeStorage {
	friend struct ListNode;
	public: List<ASTNode> Elements;

	public: ListNodeStorage(List<ASTNode> elements);

	public: ListNodeStorage();

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ListNodeStorage

class MapNodeStorage : public ASTNodeStorage {
	friend struct MapNode;
	public: List<ASTNode> Keys;
	public: List<ASTNode> Values;

	public: MapNodeStorage(List<ASTNode> keys, List<ASTNode> values);

	public: MapNodeStorage();

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class MapNodeStorage

class IndexNodeStorage : public ASTNodeStorage {
	friend struct IndexNode;
	public: ASTNode Target; // the list/map/string being indexed
	public: ASTNode Index; // the index expression

	public: IndexNodeStorage(ASTNode target, ASTNode index);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class IndexNodeStorage

class SliceNodeStorage : public ASTNodeStorage {
	friend struct SliceNode;
	public: ASTNode Target; // container being sliced
	public: ASTNode StartIndex; // null if omitted (means 0)
	public: ASTNode EndIndex; // null if omitted (means len)

	public: SliceNodeStorage(ASTNode target, ASTNode startIndex, ASTNode endIndex);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class SliceNodeStorage

class MemberNodeStorage : public ASTNodeStorage {
	friend struct MemberNode;
	public: ASTNode Target; // the object being accessed
	public: String Member; // the member name

	public: MemberNodeStorage(ASTNode target, String member);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class MemberNodeStorage

class MethodCallNodeStorage : public ASTNodeStorage {
	friend struct MethodCallNode;
	public: ASTNode Target; // the object whose method is being called
	public: String Method; // the method name
	public: List<ASTNode> Arguments; // list of argument expressions

	public: MethodCallNodeStorage(ASTNode target, String method, List<ASTNode> arguments);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class MethodCallNodeStorage

class ExprCallNodeStorage : public ASTNodeStorage {
	friend struct ExprCallNode;
	public: ASTNode Function; // expression that evaluates to a function
	public: List<ASTNode> Arguments; // list of argument expressions

	public: ExprCallNodeStorage(ASTNode function, List<ASTNode> arguments);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ExprCallNodeStorage

class WhileNodeStorage : public ASTNodeStorage {
	friend struct WhileNode;
	public: ASTNode Condition; // the loop condition
	public: List<ASTNode> Body; // statements in the loop body

	public: WhileNodeStorage(ASTNode condition, List<ASTNode> body);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class WhileNodeStorage

class IfNodeStorage : public ASTNodeStorage {
	friend struct IfNode;
	public: ASTNode Condition; // the test expression
	public: List<ASTNode> ThenBody; // statements if condition is true
	public: List<ASTNode> ElseBody; // statements if condition is false (may contain IfNode for else-if)

	public: IfNodeStorage(ASTNode condition, List<ASTNode> thenBody, List<ASTNode> elseBody);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class IfNodeStorage

class ForNodeStorage : public ASTNodeStorage {
	friend struct ForNode;
	public: String Variable; // the loop variable name
	public: ASTNode Iterable; // the expression to iterate over
	public: List<ASTNode> Body; // statements in the loop body

	public: ForNodeStorage(String variable, ASTNode iterable, List<ASTNode> body);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ForNodeStorage

class BreakNodeStorage : public ASTNodeStorage {
	friend struct BreakNode;
	public: BreakNodeStorage();

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class BreakNodeStorage

class ContinueNodeStorage : public ASTNodeStorage {
	friend struct ContinueNode;
	public: ContinueNodeStorage();

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ContinueNodeStorage

class FunctionNodeStorage : public ASTNodeStorage {
	friend struct FunctionNode;
	public: List<String> ParamNames; // parameter names
	public: List<ASTNode> ParamDefaults; // default value expressions (null = no explicit default)
	public: List<ASTNode> Body; // statements in the function body

	public: FunctionNodeStorage(List<String> paramNames, List<ASTNode> paramDefaults, List<ASTNode> body);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class FunctionNodeStorage

class SelfNodeStorage : public ASTNodeStorage {
	friend struct SelfNode;
	public: SelfNodeStorage() {}
	public: Boolean IsStatement();

	public: String ToStr();
	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);
	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class SelfNodeStorage

class SuperNodeStorage : public ASTNodeStorage {
	friend struct SuperNode;
	public: SuperNodeStorage() {}
	public: Boolean IsStatement();

	public: String ToStr();
	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);
	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class SuperNodeStorage

class ScopeNodeStorage : public ASTNodeStorage {
	friend struct ScopeNode;
	public: ScopeType Scope;
	public: ScopeNodeStorage(ScopeType scope);
	public: Boolean IsStatement();

	public: String ToStr();
	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);
	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ScopeNodeStorage

class ReturnNodeStorage : public ASTNodeStorage {
	friend struct ReturnNode;
	public: ASTNode Value; // expression to return (null for bare return)

	public: ReturnNodeStorage(ASTNode value);

	public: Boolean IsStatement();

	public: String ToStr();

	public: ASTNode Simplify();

	public: Boolean MayReadVar(String varName);

	public: Int32 Accept(IASTVisitor& visitor);
}; // end of class ReturnNodeStorage

// Number literal node (e.g., 42, 3.14)
struct NumberNode : public ASTNode {
	friend class NumberNodeStorage;
	NumberNode(std::shared_ptr<NumberNodeStorage> stor);
	NumberNode() : ASTNode() {}
	NumberNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: NumberNodeStorage* get() const;

	public: Double Value() const;
	public: void set_Value(Double _v) const;

	public: static NumberNode New(Double value) {
		return NumberNode(std::make_shared<NumberNodeStorage>(value));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct NumberNode

// String literal node (e.g., "hello")
struct StringNode : public ASTNode {
	friend class StringNodeStorage;
	StringNode(std::shared_ptr<StringNodeStorage> stor);
	StringNode() : ASTNode() {}
	StringNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: StringNodeStorage* get() const;

	public: String& Value() const;
	public: void set_Value(String _v) const;

	public: static StringNode New(String value) {
		return StringNode(std::make_shared<StringNodeStorage>(value));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct StringNode

// Identifier node (e.g., variable name like "x" or "foo")
struct IdentifierNode : public ASTNode {
	friend class IdentifierNodeStorage;
	IdentifierNode(std::shared_ptr<IdentifierNodeStorage> stor);
	IdentifierNode() : ASTNode() {}
	IdentifierNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: IdentifierNodeStorage* get() const;

	public: String& Name() const;
	public: void set_Name(String _v) const;

	public: static IdentifierNode New(String name) {
		return IdentifierNode(std::make_shared<IdentifierNodeStorage>(name));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct IdentifierNode

// Assignment node (e.g., x = 42, foo = bar + 1)
struct AssignmentNode : public ASTNode {
	friend class AssignmentNodeStorage;
	AssignmentNode(std::shared_ptr<AssignmentNodeStorage> stor);
	AssignmentNode() : ASTNode() {}
	AssignmentNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: AssignmentNodeStorage* get() const;

	public: String& Variable() const; // variable name being assigned to
	public: void set_Variable(String _v) const; // variable name being assigned to
	public: ASTNode& Value() const; // expression being assigned
	public: void set_Value(ASTNode _v) const; // expression being assigned

	public: static AssignmentNode New(String variable, ASTNode value) {
		return AssignmentNode(std::make_shared<AssignmentNodeStorage>(variable, value));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct AssignmentNode

// Indexed assignment node (e.g., lst[0] = 42, map["key"] = value)
struct IndexedAssignmentNode : public ASTNode {
	friend class IndexedAssignmentNodeStorage;
	IndexedAssignmentNode(std::shared_ptr<IndexedAssignmentNodeStorage> stor);
	IndexedAssignmentNode() : ASTNode() {}
	IndexedAssignmentNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: IndexedAssignmentNodeStorage* get() const;

	public: ASTNode& Target() const; // the container (list/map) being assigned into
	public: void set_Target(ASTNode _v) const; // the container (list/map) being assigned into
	public: ASTNode& Index() const; // the index/key expression
	public: void set_Index(ASTNode _v) const; // the index/key expression
	public: ASTNode& Value() const; // the value being assigned (for compound assignment, just the RHS)
	public: void set_Value(ASTNode _v) const; // the value being assigned (for compound assignment, just the RHS)
	public: String& LHSName() const; // human-readable LHS (e.g. "foo.bar"), used for function naming
	public: void set_LHSName(String _v) const; // human-readable LHS (e.g. "foo.bar"), used for function naming
	public: String& CompoundOp() const; // Op.PLUS etc. for `+=` and friends; null for plain `=`
	public: void set_CompoundOp(String _v) const; // Op.PLUS etc. for `+=` and friends; null for plain `=`
	public: Boolean IsDotAccess() const; // LHS was written `foo.bar` (so a compound read calls a getter)
	public: void set_IsDotAccess(Boolean _v) const; // LHS was written `foo.bar` (so a compound read calls a getter)

	// Compound assignment (`a[i] += v`) is kept as a single node rather than
	// expanded into `a[i] = a[i] + v`, so that Target and Index are evaluated
	// only once: the code generator reads and writes through the same registers.
	public: static IndexedAssignmentNode New(ASTNode target, ASTNode index, ASTNode value, String lhsName, String compoundOp, Boolean isDotAccess) {
		return IndexedAssignmentNode(std::make_shared<IndexedAssignmentNodeStorage>(target, index, value, lhsName, compoundOp, isDotAccess));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct IndexedAssignmentNode

// Unary operator node (e.g., -x, not flag)
struct UnaryOpNode : public ASTNode {
	friend class UnaryOpNodeStorage;
	UnaryOpNode(std::shared_ptr<UnaryOpNodeStorage> stor);
	UnaryOpNode() : ASTNode() {}
	UnaryOpNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: UnaryOpNodeStorage* get() const;

	public: String& Op() const; // Op.MINUS, Op.NOT, etc.
	public: void set_Op(String _v) const; // Op.MINUS, Op.NOT, etc.
	public: ASTNode& Operand() const; // the expression being operated on
	public: void set_Operand(ASTNode _v) const; // the expression being operated on

	public: static UnaryOpNode New(String op, ASTNode operand) {
		return UnaryOpNode(std::make_shared<UnaryOpNodeStorage>(op, operand));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct UnaryOpNode

// Binary operator node (e.g., x + y, a * b)
struct BinaryOpNode : public ASTNode {
	friend class BinaryOpNodeStorage;
	BinaryOpNode(std::shared_ptr<BinaryOpNodeStorage> stor);
	BinaryOpNode() : ASTNode() {}
	BinaryOpNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: BinaryOpNodeStorage* get() const;

	public: String& Op() const; // Op.PLUS, etc.
	public: void set_Op(String _v) const; // Op.PLUS, etc.
	public: ASTNode& Left() const; // left operand
	public: void set_Left(ASTNode _v) const; // left operand
	public: ASTNode& Right() const; // right operand
	public: void set_Right(ASTNode _v) const; // right operand

	public: static BinaryOpNode New(String op, ASTNode left, ASTNode right) {
		return BinaryOpNode(std::make_shared<BinaryOpNodeStorage>(op, left, right));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct BinaryOpNode

// Chained comparison node (e.g., a < b <= c means (a < b) and (b <= c))
// Each operand is evaluated exactly once; results are combined via multiply.
struct ComparisonChainNode : public ASTNode {
	friend class ComparisonChainNodeStorage;
	ComparisonChainNode(std::shared_ptr<ComparisonChainNodeStorage> stor);
	ComparisonChainNode() : ASTNode() {}
	ComparisonChainNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ComparisonChainNodeStorage* get() const;

	public: List<ASTNode>& Operands() const; // N+1 operands for N operators
	public: void set_Operands(List<ASTNode> _v) const; // N+1 operands for N operators
	public: List<String>& Operators() const; // comparison operators (Op.LESS_THAN, etc.)
	public: void set_Operators(List<String> _v) const; // comparison operators (Op.LESS_THAN, etc.)

	public: static ComparisonChainNode New(List<ASTNode> operands, List<String> operators) {
		return ComparisonChainNode(std::make_shared<ComparisonChainNodeStorage>(operands, operators));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ComparisonChainNode

// Function call node (e.g., sqrt(x), max(a, b))
struct CallNode : public ASTNode {
	friend class CallNodeStorage;
	CallNode(std::shared_ptr<CallNodeStorage> stor);
	CallNode() : ASTNode() {}
	CallNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: CallNodeStorage* get() const;

	public: String& Function() const; // function name
	public: void set_Function(String _v) const; // function name
	public: List<ASTNode>& Arguments() const; // list of argument expressions
	public: void set_Arguments(List<ASTNode> _v) const; // list of argument expressions

	public: static CallNode New(String function, List<ASTNode> arguments) {
		return CallNode(std::make_shared<CallNodeStorage>(function, arguments));
	}

	public: static CallNode New(String function) {
		return CallNode(std::make_shared<CallNodeStorage>(function));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct CallNode

// Grouping node (e.g., parenthesized expression like "(x + y)")
// Useful for preserving structure for pretty-printing or code generation.
struct GroupNode : public ASTNode {
	friend class GroupNodeStorage;
	GroupNode(std::shared_ptr<GroupNodeStorage> stor);
	GroupNode() : ASTNode() {}
	GroupNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: GroupNodeStorage* get() const;

	public: ASTNode& Expression() const;
	public: void set_Expression(ASTNode _v) const;

	public: static GroupNode New(ASTNode expression) {
		return GroupNode(std::make_shared<GroupNodeStorage>(expression));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct GroupNode

// List literal node (e.g., [1, 2, 3])
struct ListNode : public ASTNode {
	friend class ListNodeStorage;
	ListNode(std::shared_ptr<ListNodeStorage> stor);
	ListNode() : ASTNode() {}
	ListNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ListNodeStorage* get() const;

	public: List<ASTNode>& Elements() const;
	public: void set_Elements(List<ASTNode> _v) const;

	public: static ListNode New(List<ASTNode> elements) {
		return ListNode(std::make_shared<ListNodeStorage>(elements));
	}

	public: static ListNode New() {
		return ListNode(std::make_shared<ListNodeStorage>());
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ListNode

// Map literal node (e.g., {"a": 1, "b": 2})
struct MapNode : public ASTNode {
	friend class MapNodeStorage;
	MapNode(std::shared_ptr<MapNodeStorage> stor);
	MapNode() : ASTNode() {}
	MapNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: MapNodeStorage* get() const;

	public: List<ASTNode>& Keys() const;
	public: void set_Keys(List<ASTNode> _v) const;
	public: List<ASTNode>& Values() const;
	public: void set_Values(List<ASTNode> _v) const;

	public: static MapNode New(List<ASTNode> keys, List<ASTNode> values) {
		return MapNode(std::make_shared<MapNodeStorage>(keys, values));
	}

	public: static MapNode New() {
		return MapNode(std::make_shared<MapNodeStorage>());
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct MapNode

// Index access node (e.g., list[0], map["key"])
struct IndexNode : public ASTNode {
	friend class IndexNodeStorage;
	IndexNode(std::shared_ptr<IndexNodeStorage> stor);
	IndexNode() : ASTNode() {}
	IndexNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: IndexNodeStorage* get() const;

	public: ASTNode& Target() const; // the list/map/string being indexed
	public: void set_Target(ASTNode _v) const; // the list/map/string being indexed
	public: ASTNode& Index() const; // the index expression
	public: void set_Index(ASTNode _v) const; // the index expression

	public: static IndexNode New(ASTNode target, ASTNode index) {
		return IndexNode(std::make_shared<IndexNodeStorage>(target, index));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct IndexNode

// Slice access node (e.g., list[1:3], str[2:])
struct SliceNode : public ASTNode {
	friend class SliceNodeStorage;
	SliceNode(std::shared_ptr<SliceNodeStorage> stor);
	SliceNode() : ASTNode() {}
	SliceNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: SliceNodeStorage* get() const;

	public: ASTNode& Target() const; // container being sliced
	public: void set_Target(ASTNode _v) const; // container being sliced
	public: ASTNode& StartIndex() const; // null if omitted (means 0)
	public: void set_StartIndex(ASTNode _v) const; // null if omitted (means 0)
	public: ASTNode& EndIndex() const; // null if omitted (means len)
	public: void set_EndIndex(ASTNode _v) const; // null if omitted (means len)

	public: static SliceNode New(ASTNode target, ASTNode startIndex, ASTNode endIndex) {
		return SliceNode(std::make_shared<SliceNodeStorage>(target, startIndex, endIndex));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct SliceNode

// Member access node (e.g., obj.field)
struct MemberNode : public ASTNode {
	friend class MemberNodeStorage;
	MemberNode(std::shared_ptr<MemberNodeStorage> stor);
	MemberNode() : ASTNode() {}
	MemberNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: MemberNodeStorage* get() const;

	public: ASTNode& Target() const; // the object being accessed
	public: void set_Target(ASTNode _v) const; // the object being accessed
	public: String& Member() const; // the member name
	public: void set_Member(String _v) const; // the member name

	public: static MemberNode New(ASTNode target, String member) {
		return MemberNode(std::make_shared<MemberNodeStorage>(target, member));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct MemberNode

// Method call node (e.g., obj.method(x, y))
// This is distinct from CallNode which handles simple function calls.
struct MethodCallNode : public ASTNode {
	friend class MethodCallNodeStorage;
	MethodCallNode(std::shared_ptr<MethodCallNodeStorage> stor);
	MethodCallNode() : ASTNode() {}
	MethodCallNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: MethodCallNodeStorage* get() const;

	public: ASTNode& Target() const; // the object whose method is being called
	public: void set_Target(ASTNode _v) const; // the object whose method is being called
	public: String& Method() const; // the method name
	public: void set_Method(String _v) const; // the method name
	public: List<ASTNode>& Arguments() const; // list of argument expressions
	public: void set_Arguments(List<ASTNode> _v) const; // list of argument expressions

	public: static MethodCallNode New(ASTNode target, String method, List<ASTNode> arguments) {
		return MethodCallNode(std::make_shared<MethodCallNodeStorage>(target, method, arguments));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct MethodCallNode

// Expression call node (e.g., funcs[0](10), getFunc()(x))
// Calls the result of an arbitrary expression, unlike CallNode which
// calls a named function.
struct ExprCallNode : public ASTNode {
	friend class ExprCallNodeStorage;
	ExprCallNode(std::shared_ptr<ExprCallNodeStorage> stor);
	ExprCallNode() : ASTNode() {}
	ExprCallNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ExprCallNodeStorage* get() const;

	public: ASTNode& Function() const; // expression that evaluates to a function
	public: void set_Function(ASTNode _v) const; // expression that evaluates to a function
	public: List<ASTNode>& Arguments() const; // list of argument expressions
	public: void set_Arguments(List<ASTNode> _v) const; // list of argument expressions

	public: static ExprCallNode New(ASTNode function, List<ASTNode> arguments) {
		return ExprCallNode(std::make_shared<ExprCallNodeStorage>(function, arguments));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ExprCallNode

// While loop node (e.g., while x < 10 ... end while)
struct WhileNode : public ASTNode {
	friend class WhileNodeStorage;
	WhileNode(std::shared_ptr<WhileNodeStorage> stor);
	WhileNode() : ASTNode() {}
	WhileNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: WhileNodeStorage* get() const;

	public: ASTNode& Condition() const; // the loop condition
	public: void set_Condition(ASTNode _v) const; // the loop condition
	public: List<ASTNode>& Body() const; // statements in the loop body
	public: void set_Body(List<ASTNode> _v) const; // statements in the loop body

	public: static WhileNode New(ASTNode condition, List<ASTNode> body) {
		return WhileNode(std::make_shared<WhileNodeStorage>(condition, body));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct WhileNode

// If statement node (e.g., if x > 0 then ... else ... end if)
// Handles both block and single-line forms; else-if chains are represented
// by an IfNode in the ElseBody.
struct IfNode : public ASTNode {
	friend class IfNodeStorage;
	IfNode(std::shared_ptr<IfNodeStorage> stor);
	IfNode() : ASTNode() {}
	IfNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: IfNodeStorage* get() const;

	public: ASTNode& Condition() const; // the test expression
	public: void set_Condition(ASTNode _v) const; // the test expression
	public: List<ASTNode>& ThenBody() const; // statements if condition is true
	public: void set_ThenBody(List<ASTNode> _v) const; // statements if condition is true
	public: List<ASTNode>& ElseBody() const; // statements if condition is false (may contain IfNode for else-if)
	public: void set_ElseBody(List<ASTNode> _v) const; // statements if condition is false (may contain IfNode for else-if)

	public: static IfNode New(ASTNode condition, List<ASTNode> thenBody, List<ASTNode> elseBody) {
		return IfNode(std::make_shared<IfNodeStorage>(condition, thenBody, elseBody));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct IfNode

// For loop node (e.g., for i in [1,2,3] ... end for)
struct ForNode : public ASTNode {
	friend class ForNodeStorage;
	ForNode(std::shared_ptr<ForNodeStorage> stor);
	ForNode() : ASTNode() {}
	ForNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ForNodeStorage* get() const;

	public: String& Variable() const; // the loop variable name
	public: void set_Variable(String _v) const; // the loop variable name
	public: ASTNode& Iterable() const; // the expression to iterate over
	public: void set_Iterable(ASTNode _v) const; // the expression to iterate over
	public: List<ASTNode>& Body() const; // statements in the loop body
	public: void set_Body(List<ASTNode> _v) const; // statements in the loop body

	public: static ForNode New(String variable, ASTNode iterable, List<ASTNode> body) {
		return ForNode(std::make_shared<ForNodeStorage>(variable, iterable, body));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ForNode

// Break statement node - exits the innermost loop
struct BreakNode : public ASTNode {
	friend class BreakNodeStorage;
	BreakNode(std::shared_ptr<BreakNodeStorage> stor);
	BreakNode() : ASTNode() {}
	BreakNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: BreakNodeStorage* get() const;

	public: static BreakNode New() {
		return BreakNode(std::make_shared<BreakNodeStorage>());
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct BreakNode

// Continue statement node - skips to next iteration of innermost loop
struct ContinueNode : public ASTNode {
	friend class ContinueNodeStorage;
	ContinueNode(std::shared_ptr<ContinueNodeStorage> stor);
	ContinueNode() : ASTNode() {}
	ContinueNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ContinueNodeStorage* get() const;

	public: static ContinueNode New() {
		return ContinueNode(std::make_shared<ContinueNodeStorage>());
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ContinueNode

// Function definition expression (e.g., function(x, y) ... end function)
struct FunctionNode : public ASTNode {
	friend class FunctionNodeStorage;
	FunctionNode(std::shared_ptr<FunctionNodeStorage> stor);
	FunctionNode() : ASTNode() {}
	FunctionNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: FunctionNodeStorage* get() const;

	public: List<String>& ParamNames() const; // parameter names
	public: void set_ParamNames(List<String> _v) const; // parameter names
	public: List<ASTNode>& ParamDefaults() const; // default value expressions (null = no explicit default)
	public: void set_ParamDefaults(List<ASTNode> _v) const; // default value expressions (null = no explicit default)
	public: List<ASTNode>& Body() const; // statements in the function body
	public: void set_Body(List<ASTNode> _v) const; // statements in the function body

	public: static FunctionNode New(List<String> paramNames, List<ASTNode> paramDefaults, List<ASTNode> body) {
		return FunctionNode(std::make_shared<FunctionNodeStorage>(paramNames, paramDefaults, body));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct FunctionNode

// Self keyword node — refers to the receiver in a method call
struct SelfNode : public ASTNode {
	friend class SelfNodeStorage;
	SelfNode(std::shared_ptr<SelfNodeStorage> stor);
	SelfNode() : ASTNode() {}
	SelfNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: SelfNodeStorage* get() const;

	public: static SelfNode New() {
		return SelfNode(std::make_shared<SelfNodeStorage>());
	}
	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }
	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }
	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct SelfNode

// Super keyword node — refers to the __isa parent of the map where the method was found
struct SuperNode : public ASTNode {
	friend class SuperNodeStorage;
	SuperNode(std::shared_ptr<SuperNodeStorage> stor);
	SuperNode() : ASTNode() {}
	SuperNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: SuperNodeStorage* get() const;

	public: static SuperNode New() {
		return SuperNode(std::make_shared<SuperNodeStorage>());
	}
	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }
	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }
	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct SuperNode

// Scope keyword node — returns a VarMap for locals, outer, or globals
struct ScopeNode : public ASTNode {
	friend class ScopeNodeStorage;
	ScopeNode(std::shared_ptr<ScopeNodeStorage> stor);
	ScopeNode() : ASTNode() {}
	ScopeNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ScopeNodeStorage* get() const;

	public: ScopeType Scope() const;
	public: void set_Scope(ScopeType _v) const;
	public: static ScopeNode New(ScopeType scope) {
		return ScopeNode(std::make_shared<ScopeNodeStorage>(scope));
	}
	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }
	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }
	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ScopeNode

// Return statement node (e.g., return x + 1)
struct ReturnNode : public ASTNode {
	friend class ReturnNodeStorage;
	ReturnNode(std::shared_ptr<ReturnNodeStorage> stor);
	ReturnNode() : ASTNode() {}
	ReturnNode(std::nullptr_t) : ASTNode(nullptr) {}
	private: ReturnNodeStorage* get() const;

	public: ASTNode& Value() const; // expression to return (null for bare return)
	public: void set_Value(ASTNode _v) const; // expression to return (null for bare return)

	public: static ReturnNode New(ASTNode value) {
		return ReturnNode(std::make_shared<ReturnNodeStorage>(value));
	}

	public: Boolean IsStatement() const { return get()->IsStatement(); }

	public: String ToStr() const { return get()->ToStr(); }

	public: ASTNode Simplify() const { return get()->Simplify(); }

	public: Boolean MayReadVar(String varName) const { return get()->MayReadVar(varName); }

	public: Int32 Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }
}; // end of struct ReturnNode

// INLINE METHODS

inline ASTNodeStorage* ASTNode::get() const { return static_cast<ASTNodeStorage*>(storage.get()); }
inline Int32 ASTNode::Line() const { return get()->Line; } // source line number (set by parser)
inline void ASTNode::set_Line(Int32 _v) const { get()->Line = _v; } // source line number (set by parser)
inline String ASTNode::ToStr() const { return get()->ToStr(); }
inline ASTNode ASTNode::Simplify() const { return get()->Simplify(); }
inline Boolean ASTNode::MayReadVar(String varName) const { return get()->MayReadVar(varName); }
inline Boolean ASTNode::IsStatement() const { return get()->IsStatement(); }
inline ASTNode ASTNode::CopyLine(ASTNode result) const { return get()->CopyLine(result); }
inline Int32 ASTNode::Accept(IASTVisitor& visitor) const { return get()->Accept(visitor); }

inline NumberNode::NumberNode(std::shared_ptr<NumberNodeStorage> stor) : ASTNode(stor) {}
inline NumberNodeStorage* NumberNode::get() const { return static_cast<NumberNodeStorage*>(storage.get()); }
inline Double NumberNode::Value() const { return get()->Value; }
inline void NumberNode::set_Value(Double _v) const { get()->Value = _v; }

inline StringNode::StringNode(std::shared_ptr<StringNodeStorage> stor) : ASTNode(stor) {}
inline StringNodeStorage* StringNode::get() const { return static_cast<StringNodeStorage*>(storage.get()); }
inline String& StringNode::Value() const { return get()->Value; }
inline void StringNode::set_Value(String _v) const { get()->Value = _v; }

inline IdentifierNode::IdentifierNode(std::shared_ptr<IdentifierNodeStorage> stor) : ASTNode(stor) {}
inline IdentifierNodeStorage* IdentifierNode::get() const { return static_cast<IdentifierNodeStorage*>(storage.get()); }
inline String& IdentifierNode::Name() const { return get()->Name; }
inline void IdentifierNode::set_Name(String _v) const { get()->Name = _v; }

inline AssignmentNode::AssignmentNode(std::shared_ptr<AssignmentNodeStorage> stor) : ASTNode(stor) {}
inline AssignmentNodeStorage* AssignmentNode::get() const { return static_cast<AssignmentNodeStorage*>(storage.get()); }
inline String& AssignmentNode::Variable() const { return get()->Variable; } // variable name being assigned to
inline void AssignmentNode::set_Variable(String _v) const { get()->Variable = _v; } // variable name being assigned to
inline ASTNode& AssignmentNode::Value() const { return get()->Value; } // expression being assigned
inline void AssignmentNode::set_Value(ASTNode _v) const { get()->Value = _v; } // expression being assigned

inline IndexedAssignmentNode::IndexedAssignmentNode(std::shared_ptr<IndexedAssignmentNodeStorage> stor) : ASTNode(stor) {}
inline IndexedAssignmentNodeStorage* IndexedAssignmentNode::get() const { return static_cast<IndexedAssignmentNodeStorage*>(storage.get()); }
inline ASTNode& IndexedAssignmentNode::Target() const { return get()->Target; } // the container (list/map) being assigned into
inline void IndexedAssignmentNode::set_Target(ASTNode _v) const { get()->Target = _v; } // the container (list/map) being assigned into
inline ASTNode& IndexedAssignmentNode::Index() const { return get()->Index; } // the index/key expression
inline void IndexedAssignmentNode::set_Index(ASTNode _v) const { get()->Index = _v; } // the index/key expression
inline ASTNode& IndexedAssignmentNode::Value() const { return get()->Value; } // the value being assigned (for compound assignment, just the RHS)
inline void IndexedAssignmentNode::set_Value(ASTNode _v) const { get()->Value = _v; } // the value being assigned (for compound assignment, just the RHS)
inline String& IndexedAssignmentNode::LHSName() const { return get()->LHSName; } // human-readable LHS (e.g. "foo.bar"), used for function naming
inline void IndexedAssignmentNode::set_LHSName(String _v) const { get()->LHSName = _v; } // human-readable LHS (e.g. "foo.bar"), used for function naming
inline String& IndexedAssignmentNode::CompoundOp() const { return get()->CompoundOp; } // Op.PLUS etc. for `+=` and friends; null for plain `=`
inline void IndexedAssignmentNode::set_CompoundOp(String _v) const { get()->CompoundOp = _v; } // Op.PLUS etc. for `+=` and friends; null for plain `=`
inline Boolean IndexedAssignmentNode::IsDotAccess() const { return get()->IsDotAccess; } // LHS was written `foo.bar` (so a compound read calls a getter)
inline void IndexedAssignmentNode::set_IsDotAccess(Boolean _v) const { get()->IsDotAccess = _v; } // LHS was written `foo.bar` (so a compound read calls a getter)

inline UnaryOpNode::UnaryOpNode(std::shared_ptr<UnaryOpNodeStorage> stor) : ASTNode(stor) {}
inline UnaryOpNodeStorage* UnaryOpNode::get() const { return static_cast<UnaryOpNodeStorage*>(storage.get()); }
inline String& UnaryOpNode::Op() const { return get()->Op; } // Op.MINUS, Op.NOT, etc.
inline void UnaryOpNode::set_Op(String _v) const { get()->Op = _v; } // Op.MINUS, Op.NOT, etc.
inline ASTNode& UnaryOpNode::Operand() const { return get()->Operand; } // the expression being operated on
inline void UnaryOpNode::set_Operand(ASTNode _v) const { get()->Operand = _v; } // the expression being operated on

inline BinaryOpNode::BinaryOpNode(std::shared_ptr<BinaryOpNodeStorage> stor) : ASTNode(stor) {}
inline BinaryOpNodeStorage* BinaryOpNode::get() const { return static_cast<BinaryOpNodeStorage*>(storage.get()); }
inline String& BinaryOpNode::Op() const { return get()->Op; } // Op.PLUS, etc.
inline void BinaryOpNode::set_Op(String _v) const { get()->Op = _v; } // Op.PLUS, etc.
inline ASTNode& BinaryOpNode::Left() const { return get()->Left; } // left operand
inline void BinaryOpNode::set_Left(ASTNode _v) const { get()->Left = _v; } // left operand
inline ASTNode& BinaryOpNode::Right() const { return get()->Right; } // right operand
inline void BinaryOpNode::set_Right(ASTNode _v) const { get()->Right = _v; } // right operand

inline ComparisonChainNode::ComparisonChainNode(std::shared_ptr<ComparisonChainNodeStorage> stor) : ASTNode(stor) {}
inline ComparisonChainNodeStorage* ComparisonChainNode::get() const { return static_cast<ComparisonChainNodeStorage*>(storage.get()); }
inline List<ASTNode>& ComparisonChainNode::Operands() const { return get()->Operands; } // N+1 operands for N operators
inline void ComparisonChainNode::set_Operands(List<ASTNode> _v) const { get()->Operands = _v; } // N+1 operands for N operators
inline List<String>& ComparisonChainNode::Operators() const { return get()->Operators; } // comparison operators (Op.LESS_THAN, etc.)
inline void ComparisonChainNode::set_Operators(List<String> _v) const { get()->Operators = _v; } // comparison operators (Op.LESS_THAN, etc.)

inline CallNode::CallNode(std::shared_ptr<CallNodeStorage> stor) : ASTNode(stor) {}
inline CallNodeStorage* CallNode::get() const { return static_cast<CallNodeStorage*>(storage.get()); }
inline String& CallNode::Function() const { return get()->Function; } // function name
inline void CallNode::set_Function(String _v) const { get()->Function = _v; } // function name
inline List<ASTNode>& CallNode::Arguments() const { return get()->Arguments; } // list of argument expressions
inline void CallNode::set_Arguments(List<ASTNode> _v) const { get()->Arguments = _v; } // list of argument expressions

inline GroupNode::GroupNode(std::shared_ptr<GroupNodeStorage> stor) : ASTNode(stor) {}
inline GroupNodeStorage* GroupNode::get() const { return static_cast<GroupNodeStorage*>(storage.get()); }
inline ASTNode& GroupNode::Expression() const { return get()->Expression; }
inline void GroupNode::set_Expression(ASTNode _v) const { get()->Expression = _v; }

inline ListNode::ListNode(std::shared_ptr<ListNodeStorage> stor) : ASTNode(stor) {}
inline ListNodeStorage* ListNode::get() const { return static_cast<ListNodeStorage*>(storage.get()); }
inline List<ASTNode>& ListNode::Elements() const { return get()->Elements; }
inline void ListNode::set_Elements(List<ASTNode> _v) const { get()->Elements = _v; }

inline MapNode::MapNode(std::shared_ptr<MapNodeStorage> stor) : ASTNode(stor) {}
inline MapNodeStorage* MapNode::get() const { return static_cast<MapNodeStorage*>(storage.get()); }
inline List<ASTNode>& MapNode::Keys() const { return get()->Keys; }
inline void MapNode::set_Keys(List<ASTNode> _v) const { get()->Keys = _v; }
inline List<ASTNode>& MapNode::Values() const { return get()->Values; }
inline void MapNode::set_Values(List<ASTNode> _v) const { get()->Values = _v; }

inline IndexNode::IndexNode(std::shared_ptr<IndexNodeStorage> stor) : ASTNode(stor) {}
inline IndexNodeStorage* IndexNode::get() const { return static_cast<IndexNodeStorage*>(storage.get()); }
inline ASTNode& IndexNode::Target() const { return get()->Target; } // the list/map/string being indexed
inline void IndexNode::set_Target(ASTNode _v) const { get()->Target = _v; } // the list/map/string being indexed
inline ASTNode& IndexNode::Index() const { return get()->Index; } // the index expression
inline void IndexNode::set_Index(ASTNode _v) const { get()->Index = _v; } // the index expression

inline SliceNode::SliceNode(std::shared_ptr<SliceNodeStorage> stor) : ASTNode(stor) {}
inline SliceNodeStorage* SliceNode::get() const { return static_cast<SliceNodeStorage*>(storage.get()); }
inline ASTNode& SliceNode::Target() const { return get()->Target; } // container being sliced
inline void SliceNode::set_Target(ASTNode _v) const { get()->Target = _v; } // container being sliced
inline ASTNode& SliceNode::StartIndex() const { return get()->StartIndex; } // null if omitted (means 0)
inline void SliceNode::set_StartIndex(ASTNode _v) const { get()->StartIndex = _v; } // null if omitted (means 0)
inline ASTNode& SliceNode::EndIndex() const { return get()->EndIndex; } // null if omitted (means len)
inline void SliceNode::set_EndIndex(ASTNode _v) const { get()->EndIndex = _v; } // null if omitted (means len)

inline MemberNode::MemberNode(std::shared_ptr<MemberNodeStorage> stor) : ASTNode(stor) {}
inline MemberNodeStorage* MemberNode::get() const { return static_cast<MemberNodeStorage*>(storage.get()); }
inline ASTNode& MemberNode::Target() const { return get()->Target; } // the object being accessed
inline void MemberNode::set_Target(ASTNode _v) const { get()->Target = _v; } // the object being accessed
inline String& MemberNode::Member() const { return get()->Member; } // the member name
inline void MemberNode::set_Member(String _v) const { get()->Member = _v; } // the member name

inline MethodCallNode::MethodCallNode(std::shared_ptr<MethodCallNodeStorage> stor) : ASTNode(stor) {}
inline MethodCallNodeStorage* MethodCallNode::get() const { return static_cast<MethodCallNodeStorage*>(storage.get()); }
inline ASTNode& MethodCallNode::Target() const { return get()->Target; } // the object whose method is being called
inline void MethodCallNode::set_Target(ASTNode _v) const { get()->Target = _v; } // the object whose method is being called
inline String& MethodCallNode::Method() const { return get()->Method; } // the method name
inline void MethodCallNode::set_Method(String _v) const { get()->Method = _v; } // the method name
inline List<ASTNode>& MethodCallNode::Arguments() const { return get()->Arguments; } // list of argument expressions
inline void MethodCallNode::set_Arguments(List<ASTNode> _v) const { get()->Arguments = _v; } // list of argument expressions

inline ExprCallNode::ExprCallNode(std::shared_ptr<ExprCallNodeStorage> stor) : ASTNode(stor) {}
inline ExprCallNodeStorage* ExprCallNode::get() const { return static_cast<ExprCallNodeStorage*>(storage.get()); }
inline ASTNode& ExprCallNode::Function() const { return get()->Function; } // expression that evaluates to a function
inline void ExprCallNode::set_Function(ASTNode _v) const { get()->Function = _v; } // expression that evaluates to a function
inline List<ASTNode>& ExprCallNode::Arguments() const { return get()->Arguments; } // list of argument expressions
inline void ExprCallNode::set_Arguments(List<ASTNode> _v) const { get()->Arguments = _v; } // list of argument expressions

inline WhileNode::WhileNode(std::shared_ptr<WhileNodeStorage> stor) : ASTNode(stor) {}
inline WhileNodeStorage* WhileNode::get() const { return static_cast<WhileNodeStorage*>(storage.get()); }
inline ASTNode& WhileNode::Condition() const { return get()->Condition; } // the loop condition
inline void WhileNode::set_Condition(ASTNode _v) const { get()->Condition = _v; } // the loop condition
inline List<ASTNode>& WhileNode::Body() const { return get()->Body; } // statements in the loop body
inline void WhileNode::set_Body(List<ASTNode> _v) const { get()->Body = _v; } // statements in the loop body

inline IfNode::IfNode(std::shared_ptr<IfNodeStorage> stor) : ASTNode(stor) {}
inline IfNodeStorage* IfNode::get() const { return static_cast<IfNodeStorage*>(storage.get()); }
inline ASTNode& IfNode::Condition() const { return get()->Condition; } // the test expression
inline void IfNode::set_Condition(ASTNode _v) const { get()->Condition = _v; } // the test expression
inline List<ASTNode>& IfNode::ThenBody() const { return get()->ThenBody; } // statements if condition is true
inline void IfNode::set_ThenBody(List<ASTNode> _v) const { get()->ThenBody = _v; } // statements if condition is true
inline List<ASTNode>& IfNode::ElseBody() const { return get()->ElseBody; } // statements if condition is false (may contain IfNode for else-if)
inline void IfNode::set_ElseBody(List<ASTNode> _v) const { get()->ElseBody = _v; } // statements if condition is false (may contain IfNode for else-if)

inline ForNode::ForNode(std::shared_ptr<ForNodeStorage> stor) : ASTNode(stor) {}
inline ForNodeStorage* ForNode::get() const { return static_cast<ForNodeStorage*>(storage.get()); }
inline String& ForNode::Variable() const { return get()->Variable; } // the loop variable name
inline void ForNode::set_Variable(String _v) const { get()->Variable = _v; } // the loop variable name
inline ASTNode& ForNode::Iterable() const { return get()->Iterable; } // the expression to iterate over
inline void ForNode::set_Iterable(ASTNode _v) const { get()->Iterable = _v; } // the expression to iterate over
inline List<ASTNode>& ForNode::Body() const { return get()->Body; } // statements in the loop body
inline void ForNode::set_Body(List<ASTNode> _v) const { get()->Body = _v; } // statements in the loop body

inline BreakNode::BreakNode(std::shared_ptr<BreakNodeStorage> stor) : ASTNode(stor) {}
inline BreakNodeStorage* BreakNode::get() const { return static_cast<BreakNodeStorage*>(storage.get()); }

inline ContinueNode::ContinueNode(std::shared_ptr<ContinueNodeStorage> stor) : ASTNode(stor) {}
inline ContinueNodeStorage* ContinueNode::get() const { return static_cast<ContinueNodeStorage*>(storage.get()); }

inline FunctionNode::FunctionNode(std::shared_ptr<FunctionNodeStorage> stor) : ASTNode(stor) {}
inline FunctionNodeStorage* FunctionNode::get() const { return static_cast<FunctionNodeStorage*>(storage.get()); }
inline List<String>& FunctionNode::ParamNames() const { return get()->ParamNames; } // parameter names
inline void FunctionNode::set_ParamNames(List<String> _v) const { get()->ParamNames = _v; } // parameter names
inline List<ASTNode>& FunctionNode::ParamDefaults() const { return get()->ParamDefaults; } // default value expressions (null = no explicit default)
inline void FunctionNode::set_ParamDefaults(List<ASTNode> _v) const { get()->ParamDefaults = _v; } // default value expressions (null = no explicit default)
inline List<ASTNode>& FunctionNode::Body() const { return get()->Body; } // statements in the function body
inline void FunctionNode::set_Body(List<ASTNode> _v) const { get()->Body = _v; } // statements in the function body

inline SelfNode::SelfNode(std::shared_ptr<SelfNodeStorage> stor) : ASTNode(stor) {}
inline SelfNodeStorage* SelfNode::get() const { return static_cast<SelfNodeStorage*>(storage.get()); }

inline SuperNode::SuperNode(std::shared_ptr<SuperNodeStorage> stor) : ASTNode(stor) {}
inline SuperNodeStorage* SuperNode::get() const { return static_cast<SuperNodeStorage*>(storage.get()); }

inline ScopeNode::ScopeNode(std::shared_ptr<ScopeNodeStorage> stor) : ASTNode(stor) {}
inline ScopeNodeStorage* ScopeNode::get() const { return static_cast<ScopeNodeStorage*>(storage.get()); }
inline ScopeType ScopeNode::Scope() const { return get()->Scope; }
inline void ScopeNode::set_Scope(ScopeType _v) const { get()->Scope = _v; }

inline ReturnNode::ReturnNode(std::shared_ptr<ReturnNodeStorage> stor) : ASTNode(stor) {}
inline ReturnNodeStorage* ReturnNode::get() const { return static_cast<ReturnNodeStorage*>(storage.get()); }
inline ASTNode& ReturnNode::Value() const { return get()->Value; } // expression to return (null for bare return)
inline void ReturnNode::set_Value(ASTNode _v) const { get()->Value = _v; } // expression to return (null for bare return)

} // end of namespace MiniScript
