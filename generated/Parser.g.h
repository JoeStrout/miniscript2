// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Parser.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// Parser.cs - Pratt parser for MiniScript
// Uses parselets to handle operator precedence and associativity.
// Structure follows the grammar in miniscript.g4:
//   program : (eol | statement)* EOF
//   statement : simpleStatement eol
//   simpleStatement : callStatement | assignmentStatement | expressionStatement
//   callStatement : expression '(' argList ')' | expression argList
//   expressionStatement : expression

#include "LangConstants.g.h"
#include "Lexer.g.h"
#include "Parselet.g.h"
#include "ErrorTypes.g.h"

namespace MiniScript {

// DECLARATIONS

class ParserStorage : public std::enable_shared_from_this<ParserStorage>, public IParser {
	friend struct Parser;
	private: Lexer _lexer;
	private: Token _current;
	private: TokenType _previousType;
	private: Boolean _needMoreInput;
	public: Value Error;
	public: String FileName; // source file name, for error locations ("" if unnamed)
	private: Dictionary<TokenType, PrefixParselet> _prefixParselets;
	private: Dictionary<TokenType, InfixParselet> _infixParselets;

	// Parselet tables - indexed by TokenType

	public: ParserStorage();

	// Register all parselets
	private: void RegisterParselets();

	private: void RegisterPrefix(TokenType type, PrefixParselet parselet);

	private: void RegisterInfix(TokenType type, InfixParselet parselet);

	// Initialize the parser with source code from an unnamed source (a REPL
	// line, or a top-level script whose file name we don't track).
	public: void Init(String source);

	// Initialize the parser with source code and the name of the file it came
	// from, so parse errors can report their location as "{file} line {N}".
	public: void Init(String source, String fileName);

	// 
	// Return whether the parser ran out of input in the middle of an open
	// block (if/while/for/function).  Only meaningful when there are no
	// errors -- a genuine syntax error takes precedence.
	// 
	public: Boolean NeedMoreInput();

	// Turn a "needs more input" state into an error, for callers that have no
	// more input coming.  A script file (or a -c chunk) ends where it ends, so
	// an unfinished construct there is a syntax error; only the REPL, which can
	// ask for the next line, should treat incompleteness as normal.  Note the
	// parser deliberately suppresses the usual error in this state (see
	// `_needMoreInput` in ParsePrefix), so without this the tail of the source
	// is silently dropped.  No-op unless the parser is actually incomplete.
	public: void RequireComplete();

	// Advance to the next token, skipping comments and line continuations.
	// A line continuation is an EOL that follows a token which naturally
	// expects more input (comma, open bracket/paren/brace, binary operator).
	private: void Advance();

	// Return true if the given token type allows a line continuation after it.
	// That is, an EOL following this token should be silently ignored.
	private: static Boolean AllowsLineContinuation(TokenType type);

	// Check if the given token type is any assignment operator (= += -= *= /= %= ^=)
	private: Boolean IsAssignOp(TokenType type);

	// Return the binary Op string for a compound assignment token, or null for plain ASSIGN
	private: String CompoundAssignOp(TokenType type);

	// Parse the rest of an indexed or member assignment, with the current token
	// being '=' or a compound operator like '+='.  Compound assignment is not
	// expanded here into `a[i] = a[i] + v`; the node carries the operator, so
	// that the code generator can evaluate the target and index only once.
	private: ASTNode ParseIndexedAssignment(ASTNode target, ASTNode index, Boolean isDotAccess, String lhsName);

	// Check if current token matches the given type (without consuming)
	public: Boolean Check(TokenType type);

	// Check if current token matches and consume it if so
	public: Boolean Match(TokenType type);

	// Consume the current token (used by parselets)
	public: Token Consume();

	// Expect a specific token type, report error if not found
	public: Token Expect(TokenType type, String errorMessage);

	// Get the precedence of the infix parselet for the current token.
	// callStatementAllowed says whether the expression being parsed could turn
	// out to be the target of a no-parens call statement -- the same condition
	// that lets AtCallArgument below take what follows as an argument list.
	private: Precedence GetPrecedence(Boolean callStatementAllowed);

	// Check if a token type can start an expression
	public: Boolean CanStartExpression(TokenType type);

	// Check whether the current token can begin the argument list of a call
	// statement written without parentheses, as in `print 42`.
	// Whitespace before the token is required when the token could also
	// continue the expression, so that `list[0]` reads as an index rather than
	// a call taking a list argument.  Other tokens need no whitespace, so
	// `print"hi"` works as in MiniScript 1.x.  A plain MINUS is excluded,
	// because `f - 5` is a subtraction; the call form `f -5` yields a
	// STRONG_NEGATE instead (see notes/UNARY_MINUS_QUIRK.md).
	private: Boolean AtCallArgument();

	// Parse an expression with the given minimum precedence (Pratt parser core)
	public: ASTNode ParseExpression(Precedence minPrecedence);

	// Parse an expression, saying whether a no-parens call statement could be
	// built from it.  That is true only for the outermost expression of a
	// statement -- never for an argument, an assignment's right-hand side, a
	// condition, or anything inside brackets, all of which recurse through
	// ParseExpression above and so pass false.
	private: ASTNode ParseExpressionAt(Precedence minPrecedence, Boolean callStatementAllowed);

	// Parse an expression (convenience method with default precedence)
	public: ASTNode ParseExpression();

	// Continue parsing an expression given a starting left operand.
	// Used when we've already consumed a token (like an identifier) and need
	// to continue with any infix operators that follow.  This is only ever
	// reached from ParseSimpleStatement, so a call statement is allowed here.
	private: ASTNode ParseExpressionFrom(ASTNode left);

	// Parse a simple statement (grammar: simpleStatement)
	// Handles: callStatement, assignmentStatement, breakStatement, continueStatement, expressionStatement
	private: ASTNode ParseSimpleStatement();

	// Check if current token is a block terminator
	private: Boolean IsBlockTerminator(TokenType t1, TokenType t2);

	// Parse a block of statements until we hit a terminator token.
	// Used for block bodies in while, if, for, function, etc.
	// Terminators are not consumed.
	private: List<ASTNode> ParseBlock(TokenType terminator1, TokenType terminator2);

	// Require "end <keyword>" and consume it, reporting error if not found
	private: void RequireEndKeyword(TokenType keyword, String keywordName);

	// Parse an if statement: IF already consumed
	// Handles both block form and single-line form
	private: ASTNode ParseIfStatement();

	// Parse else/else-if clause for block if statements
	// Returns the else body (which may contain a nested IfNode for else-if).
	// Sets `ateEnd` when the clause was an `else if`, whose nested if has
	// already consumed the `end if` that closes this if as well.
	private: List<ASTNode> ParseElseClause(Boolean* ateEnd);

	// Parse a statement that can appear in single-line if context
	// This includes simple statements, nested if statements, and return
	// (but not, for example, for/while loops, which are invalid
	// in the context of a single-line `if`).
	private: ASTNode ParseSingleLineStatement();

	// Parse single-line if body (after "if condition then ")
	private: ASTNode ParseSingleLineIfBody(ASTNode condition);

	// Parse a while statement: WHILE already consumed
	private: ASTNode ParseWhileStatement();

	// Parse a for statement: FOR already consumed
	// Syntax: for <identifier> in <expression> <EOL> <body> end for
	private: ASTNode ParseForStatement();

	// Parse a function expression: FUNCTION already consumed
	// Syntax: function(param1, param2, ...) <body> end function
	// The parentheses are optional for no-parameter functions.
	// funcLine is the line of the `function` keyword itself, which becomes the
	// node's Line and, through it, the FuncDef's SourceLoc.  ParseStatement only
	// stamps Line on a statement's root node, and a function expression is
	// usually the right-hand side of an assignment, so it must be set here.
	private: ASTNode ParseFunctionExpression(Int32 funcLine);

	// Parse a statement (handles both simple statements and block statements)
	public: ASTNode ParseStatement();

	// Parse a program (grammar: program : (eol | statement)* EOF)
	// Returns a list of statement AST nodes
	public: List<ASTNode> ParseProgram();

	// Parse the next top-level statement of a program, with the end of line
	// that must follow it, and skip any blank lines after that; so on return,
	// the parser is at the next statement's first token, or at the end of input.
	// Returns null if there was no statement.  This is ParseProgram one step at
	// a time, for a caller that compiles each statement as it goes (CompileJob).
	public: ASTNode ParseTopLevelStatement();

	// Return whether the parser has reached the end of its input.
	public: Boolean AtEnd();

	// Return the source line number of the token the parser is looking at.
	public: Int32 CurrentLine();

	// Parse a complete source string (convenience method)
	// For single expressions/statements, returns the AST node
	public: ASTNode Parse(String source);

	// Describe a token for use in error messages, matching MiniScript 1.x format
	private: String TokenDescription(Token tok);

	// Format an error in the 1.x style: "got X where Y is required"
	private: String GotExpected(String expected);

	// Report an error.  Only the first error is kept.
	public: void ReportError(String message);

	// Check if any errors occurred
	public: Boolean HadError();
}; // end of class ParserStorage

// Parser: the main parsing engine.
// Uses a Pratt parser algorithm with parselets to handle operator precedence.
struct Parser : public IParser {
	friend class ParserStorage;
	protected: std::shared_ptr<ParserStorage> storage;
  public:
	Parser(std::shared_ptr<ParserStorage> stor) : storage(stor) {}
	Parser() : storage(nullptr) {}
	Parser(std::nullptr_t) : storage(nullptr) {}
	friend bool IsNull(const Parser& inst) { return inst.storage == nullptr; }
	private: ParserStorage* get() const;

	private: Lexer _lexer();
	private: void set__lexer(Lexer _v);
	private: Token _current();
	private: void set__current(Token _v);
	private: TokenType _previousType();
	private: void set__previousType(TokenType _v);
	private: Boolean _needMoreInput();
	private: void set__needMoreInput(Boolean _v);
	public: Value Error();
	public: void set_Error(Value _v);
	public: String& FileName(); // source file name, for error locations ("" if unnamed)
	public: void set_FileName(String _v); // source file name, for error locations ("" if unnamed)
	private: Dictionary<TokenType, PrefixParselet>& _prefixParselets();
	private: void set__prefixParselets(Dictionary<TokenType, PrefixParselet> _v);
	private: Dictionary<TokenType, InfixParselet>& _infixParselets();
	private: void set__infixParselets(Dictionary<TokenType, InfixParselet> _v);

	// Parselet tables - indexed by TokenType

	public: static Parser New() {
		return Parser(std::make_shared<ParserStorage>());
	}

	// Register all parselets
	private: inline void RegisterParselets();

	private: inline void RegisterPrefix(TokenType type, PrefixParselet parselet);

	private: inline void RegisterInfix(TokenType type, InfixParselet parselet);

	// Initialize the parser with source code from an unnamed source (a REPL
	// line, or a top-level script whose file name we don't track).
	public: inline void Init(String source);

	// Initialize the parser with source code and the name of the file it came
	// from, so parse errors can report their location as "{file} line {N}".
	public: inline void Init(String source, String fileName);

	// 
	// Return whether the parser ran out of input in the middle of an open
	// block (if/while/for/function).  Only meaningful when there are no
	// errors -- a genuine syntax error takes precedence.
	// 
	public: inline Boolean NeedMoreInput();

	// Turn a "needs more input" state into an error, for callers that have no
	// more input coming.  A script file (or a -c chunk) ends where it ends, so
	// an unfinished construct there is a syntax error; only the REPL, which can
	// ask for the next line, should treat incompleteness as normal.  Note the
	// parser deliberately suppresses the usual error in this state (see
	// `_needMoreInput` in ParsePrefix), so without this the tail of the source
	// is silently dropped.  No-op unless the parser is actually incomplete.
	public: inline void RequireComplete();

	// Advance to the next token, skipping comments and line continuations.
	// A line continuation is an EOL that follows a token which naturally
	// expects more input (comma, open bracket/paren/brace, binary operator).
	private: inline void Advance();

	// Return true if the given token type allows a line continuation after it.
	// That is, an EOL following this token should be silently ignored.
	private: static Boolean AllowsLineContinuation(TokenType type) { return ParserStorage::AllowsLineContinuation(type); }

	// Check if the given token type is any assignment operator (= += -= *= /= %= ^=)
	private: inline Boolean IsAssignOp(TokenType type);

	// Return the binary Op string for a compound assignment token, or null for plain ASSIGN
	private: inline String CompoundAssignOp(TokenType type);

	// Parse the rest of an indexed or member assignment, with the current token
	// being '=' or a compound operator like '+='.  Compound assignment is not
	// expanded here into `a[i] = a[i] + v`; the node carries the operator, so
	// that the code generator can evaluate the target and index only once.
	private: inline ASTNode ParseIndexedAssignment(ASTNode target, ASTNode index, Boolean isDotAccess, String lhsName);

	// Check if current token matches the given type (without consuming)
	public: inline Boolean Check(TokenType type);

	// Check if current token matches and consume it if so
	public: inline Boolean Match(TokenType type);

	// Consume the current token (used by parselets)
	public: inline Token Consume();

	// Expect a specific token type, report error if not found
	public: inline Token Expect(TokenType type, String errorMessage);

	// Get the precedence of the infix parselet for the current token.
	// callStatementAllowed says whether the expression being parsed could turn
	// out to be the target of a no-parens call statement -- the same condition
	// that lets AtCallArgument below take what follows as an argument list.
	private: inline Precedence GetPrecedence(Boolean callStatementAllowed);

	// Check if a token type can start an expression
	public: inline Boolean CanStartExpression(TokenType type);

	// Check whether the current token can begin the argument list of a call
	// statement written without parentheses, as in `print 42`.
	// Whitespace before the token is required when the token could also
	// continue the expression, so that `list[0]` reads as an index rather than
	// a call taking a list argument.  Other tokens need no whitespace, so
	// `print"hi"` works as in MiniScript 1.x.  A plain MINUS is excluded,
	// because `f - 5` is a subtraction; the call form `f -5` yields a
	// STRONG_NEGATE instead (see notes/UNARY_MINUS_QUIRK.md).
	private: inline Boolean AtCallArgument();

	// Parse an expression with the given minimum precedence (Pratt parser core)
	public: inline ASTNode ParseExpression(Precedence minPrecedence);

	// Parse an expression, saying whether a no-parens call statement could be
	// built from it.  That is true only for the outermost expression of a
	// statement -- never for an argument, an assignment's right-hand side, a
	// condition, or anything inside brackets, all of which recurse through
	// ParseExpression above and so pass false.
	private: inline ASTNode ParseExpressionAt(Precedence minPrecedence, Boolean callStatementAllowed);

	// Parse an expression (convenience method with default precedence)
	public: inline ASTNode ParseExpression();

	// Continue parsing an expression given a starting left operand.
	// Used when we've already consumed a token (like an identifier) and need
	// to continue with any infix operators that follow.  This is only ever
	// reached from ParseSimpleStatement, so a call statement is allowed here.
	private: inline ASTNode ParseExpressionFrom(ASTNode left);

	// Parse a simple statement (grammar: simpleStatement)
	// Handles: callStatement, assignmentStatement, breakStatement, continueStatement, expressionStatement
	private: inline ASTNode ParseSimpleStatement();

	// Check if current token is a block terminator
	private: inline Boolean IsBlockTerminator(TokenType t1, TokenType t2);

	// Parse a block of statements until we hit a terminator token.
	// Used for block bodies in while, if, for, function, etc.
	// Terminators are not consumed.
	private: inline List<ASTNode> ParseBlock(TokenType terminator1, TokenType terminator2);

	// Require "end <keyword>" and consume it, reporting error if not found
	private: inline void RequireEndKeyword(TokenType keyword, String keywordName);

	// Parse an if statement: IF already consumed
	// Handles both block form and single-line form
	private: inline ASTNode ParseIfStatement();

	// Parse else/else-if clause for block if statements
	// Returns the else body (which may contain a nested IfNode for else-if).
	// Sets `ateEnd` when the clause was an `else if`, whose nested if has
	// already consumed the `end if` that closes this if as well.
	private: inline List<ASTNode> ParseElseClause(Boolean* ateEnd);

	// Parse a statement that can appear in single-line if context
	// This includes simple statements, nested if statements, and return
	// (but not, for example, for/while loops, which are invalid
	// in the context of a single-line `if`).
	private: inline ASTNode ParseSingleLineStatement();

	// Parse single-line if body (after "if condition then ")
	private: inline ASTNode ParseSingleLineIfBody(ASTNode condition);

	// Parse a while statement: WHILE already consumed
	private: inline ASTNode ParseWhileStatement();

	// Parse a for statement: FOR already consumed
	// Syntax: for <identifier> in <expression> <EOL> <body> end for
	private: inline ASTNode ParseForStatement();

	// Parse a function expression: FUNCTION already consumed
	// Syntax: function(param1, param2, ...) <body> end function
	// The parentheses are optional for no-parameter functions.
	// funcLine is the line of the `function` keyword itself, which becomes the
	// node's Line and, through it, the FuncDef's SourceLoc.  ParseStatement only
	// stamps Line on a statement's root node, and a function expression is
	// usually the right-hand side of an assignment, so it must be set here.
	private: inline ASTNode ParseFunctionExpression(Int32 funcLine);

	// Parse a statement (handles both simple statements and block statements)
	public: inline ASTNode ParseStatement();

	// Parse a program (grammar: program : (eol | statement)* EOF)
	// Returns a list of statement AST nodes
	public: inline List<ASTNode> ParseProgram();

	// Parse the next top-level statement of a program, with the end of line
	// that must follow it, and skip any blank lines after that; so on return,
	// the parser is at the next statement's first token, or at the end of input.
	// Returns null if there was no statement.  This is ParseProgram one step at
	// a time, for a caller that compiles each statement as it goes (CompileJob).
	public: inline ASTNode ParseTopLevelStatement();

	// Return whether the parser has reached the end of its input.
	public: inline Boolean AtEnd();

	// Return the source line number of the token the parser is looking at.
	public: inline Int32 CurrentLine();

	// Parse a complete source string (convenience method)
	// For single expressions/statements, returns the AST node
	public: inline ASTNode Parse(String source);

	// Describe a token for use in error messages, matching MiniScript 1.x format
	private: inline String TokenDescription(Token tok);

	// Format an error in the 1.x style: "got X where Y is required"
	private: inline String GotExpected(String expected);

	// Report an error.  Only the first error is kept.
	public: inline void ReportError(String message);

	// Check if any errors occurred
	public: inline Boolean HadError();
}; // end of struct Parser

// INLINE METHODS

inline ParserStorage* Parser::get() const { return static_cast<ParserStorage*>(storage.get()); }
inline Lexer Parser::_lexer() { return get()->_lexer; }
inline void Parser::set__lexer(Lexer _v) { get()->_lexer = _v; }
inline Token Parser::_current() { return get()->_current; }
inline void Parser::set__current(Token _v) { get()->_current = _v; }
inline TokenType Parser::_previousType() { return get()->_previousType; }
inline void Parser::set__previousType(TokenType _v) { get()->_previousType = _v; }
inline Boolean Parser::_needMoreInput() { return get()->_needMoreInput; }
inline void Parser::set__needMoreInput(Boolean _v) { get()->_needMoreInput = _v; }
inline Value Parser::Error() { return get()->Error; }
inline void Parser::set_Error(Value _v) { get()->Error = _v; }
inline String& Parser::FileName() { return get()->FileName; } // source file name, for error locations ("" if unnamed)
inline void Parser::set_FileName(String _v) { get()->FileName = _v; } // source file name, for error locations ("" if unnamed)
inline Dictionary<TokenType, PrefixParselet>& Parser::_prefixParselets() { return get()->_prefixParselets; }
inline void Parser::set__prefixParselets(Dictionary<TokenType, PrefixParselet> _v) { get()->_prefixParselets = _v; }
inline Dictionary<TokenType, InfixParselet>& Parser::_infixParselets() { return get()->_infixParselets; }
inline void Parser::set__infixParselets(Dictionary<TokenType, InfixParselet> _v) { get()->_infixParselets = _v; }
inline void Parser::RegisterParselets() { return get()->RegisterParselets(); }
inline void Parser::RegisterPrefix(TokenType type,PrefixParselet parselet) { return get()->RegisterPrefix(type, parselet); }
inline void Parser::RegisterInfix(TokenType type,InfixParselet parselet) { return get()->RegisterInfix(type, parselet); }
inline void Parser::Init(String source) { return get()->Init(source); }
inline void Parser::Init(String source,String fileName) { return get()->Init(source, fileName); }
inline Boolean Parser::NeedMoreInput() { return get()->NeedMoreInput(); }
inline void Parser::RequireComplete() { return get()->RequireComplete(); }
inline void Parser::Advance() { return get()->Advance(); }
inline Boolean Parser::IsAssignOp(TokenType type) { return get()->IsAssignOp(type); }
inline String Parser::CompoundAssignOp(TokenType type) { return get()->CompoundAssignOp(type); }
inline ASTNode Parser::ParseIndexedAssignment(ASTNode target,ASTNode index,Boolean isDotAccess,String lhsName) { return get()->ParseIndexedAssignment(target, index, isDotAccess, lhsName); }
inline Boolean Parser::Check(TokenType type) { return get()->Check(type); }
inline Boolean Parser::Match(TokenType type) { return get()->Match(type); }
inline Token Parser::Consume() { return get()->Consume(); }
inline Token Parser::Expect(TokenType type,String errorMessage) { return get()->Expect(type, errorMessage); }
inline Precedence Parser::GetPrecedence(Boolean callStatementAllowed) { return get()->GetPrecedence(callStatementAllowed); }
inline Boolean Parser::CanStartExpression(TokenType type) { return get()->CanStartExpression(type); }
inline Boolean Parser::AtCallArgument() { return get()->AtCallArgument(); }
inline ASTNode Parser::ParseExpression(Precedence minPrecedence) { return get()->ParseExpression(minPrecedence); }
inline ASTNode Parser::ParseExpressionAt(Precedence minPrecedence,Boolean callStatementAllowed) { return get()->ParseExpressionAt(minPrecedence, callStatementAllowed); }
inline ASTNode Parser::ParseExpression() { return get()->ParseExpression(); }
inline ASTNode Parser::ParseExpressionFrom(ASTNode left) { return get()->ParseExpressionFrom(left); }
inline ASTNode Parser::ParseSimpleStatement() { return get()->ParseSimpleStatement(); }
inline Boolean Parser::IsBlockTerminator(TokenType t1,TokenType t2) { return get()->IsBlockTerminator(t1, t2); }
inline List<ASTNode> Parser::ParseBlock(TokenType terminator1,TokenType terminator2) { return get()->ParseBlock(terminator1, terminator2); }
inline void Parser::RequireEndKeyword(TokenType keyword,String keywordName) { return get()->RequireEndKeyword(keyword, keywordName); }
inline ASTNode Parser::ParseIfStatement() { return get()->ParseIfStatement(); }
inline List<ASTNode> Parser::ParseElseClause(Boolean* ateEnd) { return get()->ParseElseClause(ateEnd); }
inline ASTNode Parser::ParseSingleLineStatement() { return get()->ParseSingleLineStatement(); }
inline ASTNode Parser::ParseSingleLineIfBody(ASTNode condition) { return get()->ParseSingleLineIfBody(condition); }
inline ASTNode Parser::ParseWhileStatement() { return get()->ParseWhileStatement(); }
inline ASTNode Parser::ParseForStatement() { return get()->ParseForStatement(); }
inline ASTNode Parser::ParseFunctionExpression(Int32 funcLine) { return get()->ParseFunctionExpression(funcLine); }
inline ASTNode Parser::ParseStatement() { return get()->ParseStatement(); }
inline List<ASTNode> Parser::ParseProgram() { return get()->ParseProgram(); }
inline ASTNode Parser::ParseTopLevelStatement() { return get()->ParseTopLevelStatement(); }
inline Boolean Parser::AtEnd() { return get()->AtEnd(); }
inline Int32 Parser::CurrentLine() { return get()->CurrentLine(); }
inline ASTNode Parser::Parse(String source) { return get()->Parse(source); }
inline String Parser::TokenDescription(Token tok) { return get()->TokenDescription(tok); }
inline String Parser::GotExpected(String expected) { return get()->GotExpected(expected); }
inline void Parser::ReportError(String message) { return get()->ReportError(message); }
inline Boolean Parser::HadError() { return get()->HadError(); }

} // end of namespace MiniScript
