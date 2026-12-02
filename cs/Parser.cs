// Parser.cs - Pratt parser for MiniScript
// Uses parselets to handle operator precedence and associativity.
// Structure follows the grammar in miniscript.g4:
//   program : (eol | statement)* EOF
//   statement : simpleStatement eol
//   simpleStatement : callStatement | assignmentStatement | expressionStatement
//   callStatement : expression '(' argList ')' | expression argList
//   expressionStatement : expression

using System;
using System.Collections.Generic;
// H: #include "LangConstants.g.h"
// H: #include "Lexer.g.h"
// H: #include "Parselet.g.h"
// H: #include "ErrorTypes.g.h"
// CPP: #include "AST.g.h"
// CPP: #include "IOHelper.g.h"
// CPP: #include "StringUtils.g.h"


namespace MiniScript {

// Parser: the main parsing engine.
// Uses a Pratt parser algorithm with parselets to handle operator precedence.
public class Parser : IParser {
	private Lexer _lexer;
	private Token _current;
	private TokenType _previousType;
	private Boolean _needMoreInput;
	public Value Error;
	public String FileName;    // source file name, for error locations ("" if unnamed)

	// Parselet tables - indexed by TokenType
	private Dictionary<TokenType, PrefixParselet> _prefixParselets;
	private Dictionary<TokenType, InfixParselet> _infixParselets;

	public Parser() {
		Error = Value.Null;
		FileName = "";
		_prefixParselets = new Dictionary<TokenType, PrefixParselet>();
		_infixParselets = new Dictionary<TokenType, InfixParselet>();

		RegisterParselets();
	}

	// Register all parselets
	private void RegisterParselets() {
		// Prefix parselets (tokens that can start an expression)
		RegisterPrefix(TokenType.NUMBER, new NumberParselet());
		RegisterPrefix(TokenType.STRING, new StringParselet());
		RegisterPrefix(TokenType.IDENTIFIER, new IdentifierParselet());
		RegisterPrefix(TokenType.LPAREN, new GroupParselet());
		RegisterPrefix(TokenType.LBRACKET, new ListParselet());
		RegisterPrefix(TokenType.LBRACE, new MapParselet());

		// Unary operators
		RegisterPrefix(TokenType.MINUS, new UnaryOpParselet(Op.MINUS, Precedence.UNARY_MINUS));
		RegisterPrefix(TokenType.STRONG_NEGATE, new UnaryOpParselet(Op.MINUS, Precedence.UNARY_MINUS));
		RegisterPrefix(TokenType.NOT, new UnaryOpParselet(Op.NOT, Precedence.NOT));
		RegisterPrefix(TokenType.ADDRESS_OF, new AddressOfParselet());
		RegisterPrefix(TokenType.NEW, new UnaryOpParselet(Op.NEW, Precedence.UNARY_MINUS));
		RegisterPrefix(TokenType.SELF, new SelfParselet());
		RegisterPrefix(TokenType.SUPER, new SuperParselet());
		RegisterPrefix(TokenType.LOCALS, new ScopeParselet(ScopeType.Locals));
		RegisterPrefix(TokenType.OUTER, new ScopeParselet(ScopeType.Outer));
		RegisterPrefix(TokenType.GLOBALS, new ScopeParselet(ScopeType.Globals));
		RegisterPrefix(TokenType.KW_TRUE, new ConstantParselet());
		RegisterPrefix(TokenType.KW_FALSE, new ConstantParselet());
		RegisterPrefix(TokenType.KW_NULL, new ConstantParselet());

		// Binary operators
		RegisterInfix(TokenType.PLUS, new BinaryOpParselet(Op.PLUS, Precedence.SUM));
		RegisterInfix(TokenType.MINUS, new BinaryOpParselet(Op.MINUS, Precedence.SUM));
		// STRONG_NEGATE subtracts too, but only below statement level -- see
		// GetPrecedence.  That is what makes "m.f -5" a call while "x = a -b"
		// stays a subtraction.
		RegisterInfix(TokenType.STRONG_NEGATE, new BinaryOpParselet(Op.MINUS, Precedence.SUM));
		RegisterInfix(TokenType.TIMES, new BinaryOpParselet(Op.TIMES, Precedence.PRODUCT));
		RegisterInfix(TokenType.DIVIDE, new BinaryOpParselet(Op.DIVIDE, Precedence.PRODUCT));
		RegisterInfix(TokenType.MOD, new BinaryOpParselet(Op.MOD, Precedence.PRODUCT));
		RegisterInfix(TokenType.CARET, new BinaryOpParselet(Op.POWER, Precedence.POWER, true)); // right-assoc

		// Comparison operators (all at same precedence, with chaining support)
		RegisterInfix(TokenType.EQUALS, new ComparisonParselet(Op.EQUALS, Precedence.COMPARISON));
		RegisterInfix(TokenType.NOT_EQUAL, new ComparisonParselet(Op.NOT_EQUAL, Precedence.COMPARISON));
		RegisterInfix(TokenType.LESS_THAN, new ComparisonParselet(Op.LESS_THAN, Precedence.COMPARISON));
		RegisterInfix(TokenType.GREATER_THAN, new ComparisonParselet(Op.GREATER_THAN, Precedence.COMPARISON));
		RegisterInfix(TokenType.LESS_EQUAL, new ComparisonParselet(Op.LESS_EQUAL, Precedence.COMPARISON));
		RegisterInfix(TokenType.GREATER_EQUAL, new ComparisonParselet(Op.GREATER_EQUAL, Precedence.COMPARISON));

		// Logical operators
		RegisterInfix(TokenType.AND, new BinaryOpParselet(Op.AND, Precedence.AND));
		RegisterInfix(TokenType.OR, new BinaryOpParselet(Op.OR, Precedence.OR));

		// Type-checking operator
		RegisterInfix(TokenType.ISA, new BinaryOpParselet(Op.ISA, Precedence.ISA));

		// Call and index operators
		RegisterInfix(TokenType.LPAREN, new CallParselet());
		RegisterInfix(TokenType.LBRACKET, new IndexParselet());
		RegisterInfix(TokenType.DOT, new MemberParselet());
	}

	private void RegisterPrefix(TokenType type, PrefixParselet parselet) {
		_prefixParselets[type] = parselet;
	}

	private void RegisterInfix(TokenType type, InfixParselet parselet) {
		_infixParselets[type] = parselet;
	}

	// Initialize the parser with source code from an unnamed source (a REPL
	// line, or a top-level script whose file name we don't track).
	public void Init(String source) {
		Init(source, "");
	}

	// Initialize the parser with source code and the name of the file it came
	// from, so parse errors can report their location as "{file} line {N}".
	public void Init(String source, String fileName) {
		_lexer = new Lexer(source);
		_lexer.FileName = fileName;
		FileName = fileName;
		Error = Value.Null;
		_needMoreInput = false;
		// Clear any token left over from a previous parse, so the first
		// Advance doesn't treat this source as continuing that one's last line.
		_current = new Token(TokenType.END_OF_INPUT, "", 0, 0);
		Advance();  // Prime the pump with the first token
	}

	// 
	// Return whether the parser ran out of input in the middle of an open
	// block (if/while/for/function).  Only meaningful when there are no
	// errors -- a genuine syntax error takes precedence.
	// 
	public Boolean NeedMoreInput() {
		return _needMoreInput && !HadError();
	}

	//
	// Turn a "needs more input" state into an error, for callers that have no
	// more input coming.  A script file (or a -c chunk) ends where it ends, so
	// an unfinished construct there is a syntax error; only the REPL, which can
	// ask for the next line, should treat incompleteness as normal.  Note the
	// parser deliberately suppresses the usual error in this state (see
	// `_needMoreInput` in ParsePrefix), so without this the tail of the source
	// is silently dropped.  No-op unless the parser is actually incomplete.
	//
	public void RequireComplete() {
		if (!NeedMoreInput()) return;
		Error = ErrorTypes.CompilerError("unexpected end of file", FileName, _current.Line);
	}

	// Advance to the next token, skipping comments and line continuations.
	// A line continuation is an EOL that follows a token which naturally
	// expects more input (comma, open bracket/paren/brace, binary operator).
	private void Advance() {
		_previousType = _current.Type;
		do {
			_current = _lexer.NextToken();
			if (Error.IsNull() && _lexer.HadError()) Error = _lexer.Error;
		} while (_current.Type == TokenType.COMMENT
			|| (_current.Type == TokenType.EOL && AllowsLineContinuation(_previousType)));
		// If the last meaningful token allows line continuation and we've run out
		// of input (with or without a trailing EOL), we need more input.
		if (_current.Type == TokenType.END_OF_INPUT && AllowsLineContinuation(_previousType)) {
			_needMoreInput = true;
		}
	}

	// Return true if the given token type allows a line continuation after it.
	// That is, an EOL following this token should be silently ignored.
	private static Boolean AllowsLineContinuation(TokenType type) {
		return type == TokenType.COMMA
			|| type == TokenType.LPAREN
			|| type == TokenType.LBRACKET
			|| type == TokenType.LBRACE
			|| type == TokenType.PLUS
			|| type == TokenType.MINUS
			|| type == TokenType.TIMES
			|| type == TokenType.DIVIDE
			|| type == TokenType.MOD
			|| type == TokenType.CARET
			|| type == TokenType.EQUALS
			|| type == TokenType.NOT_EQUAL
			|| type == TokenType.LESS_THAN
			|| type == TokenType.GREATER_THAN
			|| type == TokenType.LESS_EQUAL
			|| type == TokenType.GREATER_EQUAL
			|| type == TokenType.AND
			|| type == TokenType.OR
			|| type == TokenType.ISA
			|| type == TokenType.COLON
			|| type == TokenType.ASSIGN
			|| type == TokenType.PLUS_ASSIGN
			|| type == TokenType.MINUS_ASSIGN
			|| type == TokenType.TIMES_ASSIGN
			|| type == TokenType.DIVIDE_ASSIGN
			|| type == TokenType.MOD_ASSIGN
			|| type == TokenType.POWER_ASSIGN;
	}

	// Check if the given token type is any assignment operator (= += -= *= /= %= ^=)
	private Boolean IsAssignOp(TokenType type) {
		return type == TokenType.ASSIGN
			|| type == TokenType.PLUS_ASSIGN
			|| type == TokenType.MINUS_ASSIGN
			|| type == TokenType.TIMES_ASSIGN
			|| type == TokenType.DIVIDE_ASSIGN
			|| type == TokenType.MOD_ASSIGN
			|| type == TokenType.POWER_ASSIGN;
	}

	// Return the binary Op string for a compound assignment token, or null for plain ASSIGN
	private String CompoundAssignOp(TokenType type) {
		if (type == TokenType.PLUS_ASSIGN) return Op.PLUS;
		if (type == TokenType.MINUS_ASSIGN) return Op.MINUS;
		if (type == TokenType.TIMES_ASSIGN) return Op.TIMES;
		if (type == TokenType.DIVIDE_ASSIGN) return Op.DIVIDE;
		if (type == TokenType.MOD_ASSIGN) return Op.MOD;
		if (type == TokenType.POWER_ASSIGN) return Op.POWER;
		return null;
	}

	// Parse the rest of an indexed or member assignment, with the current token
	// being '=' or a compound operator like '+='.  Compound assignment is not
	// expanded here into `a[i] = a[i] + v`; the node carries the operator, so
	// that the code generator can evaluate the target and index only once.
	private ASTNode ParseIndexedAssignment(ASTNode target, ASTNode index, Boolean isDotAccess, String lhsName) {
		String compoundOp = CompoundAssignOp(_current.Type);
		Advance(); // consume '=' or '+=' etc.
		ASTNode value = ParseExpression();
		return new IndexedAssignmentNode(target, index, value, lhsName, compoundOp, isDotAccess);
	}

	// Check if current token matches the given type (without consuming)
	public Boolean Check(TokenType type) {
		return _current.Type == type;
	}

	// Check if current token matches and consume it if so
	public Boolean Match(TokenType type) {
		if (_current.Type == type) {
			Advance();
			return true;
		}
		return false;
	}

	// Consume the current token (used by parselets)
	public Token Consume() {
		Token tok = _current;
		Advance();
		return tok;
	}

	// Expect a specific token type, report error if not found
	public Token Expect(TokenType type, String errorMessage) {
		if (_current.Type == type) {
			Token tok = _current;
			Advance();
			return tok;
		}
		ReportError(errorMessage);
		return new Token(TokenType.ERROR, "", _current.Line, _current.Column);
	}

	// Get the precedence of the infix parselet for the current token.
	// callStatementAllowed says whether the expression being parsed could turn
	// out to be the target of a no-parens call statement -- the same condition
	// that lets AtCallArgument below take what follows as an argument list.
	private Precedence GetPrecedence(Boolean callStatementAllowed) {
		// A '[' preceded by whitespace is not an index operator; it begins a
		// separate list argument (e.g. "foo.push [1, 2]" is a call, not an index).
		if (_current.Type == TokenType.LBRACKET && _current.AfterSpace) {
			return Precedence.NONE;
		}
		// A STRONG_NEGATE ('-' with a space before it but not after it) cannot
		// be subtraction where a call statement is allowed: in `m.f -5` it
		// begins the argument list, so stop and let AtCallArgument have it.
		// Anywhere else it is ordinary subtraction, which is what keeps
		// `x = a -b` working.  This one test is all that MiniScript 1.x needed
		// its `statementStart` parameter for.
		if (_current.Type == TokenType.STRONG_NEGATE && callStatementAllowed) {
			return Precedence.NONE;
		}
		// Likewise, a '(' preceded by whitespace where a call statement is
		// allowed begins the argument list rather than a parenthesized call:
		// `m.f (2 + 1) * 2, 4` passes (2+1)*2 and 4, just as `f (2 + 1) * 2, 4`
		// does.  (A bare identifier never gets here; ParseSimpleStatement
		// checks AtCallArgument for it directly.)
		if (_current.Type == TokenType.LPAREN && _current.AfterSpace && callStatementAllowed) {
			return Precedence.NONE;
		}
		InfixParselet parselet = null;
		if (_infixParselets.TryGetValue(_current.Type, out parselet)) {
			return parselet.Prec;
		}
		return Precedence.NONE;
	}

	// Check if a token type can start an expression
	public Boolean CanStartExpression(TokenType type) {
		return type == TokenType.NUMBER
			|| type == TokenType.STRING
			|| type == TokenType.IDENTIFIER
			|| type == TokenType.LPAREN
			|| type == TokenType.LBRACKET
			|| type == TokenType.LBRACE
			|| type == TokenType.MINUS
			|| type == TokenType.STRONG_NEGATE
			|| type == TokenType.ADDRESS_OF
			|| type == TokenType.NOT
			|| type == TokenType.NEW
			|| type == TokenType.SELF
			|| type == TokenType.SUPER
			|| type == TokenType.LOCALS
			|| type == TokenType.OUTER
			|| type == TokenType.GLOBALS
			|| type == TokenType.KW_TRUE
			|| type == TokenType.KW_FALSE
			|| type == TokenType.KW_NULL
			|| type == TokenType.FUNCTION;
	}

	// Check whether the current token can begin the argument list of a call
	// statement written without parentheses, as in `print 42`.
	//
	// Whitespace before the token is required when the token could also
	// continue the expression, so that `list[0]` reads as an index rather than
	// a call taking a list argument.  Other tokens need no whitespace, so
	// `print"hi"` works as in MiniScript 1.x.  A plain MINUS is excluded,
	// because `f - 5` is a subtraction; the call form `f -5` yields a
	// STRONG_NEGATE instead (see notes/UNARY_MINUS_QUIRK.md).
	private Boolean AtCallArgument() {
		if (_current.Type == TokenType.MINUS) return false;
		if (!_current.AfterSpace && (_current.Type == TokenType.LBRACKET
				|| _current.Type == TokenType.LPAREN)) return false;
		return CanStartExpression(_current.Type);
	}

	// Parse an expression with the given minimum precedence (Pratt parser core)
	public ASTNode ParseExpression(Precedence minPrecedence) {
		return ParseExpressionAt(minPrecedence, false);
	}

	// Parse an expression, saying whether a no-parens call statement could be
	// built from it.  That is true only for the outermost expression of a
	// statement -- never for an argument, an assignment's right-hand side, a
	// condition, or anything inside brackets, all of which recurse through
	// ParseExpression above and so pass false.
	private ASTNode ParseExpressionAt(Precedence minPrecedence, Boolean callStatementAllowed) {
		Token token = _current;
		Advance();

		// Special case: function expression (spans multiple lines)
		if (token.Type == TokenType.FUNCTION) {
			return ParseFunctionExpression(token.Line);
		}

		// Look up the prefix parselet for this token
		PrefixParselet prefix = null;
		if (!_prefixParselets.TryGetValue(token.Type, out prefix)) {
			// If we already know we need more input (e.g. trailing binary operator
			// at end of REPL line), don't also emit an error.
			if (!_needMoreInput) ReportError($"Unexpected token: {TokenDescription(token)}");
			return new NumberNode(0);
		}

		ASTNode left = prefix.Parse(this, token);

		// Continue parsing infix expressions while precedence allows
		while ((Int32)minPrecedence < (Int32)GetPrecedence(callStatementAllowed)) {
			token = _current;
			Advance();

			InfixParselet infix = null;
			if (_infixParselets.TryGetValue(token.Type, out infix)) {
				left = infix.Parse(this, left, token);
			}
		}

		return left;
	}

	// Parse an expression (convenience method with default precedence)
	public ASTNode ParseExpression() {
		return ParseExpression(Precedence.NONE);
	}

	// Continue parsing an expression given a starting left operand.
	// Used when we've already consumed a token (like an identifier) and need
	// to continue with any infix operators that follow.  This is only ever
	// reached from ParseSimpleStatement, so a call statement is allowed here.
	private ASTNode ParseExpressionFrom(ASTNode left) {
		while ((Int32)Precedence.NONE < (Int32)GetPrecedence(true)) {
			Token token = _current;
			Advance();
			InfixParselet infix = null;
			if (_infixParselets.TryGetValue(token.Type, out infix)) {
				left = infix.Parse(this, left, token);
			}
		}
		return left;
	}

	// Parse a simple statement (grammar: simpleStatement)
	// Handles: callStatement, assignmentStatement, breakStatement, continueStatement, expressionStatement
	private ASTNode ParseSimpleStatement() {
		// Check for break statement
		if (_current.Type == TokenType.BREAK) {
			Advance();  // consume BREAK
			return new BreakNode();
		}

		// Check for continue statement
		if (_current.Type == TokenType.CONTINUE) {
			Advance();  // consume CONTINUE
			return new ContinueNode();
		}

		// Check for return statement
		if (_current.Type == TokenType.RETURN) {
			Advance();  // consume RETURN
			// Parse optional return value (if something that can start an expression follows)
			ASTNode returnValue = null;
			if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT
				&& _current.Type != TokenType.ELSE && CanStartExpression(_current.Type)) {
				returnValue = ParseExpression();
			}
			return new ReturnNode(returnValue);
		}

		// Grammar for relevant rules:
		//   callStatement : expression '(' argList ')' | expression argList
		//   assignmentStatement : lvalue '=' expression
		//   expressionStatement : expression
		//
		// The key distinction:
		// - If we see IDENTIFIER followed by '=', it's an assignment
		// - If we see IDENTIFIER followed by '(' or an infix operator, parse as expression
		// - If we see IDENTIFIER followed by something that can START a call argument
		//   (number, string, identifier, '[', '{', '-', 'not' but NOT '('), it's a no-parens call
		// - Otherwise, parse as expression

		if (_current.Type == TokenType.IDENTIFIER) {
			Token identToken = _current;
			Advance();

			// Check for assignment: identifier '=' expression
			// or compound assignment: identifier '+=' expression, etc.
			if (IsAssignOp(_current.Type)) {
				String compoundOp = CompoundAssignOp(_current.Type);
				Advance(); // consume '=' or '+=' etc.
				ASTNode value = ParseExpression();
				if (compoundOp != null) {
					value = new BinaryOpNode(compoundOp, new IdentifierNode(identToken.Text), value);
				}
				return new AssignmentNode(identToken.Text, value);
			}

			// Check for no-parens call statement: identifier argList
			// where argList starts with a token that can begin an expression
			// (but NOT '(' which would be handled as func(args) by expression parsing).
			// IMPORTANT: Whitespace is required between identifier and a '[' argument
			// to distinguish "print [1,2,3]" (call) from "list[0]" (index expression).
			if (AtCallArgument()) {
				// This is a call statement like "print 42" or "print x, y"
				List<ASTNode> args = new List<ASTNode>();
				args.Add(ParseExpression());
				while (Match(TokenType.COMMA)) {
					args.Add(ParseExpression());
				}
				return new CallNode(identToken.Text, args);
			}

			// Otherwise, it's either:
			// - A function call with parens: foo(args) - handled by expression parser
			// - An expression with operators: x + y - handled by expression parser
			// - Just a plain identifier: x
			// Continue parsing as expression with the identifier as the left operand
			ASTNode left = new IdentifierNode(identToken.Text);
			ASTNode expr = ParseExpressionFrom(left);

			// Check for indexed assignment: expr[index] = value (or compound: expr[index] += value)
			IndexNode idxNode = expr as IndexNode;
			if (idxNode != null && IsAssignOp(_current.Type)) {
				String lhsName = idxNode.Target.ToStr() + "[" + idxNode.Index.ToStr() + "]";
				return ParseIndexedAssignment(idxNode.Target, idxNode.Index, false, lhsName);
			}

			// Check for member assignment: expr.member = value (or compound: expr.member += value)
			MemberNode memNode = expr as MemberNode;
			if (memNode != null && IsAssignOp(_current.Type)) {
				String lhsName = memNode.Target.ToStr() + "." + memNode.Member;
				return ParseIndexedAssignment(memNode.Target, new StringNode(memNode.Member), true, lhsName);
			}

			// Check for no-parens call on an expression result, e.g. funcs[0] 10
			if (AtCallArgument()) {
				List<ASTNode> args = new List<ASTNode>();
				args.Add(ParseExpression());
				while (Match(TokenType.COMMA)) {
					args.Add(ParseExpression());
				}
				return new ExprCallNode(expr, args);
			}

			return expr;
		}

		// Not an identifier - parse as expression statement.  A call statement
		// is still possible here (e.g. "super.speak msg"), so say so.
		ASTNode expr2 = ParseExpressionAt(Precedence.NONE, true);
		IndexNode idxNode2 = expr2 as IndexNode;
		if (idxNode2 != null && IsAssignOp(_current.Type)) {
			String lhsName2 = idxNode2.Target.ToStr() + "[" + idxNode2.Index.ToStr() + "]";
			return ParseIndexedAssignment(idxNode2.Target, idxNode2.Index, false, lhsName2);
		}
		MemberNode memNode2 = expr2 as MemberNode;
		if (memNode2 != null && IsAssignOp(_current.Type)) {
			String lhsName2 = memNode2.Target.ToStr() + "." + memNode2.Member;
			return ParseIndexedAssignment(memNode2.Target, new StringNode(memNode2.Member), true, lhsName2);
		}

		// Any other assignment here is to something that can't be assigned to.
		// Name the keyword when that's what it is ("true = 1", "self = x"); the
		// nodes for these print as their own source text.  Other targets, like
		// "-x" or "5", get a generic message.
		if (IsAssignOp(_current.Type)) {
			if (Lexer.IsKeyword(expr2.ToStr())) {
				ReportError($"Can't assign to keyword '{expr2.ToStr()}'");
			} else {
				ReportError("Invalid assignment target");
			}
			return expr2;
		}

		// Check for no-parens call on an expression result, e.g. super.speak msg
		if (AtCallArgument()) {
			List<ASTNode> args = new List<ASTNode>();
			args.Add(ParseExpression());
			while (Match(TokenType.COMMA)) {
				args.Add(ParseExpression());
			}
			return new ExprCallNode(expr2, args);
		}

		return expr2;
	}

	// Check if current token is a block terminator
	private Boolean IsBlockTerminator(TokenType t1, TokenType t2) {
		return _current.Type == TokenType.END_OF_INPUT
			|| _current.Type == t1
			|| _current.Type == t2;
	}

	// Parse a block of statements until we hit a terminator token.
	// Used for block bodies in while, if, for, function, etc.
	// Terminators are not consumed.
	private List<ASTNode> ParseBlock(TokenType terminator1, TokenType terminator2) {
		List<ASTNode> body = new List<ASTNode>();

		while (true) {
			// Skip blank lines
			while (_current.Type == TokenType.EOL) {
				Advance();
			}

			// Check for terminator or end of input
			if (IsBlockTerminator(terminator1, terminator2)) {
				break;
			}

			// Parse a statement
			ASTNode stmt = ParseStatement();
			if (stmt != null) {
				body.Add(stmt);
			}

			// Expect EOL after statement
			if (_current.Type != TokenType.EOL && !IsBlockTerminator(terminator1, terminator2)) {
				ReportError($"Expected end of line, got: {_current.Text}");
				// Try to recover by skipping to next line
				while (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
					Advance();
				}
			}
		}

		return body;
	}

	// Require "end <keyword>" and consume it, reporting error if not found
	private void RequireEndKeyword(TokenType keyword, String keywordName) {
		if (_current.Type == TokenType.END_OF_INPUT) {
			// Ran out of input inside an open block -- not an error, just incomplete
			_needMoreInput = true;
			return;
		}
		if (_current.Type != TokenType.END) {
			ReportError($"Expected 'end {keywordName}'");
			return;
		}
		Advance();  // consume END
		if (_current.Type != keyword) {
			ReportError(GotExpected(StringUtils.Format("Keyword({0})", keywordName)));
			return;
		}
		Advance();  // consume keyword
	}

	// Parse an if statement: IF already consumed
	// Handles both block form and single-line form
	private ASTNode ParseIfStatement() {
		ASTNode condition = ParseExpression();

		// Expect THEN
		if (_current.Type != TokenType.THEN) {
			ReportError(GotExpected("Keyword(then)"));
			return new IfNode(condition, new List<ASTNode>(), new List<ASTNode>());
		}
		Advance();  // consume THEN

		// Check if block or single-line form
		if (_current.Type == TokenType.EOL || _current.Type == TokenType.END_OF_INPUT) {
			// Block form
			List<ASTNode> thenBody = ParseBlock(TokenType.ELSE, TokenType.END);
			Boolean elseIfAteEnd;
			List<ASTNode> elseBody = ParseElseClause(out elseIfAteEnd);
			// An `else if` is parsed as a nested if, and that nested if consumes
			// the single `end if` closing the whole chain -- so there is nothing
			// left here for us to require (or to call incomplete).
			if (!elseIfAteEnd) {
				if (_current.Type == TokenType.END) {
					RequireEndKeyword(TokenType.IF, "if");
				} else if (_current.Type == TokenType.END_OF_INPUT) {
					_needMoreInput = true;
				}
			}
			return new IfNode(condition, thenBody, elseBody);
		} else {
			// Single-line form
			return ParseSingleLineIfBody(condition);
		}
	}

	// Parse else/else-if clause for block if statements
	// Returns the else body (which may contain a nested IfNode for else-if).
	// Sets `ateEnd` when the clause was an `else if`, whose nested if has
	// already consumed the `end if` that closes this if as well.
	private List<ASTNode> ParseElseClause(out Boolean ateEnd) {
		ateEnd = false;
		List<ASTNode> elseBody = new List<ASTNode>();

		if (_current.Type != TokenType.ELSE) {
			return elseBody;
		}
		Advance();  // consume ELSE

		if (_current.Type == TokenType.IF) {
			// else if - parse as nested if (which handles its own "end if")
			ateEnd = true;
			Advance();  // consume IF
			elseBody.Add(ParseIfStatement());
		} else {
			// plain else - expect EOL then body
			if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
				ReportError($"Expected end of line after 'else', got: {_current.Text}");
			}
			elseBody = ParseBlock(TokenType.END, TokenType.END);  // only END terminates
		}

		return elseBody;
	}

	// Parse a statement that can appear in single-line if context
	// This includes simple statements, nested if statements, and return
	// (but not, for example, for/while loops, which are invalid
	// in the context of a single-line `if`).
	private ASTNode ParseSingleLineStatement() {
		if (_current.Type == TokenType.IF) {
			Advance();  // consume IF
			return ParseIfStatement();
		}
		return ParseSimpleStatement();
	}

	// Parse single-line if body (after "if condition then ")
	private ASTNode ParseSingleLineIfBody(ASTNode condition) {
		List<ASTNode> thenBody = new List<ASTNode>();
		ASTNode thenStmt = ParseSingleLineStatement();
		if (thenStmt != null) {
			thenBody.Add(thenStmt);
		}

		List<ASTNode> elseBody = new List<ASTNode>();
		if (_current.Type == TokenType.ELSE) {
			Advance();  // consume ELSE
			ASTNode elseStmt = ParseSingleLineStatement();
			if (elseStmt != null) {
				elseBody.Add(elseStmt);
			}
		}

		return new IfNode(condition, thenBody, elseBody);
	}

	// Parse a while statement: WHILE already consumed
	private ASTNode ParseWhileStatement() {
		ASTNode condition = ParseExpression();

		// Expect EOL after condition
		if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
			ReportError($"Expected end of line after while condition, got: {_current.Text}");
		}

		List<ASTNode> body = ParseBlock(TokenType.END, TokenType.END);
		RequireEndKeyword(TokenType.WHILE, "while");

		return new WhileNode(condition, body);
	}

	// Parse a for statement: FOR already consumed
	// Syntax: for <identifier> in <expression> <EOL> <body> end for
	private ASTNode ParseForStatement() {
		// Expect identifier (loop variable)
		if (_current.Type != TokenType.IDENTIFIER) {
			ReportError($"Expected identifier after 'for', got: {_current.Text}");
			return new ForNode("_", new NumberNode(0), new List<ASTNode>());
		}
		String varName = _current.Text;
		Advance();  // consume identifier

		// Expect IN
		if (_current.Type != TokenType.IN) {
			ReportError(GotExpected("Keyword(in)"));
		} else {
			Advance();  // consume IN
		}

		// Parse iterable expression
		ASTNode iterable = ParseExpression();

		// Expect EOL after expression
		if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
			ReportError($"Expected end of line after for expression, got: {_current.Text}");
		}

		List<ASTNode> body = ParseBlock(TokenType.END, TokenType.END);
		RequireEndKeyword(TokenType.FOR, "for");

		return new ForNode(varName, iterable, body);
	}

	// Parse a function expression: FUNCTION already consumed
	// Syntax: function(param1, param2, ...) <body> end function
	// The parentheses are optional for no-parameter functions.
	// funcLine is the line of the `function` keyword itself, which becomes the
	// node's Line and, through it, the FuncDef's SourceLoc.  ParseStatement only
	// stamps Line on a statement's root node, and a function expression is
	// usually the right-hand side of an assignment, so it must be set here.
	private ASTNode ParseFunctionExpression(Int32 funcLine) {
		// Parse parameter list (parentheses optional for no-param functions)
		List<String> paramNames = new List<String>();
		List<ASTNode> paramDefaults = new List<ASTNode>();
		if (_current.Type == TokenType.LPAREN) {
			Advance();  // consume '('
			if (_current.Type != TokenType.RPAREN) {
				do {
					Token paramToken = Expect(TokenType.IDENTIFIER, "Expected parameter name");
					if (paramToken.Type != TokenType.ERROR) {
						paramNames.Add(paramToken.Text);
						if (Match(TokenType.ASSIGN)) {
							// Parse default value expression
							ASTNode defaultExpr = ParseExpression(Precedence.NONE);
							paramDefaults.Add(defaultExpr);
						} else {
							paramDefaults.Add(null);
						}
					}
				} while (Match(TokenType.COMMA));
			}
			Expect(TokenType.RPAREN, "Expected ')' after parameters");
		}

		// Expect EOL after parameter list
		if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
			ReportError($"Expected end of line after function parameters, got: {_current.Text}");
		}

		// Parse body until "end function"
		List<ASTNode> body = ParseBlock(TokenType.END, TokenType.END);
		RequireEndKeyword(TokenType.FUNCTION, "function");

		FunctionNode result = new FunctionNode(paramNames, paramDefaults, body);
		result.Line = funcLine;
		return result;
	}

	// Parse a statement (handles both simple statements and block statements)
	public ASTNode ParseStatement() {
		// Skip leading blank lines
		while (_current.Type == TokenType.EOL) {
			Advance();
		}

		if (_current.Type == TokenType.END_OF_INPUT) {
			return null;
		}

		Int32 stmtLine = _current.Line;
		ASTNode result;

		// Check for block statements
		if (_current.Type == TokenType.WHILE) {
			Advance();  // consume WHILE
			result = ParseWhileStatement();
		} else if (_current.Type == TokenType.FOR) {
			Advance();  // consume FOR
			result = ParseForStatement();
		} else if (_current.Type == TokenType.IF) {
			Advance();  // consume IF
			result = ParseIfStatement();
		} else {
			result = ParseSimpleStatement();
		}

		if (result != null) result.Line = stmtLine;
		return result;
	}

	// Parse a program (grammar: program : (eol | statement)* EOF)
	// Returns a list of statement AST nodes
	public List<ASTNode> ParseProgram() {
		List<ASTNode> statements = new List<ASTNode>();

		while (!AtEnd()) {
			ASTNode stmt = ParseTopLevelStatement();
			if (stmt != null) {
				statements.Add(stmt);
			}
		}

		return statements;
	}

	// Parse the next top-level statement of a program, with the end of line
	// that must follow it, and skip any blank lines after that; so on return,
	// the parser is at the next statement's first token, or at the end of input.
	// Returns null if there was no statement.  This is ParseProgram one step at
	// a time, for a caller that compiles each statement as it goes (CompileJob).
	public ASTNode ParseTopLevelStatement() {
		// Skip blank lines
		while (_current.Type == TokenType.EOL) {
			Advance();
		}
		if (_current.Type == TokenType.END_OF_INPUT) return null;

		ASTNode stmt = ParseStatement();

		// Expect EOL or EOF after statement
		// (block statements like while handle their own EOL consumption)
		if (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
			ReportError($"Expected end of line, got: {_current.Text}");
			// Try to recover by skipping to next line
			while (_current.Type != TokenType.EOL && _current.Type != TokenType.END_OF_INPUT) {
				Advance();
			}
		}

		// Skip blank lines, so that CurrentLine is where the next statement starts
		while (_current.Type == TokenType.EOL) {
			Advance();
		}
		return stmt;
	}

	// Return whether the parser has reached the end of its input.
	public Boolean AtEnd() {
		return _current.Type == TokenType.END_OF_INPUT;
	}

	// Return the source line number of the token the parser is looking at.
	public Int32 CurrentLine() {
		return _current.Line;
	}

	// Parse a complete source string (convenience method)
	// For single expressions/statements, returns the AST node
	public ASTNode Parse(String source) {
		Init(source);

		// Skip leading blank lines (EOL tokens)
		while (_current.Type == TokenType.EOL) {
			Advance();
		}

		// Parse a single statement
		ASTNode result = ParseStatement();

		// Check for trailing tokens (except END_OF_INPUT or EOL)
		if (_current.Type != TokenType.END_OF_INPUT && _current.Type != TokenType.EOL) {
			ReportError($"Unexpected token after statement: {_current.Text}");
		}

		return result;
	}

	// Describe a token for use in error messages, matching MiniScript 1.x format
	private String TokenDescription(Token tok) {
		if (tok.Type == TokenType.EOL || tok.Type == TokenType.END_OF_INPUT) return "EOL";
		if (tok.Type == TokenType.NUMBER) return tok.Text;
		if (tok.Type == TokenType.STRING) return StringUtils.Format("\"{0}\"", tok.Text);
		if (tok.Type == TokenType.IDENTIFIER) return tok.Text;
		// Keywords
		if (tok.Type == TokenType.WHILE) return "Keyword(while)";
		if (tok.Type == TokenType.FOR) return "Keyword(for)";
		if (tok.Type == TokenType.IN) return "Keyword(in)";
		if (tok.Type == TokenType.IF) return "Keyword(if)";
		if (tok.Type == TokenType.THEN) return "Keyword(then)";
		if (tok.Type == TokenType.ELSE) return "Keyword(else)";
		if (tok.Type == TokenType.END) return "Keyword(end)";
		if (tok.Type == TokenType.BREAK) return "Keyword(break)";
		if (tok.Type == TokenType.CONTINUE) return "Keyword(continue)";
		if (tok.Type == TokenType.FUNCTION) return "Keyword(function)";
		if (tok.Type == TokenType.RETURN) return "Keyword(return)";
		if (tok.Type == TokenType.AND) return "Keyword(and)";
		if (tok.Type == TokenType.OR) return "Keyword(or)";
		if (tok.Type == TokenType.NOT) return "Keyword(not)";
		if (tok.Type == TokenType.NEW) return "Keyword(new)";
		if (tok.Type == TokenType.ISA) return "Keyword(isa)";
		return tok.Text;
	}

	// Format an error in the 1.x style: "got X where Y is required"
	private String GotExpected(String expected) {
		return StringUtils.Format("got {0} where {1} is required", TokenDescription(_current), expected);
	}

	// Report an error.  Only the first error is kept.
	public void ReportError(String message) {
		if (Error.IsNull()) Error = ErrorTypes.CompilerError(message, FileName, _current.Line);
	}

	// Check if any errors occurred
	public Boolean HadError() {
		return !Error.IsNull();
	}
}

}
