// GRFON (General Recursive Format Object Notation)
//
// GRFON is a simpler, gentler file format designed to be
// especially human-editable.
// https://github.com/JoeStrout/grfon

// Flag to control whether strings "true" and "false" should be
// returned as 1 or 0, or left as strings.
interpretTrueAndFalse = false

// Similar flag for string "null".
interpretNull = true

// hexToInt: convert a string containing a hexadecimal number.
//	Supports both uppercase and lowercase for digits A-F.
//	Example: hexToInt("002A") 	// returns 42
//	Returns an error if s is empty or contains a non-hex character.
hexToInt = function(s)
	"Convert a hexadecimal string to a number; return an error if invalid."
	if not s then return err("hexToInt: empty string")
	result = 0
	for c in s
		if not _hexDigitMap.hasIndex(c) then return err("hexToInt: invalid hex digit '" + c + "'")
		result = result * 16 + _hexDigitMap[c]
	end for
	return result
end function

// parse: convert a GRFON string into a MiniScript value (which could
//	include a list or map of other values).  This is the main entry point
//	for reading GRFON data and converting it to native form.
//	Example: parse("42")		// returns 42
parse = function(grfonString)
	"Convert a GRFON string (or RawData) into a MiniScript value."
	if intrinsics.hasIndex("RawData") and grfonString isa RawData then grfonString = grfonString.utf8
	p = new Parser
	return p.parse(grfonString)
end function


// Escape any special characters in the given string by preceeding
// them with backslashes.  In addition: a newline becomes \n; a
// carriage return becomes \r; and a tab becomes \t.
// Note that by the special `://` rule, these characters are not escaped,
// even though in any other combination, `:` and `//` are special.
escape = function(s)
	"Return the given string with GRFON special characters backslash-escaped."
	for i in _escapeIndexes
		s = s.replace(_escapeFrom[i], _escapeTo[i])
	end for
	s = s.replace("//", "\/\/")
	s = s.replace("\:\/\/", "://")
	return s
end function

// unescape: replace backslash sequences in the given string.
//	Example: unescape("\t")		// returns char(9)
unescape = function(s)
	"Return the given string with backslash escape sequences replaced."
	result = []
	i = 0
	maxi = s.len
	while i < maxi
		di = 1
		if s[i] == "\" then
			di = 2
			c = s[i+1]
			if c == "b" then
				result.push char(8)
			else if c == "t" then
				result.push char(9)
			else if c == "n" then
				result.push char(10)
			else if c == "f" then
				result.push char(12)
			else if c == "r" then
				result.push char(13)
			else if c == "u" then
				// Unicode code point (must always be 4 digits)
				hex = s[i+2:i+6]
				result.push char(hexToInt(hex))
				di = 6
			else
				result.push c
			end if
		else
			result.push s[i]
		end if
		i = i + di
	end while
	return result.join("")
end function

toGRFON = function(value, compact=false, indent=0, topLevel=true)
	"Convert a MiniScript value to a GRFON string, optionally in compact form."
	if @value isa funcRef then return "<function>"
	if value == null then return "null"
	if value isa number then return str(value)
	if value isa string then return _stringToGRFON(value)
	if value isa list then return _listToGRFON(value, compact, indent, topLevel)
	if value isa map then return _mapToGRFON(value, compact, indent, topLevel)
end function

//----------------------------------------------------------------------
// Stuff below is internal implementation; 
// most users don't need to poke around here.

cr = char(13)
lf = char(10)

// Parsing GRFON

Parser = {}
Parser.source = ""
Parser._sourceLen = 0
Parser._p = 0		// index of next character to consume in source

Parser.init = function(source)
	"Set the source string for this parser to read."
	self.source = source
	self._sourceLen = source.len
end function

// Parser.parse: main entry point for parsing GRFON data.
//  source may be either a string, or a list of strings.
//  Returns a MiniScript value: string, number, list, or map.
//  Note that a collection with some key/value pairs and also
//	some unkeyed values, will return the unkeyed values as
//	a list keyed by "_".
Parser.parse = function(source=null)
	"Parse the source (a string or list of lines) and return the resulting value."
	if source isa list then source = source.join(char(10))
	if source != null then self.init source
	self._p = 0
	return self._parseElement
end function

whitespace = " " + char(9) + cr + lf
Parser._skipWhitespace = function
	"Advance past any whitespace and // comments."
	while self._p < self._sourceLen
		if self.source[self._p : self._p + 2] == "//" then
			self._skipToEOL
		else if whitespace.indexOf(self.source[self._p]) != null then
			self._p += 1
		else
			break
		end if
	end while
end function

Parser._skipToEOL = function
	"Advance past the end of the current line."
	while self._p < self._sourceLen
		c = self.source[self._p]
		self._p += 1
		if c == cr or c == lf then break
	end while
end function

Parser._parseElement = function(asValue=false)
	"Parse and return one element (value or collection) from the current position."
	result = null
	// While we have only one item, with no key or semicolon, result is that item
	// itself (which may be a list or map!), rather than a collection of items.
	resultIsLoneItem = false
	while true
		self._skipWhitespace
		if self._p >= self._sourceLen then return result
		if self.source[self._p] == "}" then
			// done with current collection
			if not asValue then self._p += 1
			return result
		end if
		if self.source[self._p] == "{" then
			// nested collection
			self._p += 1
			tok = self._parseElement
			if tok == null then tok = {}  // (interpret {} as an empty map)
			if self._p < self._sourceLen and self.source[self._p] == "{" then
				self._p += 1
			end if
		else
			tok = self._parseValue
		end if
		if asValue then return tok
		// (Note that tok may be null here, if there's a literal null in the data.)
		next = ""
		self._skipWhitespace
		if self._p < self._sourceLen then next = self.source[self._p]
		if resultIsLoneItem then
			// Now that we have a second item, we need an actual collection.
			result = [result]
			resultIsLoneItem = false
		end if
		if next == ":" then			// key:value pair
			self._p += 1		// skip colon
			tok2 = self._parseElement(true)
			if result == null then
				result = {}
			else if result isa list then
				result = {"_": result}
			end if
			result[tok] = tok2
			self._skipWhitespace
			if self._p < self._sourceLen and self.source[self._p] == ";" then
				self._p += 1
			end if
		else						// unkeyed item
			if result == null and next == ";" then
				result = [tok]
			else if result == null then
				result = tok
				resultIsLoneItem = true
			else if result isa list then
				result.push tok
			else if result.hasIndex("_") then
				// Mixed keyed+unkeyed collection: accumulate unkeyed items under "_"
				result["_"].push tok
			else
				result["_"] = [tok]
			end if
			if next == ";" then self._p += 1	// skip semicolon
			if next == "" then return result
		end if
	end while
end function

Parser._parseValue = function
	"Parse and return a single scalar value (number, string, or null)."
	self._skipWhitespace
	if self._p >= self._sourceLen then return null
	c = self.source[self._p]
	if c == "}" then return null
	strAndEsc = self._getStringAndEsc()
	s = strAndEsc[0]
	if interpretTrueAndFalse then
		if s == "true" then return true
		if s == "false" then return false
	end if
	if interpretNull and s == "null" then return null
	if strAndEsc[1] then
		s = unescape(s)
	else
		numVal = val(s)
		if s == "0" or numVal != 0 then return numVal
	end if
	return s
end function

// Get a string literal from the source.  Stop at the delimiter
// so the caller can see if it is a ":" or "}" or whatever.
// Return [raw string, anyEscape].
_delims = ":;}" + cr + lf
Parser._getStringAndEsc = function
	"Read raw text up to the next delimiter; return [text, whether it had escapes]."
	startPos = self._p
	anyEscape = false
	while self._p < self._sourceLen
		c = self.source[self._p]
		if c == ":" and self.source[self._p:self._p+3] == "://" then
			self._p += 3
			continue
		end if
		if _delims.indexOf(c) != null then break
		if c == "/" and self.source[self._p:self._p+2] == "//" then break
		self._p += 1
		if c == "\" then
			anyEscape = true
			self._p += 1
		end if
	end while
	result = self.source[startPos : self._p]
	return [result, anyEscape]
end function

// Get a string literal from the source.  Stop at the delimiter
// so the caller can see if it is a ":" or "}" or whatever.
// Automatically unescape the string, and return it.
Parser._parseString = function
	"Read text up to the next delimiter and return it, unescaped."
	strAndEsc = self._getStringAndEsc
	if strAndEsc[1] then return unescape(strAndEsc[0])
	return strAndEsc[0]
end function

// Generating GRFON

_stringToGRFON = function(s)
	"Convert a string to GRFON, such that it will be read back as the same string."
	// Any escape keeps a string from being read as null or a number.
	if s == "null" then return "nu\ll"
	result = escape(s)
	// Note: this check for numbers must match the one in Parser._parseValue.
	// We also escape a leading space, which would otherwise be skipped.
	if s == "0" or val(s) != 0 or s[:1] == " " then result = "\" + result
	return result
end function

_listToGRFON = function(lst, compact, indent, topLevel=false)
	"Convert a list to GRFON."
	// An empty string is only seen as an item if there is a semicolon both
	// before and after it.  So if we have any of those, then use semicolons
	// even when not in compact mode.
	anyEmpty = lst.indexOf("") != null
	if compact then
		ws = "; "
	else
		ws = ";" * anyEmpty + _eol + "  "*(indent+1)*(not topLevel)
	end if
	parts = []
	if not topLevel then
		parts.push "{"
		if not compact then parts.push _eol + "  "*(indent+1)
	end if
	nextIndent = indent + (not topLevel)
	first = true
	for item in lst
		if first then first = false	else parts.push ws
		parts.push toGRFON(item, compact, nextIndent, false)
	end for
	// With only one item, we need a semicolon to show that this is a list.
	if lst.len == 1 or anyEmpty then parts.push ";"
	if not topLevel then
		if not compact then parts.push _eol + "  " * indent
		parts.push "}"
	end if
	return join(parts, "")
end function

_mapToGRFON = function(m, compact, indent, topLevel=false)
	"Convert a map to GRFON."
	if compact then
		ws = "; "
	else
		ws = (_eol + "  "*(indent+1)*(not topLevel))
	end if
	parts = []
	if not topLevel then
		parts.push "{"
		if not compact then parts.push ws
	end if
	nextIndent = indent + (not topLevel)
	first = true
	needSemicolon = false  // true when the last value was an empty string
	for kv in m
		if first then
			first = false
		else
			if needSemicolon and not compact then parts.push ";"
			parts.push ws
		end if
		parts.push toGRFON(kv.key, true, nextIndent, false) +
		": " + toGRFON(kv["value"], compact, nextIndent, false)
		needSemicolon = (kv["value"] == "")
	end for
	if needSemicolon then parts.push ";"
	if not topLevel then
		if not compact then parts.push _eol + "  " * indent
		parts.push "}"		
	end if
	return join(parts, "")
end function

_escapeFrom = ["\", """", ":", ";", "{", "}", char(8), char(9), char(10), char(12), char(13)]
_escapeTo = ["\\", "\""", "\:", "\;", "\{", "\}", "\b","\t","\n","\f","\r"]
_escapeIndexes = _escapeFrom.indexes
freeze _escapeFrom
freeze _escapeTo
freeze _escapeIndexes
_eol = char(10)

//----------------------------------------------------------------------
// Unit tests (run when you load & run this script directly).
runUnitTests = function
	"Run unit tests on this module, printing any failures."
	print "Unit testing: grfon"
	
	errorCount = 0
	assertEqual = function(actual, expected)
		"Report a test failure if actual does not equal expected."
		if actual != expected then
			print "Unit test failure: expected " + expected + ", got " + actual
			outer.errorCount = errorCount + 1
		end if
	end function
	assertEqualEither = function(actual, expected, expected2)
		"Report a test failure if actual equals neither expected nor expected2."
		if actual != expected and actual != expected2 then
			print "Unit test failure: expected " + expected + ", got " + actual
			outer.errorCount = errorCount + 1
		end if
	end function
	
	assertEqual escape("foo"+char(9)+"bar"), "foo\tbar"
	assertEqual unescape("foo\tbar"), "foo"+char(9)+"bar"
	assertEqual escape("http://foo"), "http://foo"  // NOTE: not escaped!
	assertEqual escape("foo: //bar"), "foo\: \/\/bar"
	assertEqual unescape("http\:\/\/foo"), "http://foo"
	
	// Note: the order of key/value pairs in a dictionary is undefined.
	// So, it's a bit hard to unit test, as the order in which they appear
	// in GRFON isn't defined either.
	s = toGRFON([1, 2, "foo"], true)
	assertEqual s, "1; 2; foo";
	s = toGRFON([1, 2, "foo"])
	assertEqual escape(s), "1\n2\nfoo"
	d = {1:"one", 2:"two", "three":"san"}
	s = toGRFON(d, true)
	//assertEqual s, "1: one; 2: two; three: san"
	assertEqual s.indexOf("1: one") != null, true
	assertEqual s.indexOf("2: two") != null, true
	assertEqual s.indexOf("three: san") != null, true
	assertEqual s.split(";").len, 3
	s = toGRFON(d)
	//assertEqual s, unescape("1: one\n2: two\nthree: san")
	assertEqual s.indexOf("1: one") != null, true
	assertEqual s.indexOf("2: two") != null, true
	assertEqual s.indexOf("three: san") != null, true
	assertEqual s.split(unescape("\n")).len, 3
	d = [0, [1], [1,2]]
	s = toGRFON(d)
	assertEqual s, unescape("0\n{\n  1;\n}\n{\n  1\n  2\n}")
	d = {"foo":[1, 2, 3], "bar":"baz"}
	s = toGRFON(d, true)
	//assertEqual s, "foo: {1; 2; 3}; bar: baz"
	assertEqual s.indexOf("foo: {1; 2; 3}") != null, true
	assertEqual s.indexOf("bar: baz") != null, true
	assertEqual s.split(";").len, 4
	
	p = new Parser
	p.init("   true")
	assertEqual p.parse, "true"
	
	assertEqual parse("abc"), "abc"
	assertEqual parse(char(13) + "42"), 42
	assertEqual parse("-123.45"), -123.45
	assertEqual parse(".5"), 0.5
	assertEqual parse("12 // foo"), 12
	assertEqual parse("// foo" + cr + "34"), 34
	assertEqual parse("1; 2; foo"), [1, 2, "foo"]
	assertEqual parse("1:one; 2:two"), {1:"one", 2:"two"}
	assertEqual parse("\tHello, \""Bob\""."), char(9) + "Hello, ""Bob""."
	assertEqual parse("42.000"), 42
	assertEqual parse("\42.000"), "42.000"  // <--- how to keep a number as a string!
	assertEqual parse("foo:{1; 2; 3}; bar:baz"), {"foo":[1, 2, 3], "bar":"baz"}
	
	// An empty {} could be interpreted as a list or map, and the choice
	// is rather arbitrary.  But we choose to have it return a map
	assertEqual parse("{}"), {}
	assertEqual parse("1; 2; {}; 4"), [1, 2, {}, 4]
	
	// If a collection has both keyed and unkeyed values, the latter
	// are returned as a list under "_".
	d = parse([
		"	foo: bar",
		"	42",
		"	61",
		"	hike!"])
	assertEqual d.foo, "bar"
	assertEqual d["_"], [42, 61, "hike!"]
	
	// URLs, more specifically any occurrence of `://`, are parsed
	// as simple strings even if not backslash-escaped.
	assertEqual parse("https://miniscript.org"), "https://miniscript.org"
	assertEqual parse([
		"{", 
		"   url: https://miniscript.org",
		"}"]),
	  { "url" : "https://miniscript.org" }
	
	// Fixed bug with 3 lines of comments throwing Runtime Error
	assertEqual parse("//" + cr + "foo:42"), {"foo": 42}
	assertEqual parse("//" + cr + "//" + cr + "foo:42"), {"foo": 42}
	assertEqual parse("//" + cr + "//" + cr + "//" + cr + "foo:42"), {"foo": 42}
	
	// Fixing bug with two line breaks after a comment making the "{" character a part of the key
	assertEqual parse("//" + cr + cr + "{foo:42}"), {"foo": 42}
	
	// Check a malformed GRFON input, where a key:value pair is missing
	// the value.
	d = parse([
	    "foo: bar",
		 "baz: {",
		 "	this is the bug: //right here",
		 "}",
		 "bamf: 42"])
	assertEqual d.foo, "bar"
	assertEqual d.bamf, 42
	assertEqual d.baz["this is the bug"], null
	
	// toGRFON() should escape { and } inside strings
	s = toGRFON("a {b} c")
	assertEqual s, "a \{b\} c"
	assertEqual parse(s), "a {b} c"

	// Multiple newline-separated unkeyed sub-collections should return a list,
	// not merge the first sub-collection's keys into the parent.
	d = parse([
		"systems: {",
		"  {",
		"    name: Reactor",
		"    maxPower: 8",
		"  }",
		"  {",
		"    name: Doors",
		"    maxPower: 1",
		"  }",
		"}"])
	assertEqual d.systems isa list, true
	assertEqual d.systems.len, 2
	assertEqual d.systems[0].name, "Reactor"
	assertEqual d.systems[1].name, "Doors"

	// The same goes for a list of lists.
	d = [[4, 3], [5, 6]]
	assertEqual toGRFON(d), unescape("{\n  4\n  3\n}\n{\n  5\n  6\n}")
	assertEqual parse(toGRFON(d)), d
	assertEqual parse(toGRFON(d, true)), d
	d = {"foo": [[4, 3], [5, 6], [7, 8]]}
	assertEqual parse(toGRFON(d)), d
	assertEqual parse(toGRFON(d, true)), d

	// When a collection has both keyed and unkeyed values, and the first
	// is an unkeyed sub-collection, that should stay intact too.
	assertEqual parse(["{4; 3}", "foo: bar"]), {"_": [[4, 3]], "foo": "bar"}
	assertEqual parse(["{a: 1}", "foo: bar"]), {"_": [{"a": 1}], "foo": "bar"}
	assertEqual parse(["foo: bar", "42;", "61"]), {"foo": "bar", "_": [42, 61]}

	// A null in a collection is an item like any other.  And the string "null"
	// is not the same thing as null.
	assertEqual parse("a; null; b"), ["a", null, "b"]
	assertEqual parse(["a", "null", "b"]), ["a", null, "b"]
	assertEqual parse(["null", "a"]), [null, "a"]
	assertEqual parse(["null", "null"]), [null, null]
	assertEqual parse(["null", "foo: bar"]), {"_": [null], "foo": "bar"}
	assertEqual parse("null"), null
	assertEqual parse(toGRFON("null")), "null"

	// Escape strings that look like numbers, but not any others.
	assertEqual toGRFON("10"), "\10"
	assertEqual toGRFON("x10"), "x10"
	assertEqual toGRFON("-x"), "-x"

	// A trailing semicolon marks a list, even with only one item.
	assertEqual parse("5;"), [5]
	assertEqual parse("5"), 5
	assertEqual toGRFON([5], true), "5;"
	assertEqual toGRFON({"foo": [5]}, true), "foo: {5;}"

	// Check that various lists survive a round trip, at top level and nested.
	for lst in [[5], ["a"], [null], ["null"], [""], [{"a": 1}], [[5]], [[4, 3]], [[[5]]], [{}],
	  ["a", null, "b"], [null, "a"], ["a", null], [null, null], ["null", "a"], [[null], null],
	  [{"a": null}, {"null": 1}], [{"a": [1]}, {"a": [1, 2]}], ["http://foo"],
	  // empty strings, in various positions:
	  ["", "a"], ["a", "", "b"], ["a", ""], ["", ""], [{"a": 1}, "", [2, 3], ""],
	  [{"a": ""}, {"a": "", "b": 1}, {"b": 1, "a": ""}, {"": 1}, {"": ""}, {"a": 1, "": ""}],
	  // strings that look like numbers, or start with a space:
	  ["10", 10], ["0", "007", "-5", "+5", ".5", "1e3", "42.000"], [{"10": "10"}, {10: 10}],
	  ["10 apples", "3D", "2026-12-27", "10:30", "-", "-x", "inf", "nan", "infinity", "0x1F"],
	  [" "], ["a", " ", "b"], [" 10", " x ", "x "], [{"a": " ", "b": 1}]]
		for compact in [false, true]
			assertEqual parse(toGRFON(lst, compact)), lst
			assertEqual parse(toGRFON({"foo": lst, "bar": 1}, compact)), {"foo": lst, "bar": 1}
		end for
	end for

	if errorCount == 0 then
		print "All tests passed.  Fus Ro Dah!"
	else
		print errorCount + " error" + "s" * (errorCount!=1) + " found."
	end if
		
end function

if locals == globals then runUnitTests
