// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: Lexer.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// Hand-written lexer for MiniScript
// Simple expression tokenizer (to be expanded for full MiniScript grammar)

#include "LangConstants.g.h"
#include "ErrorTypes.g.h"

namespace MiniScript {

// DECLARATIONS

// Represents a single token from the lexer
struct Token {
	public: TokenType Type;
	public: String Text;
	public: Double DoubleValue;
	public: Int32 Line;
	public: Int32 Column;
	public: Boolean AfterSpace; // True if whitespace preceded this token
	public: Token() : Type(TokenType::END_OF_INPUT), DoubleValue(0), Line(0), Column(0), AfterSpace(false) {}

	public: Token(TokenType type, String text, Int32 line, Int32 column);
}; // end of struct Token

// Unicode characters that are easily confused with MiniScript operators or
// quotes, and tend to sneak in when code is copied from a word processor,
// web page, or typeset document.  Outside of string literals and comments,
// the lexer reports these as errors, suggesting the ASCII replacement.
// To catch another such character, just add a line to Init.
class Confusables {
	private: static List<Int32> _codes; // Unicode code point
	private: static List<String> _names; // human-readable name
	private: static List<String> _fixes; // suggested replacement

	private: static void Init();

	private: static void Add(Int32 code, String name, String fix);

	// Return the table index of the given character, or -1 if it is not
	// a confusable character.
	public: static Int32 IndexOf(Char c);

	// Return the error message for the character at the given table index,
	// e.g.: invalid character '−' (U+2212 minus sign); use '-' instead
	public: static String ErrorMessage(Int32 index);
}; // end of struct Confusables

struct Lexer {
	private: String _input;
	private: Int32 _position;
	private: Int32 _line;
	private: Int32 _column;
	public: Value Error;
	public: String FileName; // source file name, for error locations ("" if unnamed)
	public: Lexer() {}

	public: Lexer(String source);

	// Peek at current character without advancing
	private: Char Peek();

	// Advance to next character
	private: Char Advance();

	public: static Boolean IsDigit(Char c);
	
	public: static Boolean IsWhiteSpace(Char c);
		
	public: static Boolean IsIdentifierStartChar(Char c);

	public: static Boolean IsIdentifierChar(Char c);

	// Return the token type for the given word: the keyword's own type if it is
	// a keyword, or TokenType.IDENTIFIER if it is not.
	public: static TokenType KeywordType(String text);

	// Return whether the given word is a keyword (and so can't be used as a
	// variable, parameter, or member name).
	public: static Boolean IsKeyword(String text);

	// Skip whitespace (but not newlines, which may be significant)
	// Returns true if any whitespace was skipped
	private: Boolean SkipWhitespace();

	// Get the next token from _input
	public: Token NextToken();

	// Record a compiler error.  Only the first error is kept.
	public: void ReportError(String message);

	public: Boolean HadError();
}; // end of struct Lexer

// INLINE METHODS

inline Boolean Lexer::IsDigit(Char c) {
	return '0' <= c && c <= '9';
}
inline Boolean Lexer::IsWhiteSpace(Char c) {
	// Also treat zero-width space (U+200B) and BOM (U+FEFF) as whitespace;
	// they are invisible, and some editors (e.g. Unity) insert them.
	return UnicodeCharIsWhitespace((long)c) || c == 0x200B || c == 0xFEFF;
}
inline Boolean Lexer::IsIdentifierStartChar(Char c) {
	return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'
	    || ((int)c > 127 && !IsWhiteSpace(c) && Confusables::IndexOf(c) < 0));
}
inline Boolean Lexer::IsIdentifierChar(Char c) {
	return IsIdentifierStartChar(c) || IsDigit(c);
}
inline Boolean Lexer::SkipWhitespace() {
	Boolean skipped = Boolean(false);
	while (_position < _input.Length()) {
		Char ch = _input[_position];
		if (ch == '\n') break;  // newlines are significant
		if (!IsWhiteSpace(ch)) break;
		Advance();
		skipped = Boolean(true);
	}
	return skipped;
}

} // end of namespace MiniScript
