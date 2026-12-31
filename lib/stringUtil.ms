// String Utilities.
//	This module adds some additional methods to the `string` type.

// Small words we don't capitalize in titleCase.
// This set is from the U.S. Government Printing Office Style Manual:
smallWords = ["a", "an", "the", "at", "by", "for", "in", "of", "on", "to", "up", "and", "as", "but", "or", "nor"]

TAB = char(9)
CR = char(13)
LF = char(10)

// Common whitespace characters.  Note that there are lots more defined
// in Unicode, but they are not commonly used (at least in Mini Micro).
whitespace = " " + TAB + CR + LF

// capitalized: return the given string with the first letter in
// uppercase, and the rest of the word returned as-is.
//
// Examples:
//		"hello".capitalized			// returns "Hello"
//		"miniScript".capitalized	// returns "MiniScript"
string.capitalized = function
	"Return this string with its first letter in uppercase."
	if self.len < 2 then return self.upper
	return self[0].upper + self[1:]
end function

// titleCase: capitalize each word in the string, except for
// small words (defined in stringUtil.smallWords) that are
// not the first or last word of the string.
//
// Example:
//		"a tale of two cities".titleCase	// returns "A Tale of Two Cities"
string.titleCase = function(delimiter=" ")
	"Return this string with each word capitalized, except small words in the middle."
	words = self.split(delimiter)
	for i in words.indexes
		if i == 0 or i == words.len-1 or smallWords.indexOf(words[i]) == null then
			words[i] = words[i].capitalized
		end if
	end for
	return words.join(delimiter)
end function

// startsWith: return true if this string starts with the given substring.
string.startsWith = function(s)
	"Return whether this string starts with the given substring."
	return self.len >= s.len and self[:s.len] == s
end function

// endsWith: return true if this string ends with the given substring.
string.endsWith = function(s)
	"Return whether this string ends with the given substring."
	return self.len >= s.len and self[-s.len:] == s
end function

// contains: return true if this string contains the given substring anywhere.
string.contains = function(s)
	"Return whether this string contains the given substring."
	return self.indexOf(s) != null
end function

// isNumeric: returns true if this string is a valid number like "-3.1415".
// You should be able to get a valid value out of val() whenever this is true.
string.isNumeric = function
	"Return whether this string is a valid number, like -3.1415."
	state = "PRENUM"
	for c in self
		if state == "PRENUM" then
			if c <= " " then continue
			if c == "+" or c == "-" or ("0" <= c <= "9") then
				state = "WHOLEPART"
			else if c == "." then
				state = "DECPART"
			else
				return false
			end if
		else if state == "WHOLEPART" then
			if "0" <= c <= "9" then continue
			if c == "." then
				state = "DECPART"
			else if c == "E" then
				state = "PREEXP"
			else
				return false
			end if
		else if state == "DECPART" then
			if "0" <= c <= "9" then continue
			if c == "E" then state = "PREEXP" else return false
		else if state == "PREEXP" then
			if c == "+" or c == "-" or ("0" <= c <= "9") then
				state = "EXPONENT"
			else
				return false
			end if
		else if state == "EXPONENT" then
			if "0" <= c <= "9" then continue
			return false
		end if
	end for
	return state != "PRENUM" and state != "PREEXP"
end function

// lastIndexOf: returns the *last* index of the given substring, optionally
// before a given index.  Returns null if not found.
// Examples:
//		"Hello".lastIndexOf("l")		// returns 3
//		"Hello".lastIndexOf("l", 3)		// returns 2
string.lastIndexOf = function(substr, beforeIdx=null)
	"Return the last index of the given substring (optionally before beforeIdx), or null."
	sslen = substr.len
	if beforeIdx == null then i = self.len - sslen else i = beforeIdx - 1
	while i >= 0
		if self[i:i+sslen] == substr then return i
		i -= 1
	end while
	return null
end function

// pad: return this string, padded (and optionally cut) to a desired length.
string.pad = function(length, padChar=" ", cutIfTooLong=true)
	"Return this string padded (and optionally cut) to the given length."
	if self.len > length then
		if cutIfTooLong then return self[:length]
	else if self.len < length then
		return self + padChar * (length - self.len)
	end if
	return self
end function

// trim: remove any leading and trailing characters that are in the given set.
// Example:
//		"  hello ".trim		// returns "hello"
string.trim = function(charsToRemove=null)
	"Return this string without leading and trailing whitespace (or the given characters)."
	if not self then return self
	if charsToRemove == null then charsToRemove = whitespace
	len = self.len
	p0 = 0
	while p0 < len and charsToRemove.indexOf(self[p0]) != null
		p0 = p0 + 1
	end while
	p1 = self.len - 1
	while p1 >= p0 and charsToRemove.indexOf(self[p1]) != null
		p1 = p1 - 1
	end while
	return self[p0:p1+1]
end function

// trimRight: remove any trailing characters that are in the given set.
// Example:
//		"  hello ".trimRight		// returns "  hello"
string.trimRight = function(charsToRemove=null)
	"Return this string without trailing whitespace (or the given characters)."
	if not self then return self
	if charsToRemove == null then charsToRemove = whitespace
	p1 = self.len - 1
	while p1 >= 0 and charsToRemove.indexOf(self[p1]) != null
		p1 = p1 - 1
	end while
	return self[:p1+1]
end function

// trimLeft: remove any leading characters that are in the given set.
// Example:
//		"  hello ".trimLeft		// returns "hello "
string.trimLeft = function(charsToRemove=null)
	"Return this string without leading whitespace (or the given characters)."
	if not self then return self
	if charsToRemove == null then charsToRemove = whitespace
	len = self.len
	p0 = 0
	while p0 < len and charsToRemove.indexOf(self[p0]) != null
		p0 = p0 + 1
	end while
	return self[p0:]
end function

// string.compress: replaces any runs of a given character with a 
// single instance of that character.
// Example:
//		"Hi!!! Bob!!".compress("!")  // returns "Hi! Bob!"
string.compress = function(charToCompress=" ")
	"Return this string with each run of the given character replaced by just one."
	s = self
	prevLen = -1
	charTimes2 = charToCompress + charToCompress
	while true
		s = s.replace(charTimes2, charToCompress)
		if s.len == prevLen then break
		prevLen = s.len
	end while
	return s
end function

// ellideEnd: shortens a string (if needed) by cutting and adding
// an ellipsis to the end.
// Example:
//		"Hello World".ellideEnd(6)	// returns "Hello…"
string.ellideEnd = function(maxLength=10)
	"Return this string shortened to maxLength if needed, with an ellipsis at the end."
	if self.len <= maxLength then return self
	return self[:maxLength-1] + "…"
end function

// ellideMiddle: shortens a string (if needed) by adding an ellipsis
// to the middle, cutting out the middle part of the string.
// Example:
//		"Hello World".ellideMiddle(6)	// returns "He…rld"
string.ellideMiddle = function(maxLength=10)
	"Return this string shortened to maxLength if needed, with an ellipsis in the middle."
	if self.len <= maxLength then return self
	return self[:ceil(maxLength/2)-1] + "…" + self[-maxLength/2:]
end function

string.reverse = function
	"Return this string with its characters in reverse order."
	chars = self.split("")
	for i in range(0, chars.len/2-1)
	    negi = -1 - i
		temp = chars[i]
		chars[i] = chars[negi]
		chars[negi] = temp
	end for
	return chars.join("")
end function

// splitLines: split this string into lines, based on any of the 
// common line break patterns (CR, LF, and CRLF).  Note that it
// assumes only ONE of these patterns is used, not some crazy mix.
string.splitLines = function
	"Return a list of the lines in this string, split on CR, LF, or CRLF."
	lines = []
	if self.indexOf(CR+LF) != null then
		lines = self.split(CR+LF)
	else if self.indexOf(CR) != null then
		lines = self.split(CR)
	else
		lines = self.split(LF)
	end if
	return lines
end function

// Wrap the given string on word breaks (spaces) to
// fit in the given width.  Return as a list of strings.
// Parameters:
//		self: string to wrap
//		width: character limit per line; defaults to 67
string.wrap = function(width=67)
	"Return a list of lines, word-wrapping this string to the given width."
	if self == "" then return [""]
	result = []
	for s in self.split(char(13))
		while s
			if s.len <= width then
				result.push s
				break
			end if
			foundCut = false
			for i in range(width, 0, -1)
				if s[i] == " " then
					result.push s[:i]
					s = s[i+1:]
					foundCut = true
					break
				end if
			end for
			if not foundCut then
				// Couldn't find a space to cut on...
				// so, out of desperation, just cut at width
				result.push s[:width]
				s = s[width:]
			end if
		end while
	end for
	return result
end function

// cipher: apply a map to every character in the string.  This
// can be used to make a simple substitution cipher (though it
// could also be used to replace special characters with HTML
// entity codes, etc.).
string.cipher = function(charMap)
	"Return this string with each character replaced according to the given map."
	chars = self.split("")
	for i in chars.indexes
		c = chars[i]
		if charMap.hasIndex(c) then chars[i] = charMap[c]
	end for
	return chars.join("")
end function

// rot13: apply the classic (and very simple) substitution cipher
// of replacing each letter with the letter 13 positions away from
// it in the alphabet.  Note that if you apply rot13 twice, you 
// get back the original string.
string.rot13 = function
	"Return this string with each letter replaced by the letter 13 places away."
	if not outer.hasIndex("rot13map") then
		outer.rot13map = {}
		c0 = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
		c1 = "nopqrstuvwxyzabcdefghijklmNOPQRSTUVWXYZABCDEFGHIJKLM"
		for i in c0.indexes
			rot13map[c0[i]] = c1[i]
		end for
	end if
	return self.cipher(rot13map)
end function

// hexStr: convert an integer value to a hexadecimal string.
// Returns any negative value as "0" (padded to the given number
// of digits).  Oversized values will return more digits than
// padToLength.  Example:
//   hexStr(123, 4) --> "007B"
hexStr = function(val, padToLength=2, lowercase=false)
	"Convert an integer to a hexadecimal string, padded to the given number of digits."
	digits = "0123456789ABCDEF"
	val = floor(val)
	if val < 0 then return "0" * padToLength
	result = []
	while val > 0
		result.insert 0, digits[val % 16]
		val = floor(val / 16)
	end while
	result = result.join("")
	if result.len < padToLength then result = "0" * (padToLength - result.len) + result
	if lowercase then result = result.lower
	return result
end function

// hexVal: convert a hexadecimal string to a number.
// Example:
//	hexVal("007B") --> 123
hexVal = function(hexstr)
	"Convert a hexadecimal string to a number."
	result = 0
	digits = "0123456789ABCDEF"
	for c in hexstr
		cval = digits.indexOf(c.upper)
		if cval == null then break
		result = result * 16 + cval
	end for
	return result
end function


if intrinsics.hasIndex("RawData") then
	
	// urlEncode: Encode a string so it can be used as a URL query
	// parameter.
	string.urlEncode = function
		"Return this string encoded for use as a URL query parameter."
		urlSafeChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ" +
		  "abcdefghijklmnopqrstuvwxyz0123456789-_.~"
		bytes = new RawData
		bytes.resize self.len * 3
		len = bytes.setUtf8(0, self)
		result = []
		for i in range(0, len-1)
			b = bytes.byte(i)
			c = char(b)
			if urlSafeChars.contains(c) then
				result.push c
			else
				result.push "%" + hexStr(b, 2)
			end if
		end for
		return result.join("")
	end function
	
	// urlDecode: convert a URL-encoded string back into plain text.
	string.urlDecode = function
		"Return this URL-encoded string decoded back into plain text."
		bytes = new RawData
		bytes.resize self.len + 2 * (self.split("%").len - 1)
		i = 0		// where we are in self (input)
		j = 0		// where we are in bytes (output)
		while i < self.len
			c = self[i]
			if c == "%" then
				hexStr = self[i+1:i+3]
				i = i + 3
				bytes.setByte j, hexVal(hexStr)
			else
				bytes.setByte j, c.code
				i = i + 1
			end if
			j = j + 1
		end while
		return bytes.utf8(0, j)
	end function

end if

// between: find a string between two substrings.  This can be 
// used, for example, to find text between two HTML tags.
string.between = function(startTag, endTag, after=null)
	"Return the text between the given start and end substrings (or null)."
	if startTag == "" then
		pos0 = 0
	else
		pos0 = self.indexOf(startTag, after)
	end if
	if pos0 == null then return null
	pos0 = pos0 + startTag.len
	if endTag == "" then
		pos1 = self.len
	else
		pos1 = self.indexOf(endTag, pos0-1)
	end if
	if pos1 == null then return null
	return self[pos0:pos1]
end function


// editDistance: return the Levenshtein distance, aka the edit 
// distance, between the two strings.  That's the number of 
// insertions, deletions, or changes required to make one string
// match the other.  A result of 0 means the strings are
// identical; higher values mean more different.
string.editDistance = function(s2)
	"Return the Levenshtein (edit) distance between this string and s2."
	n = self.len
	m = s2.len
	if n == 0 then return m
	if m == 0 then return n
	
	s1chars = self.split("")
	s2chars = s2.split("")
	d = range(0, m)	
	lastCost = 0
	
	for i in range(1, n)
		s1char = s1chars[i-1]
		lastCost = i
		jMinus1 = 0
		for j in range(1, m)
			if s1char == s2chars[jMinus1] then cost = 0 else cost = 1
			
			// set nextCost to the minimum of the following three possibilities:
			a = d[j] + 1
			b = lastCost + 1
			c = cost + d[jMinus1]
			
			if a < b then
				if c < a then nextCost = c else nextCost = a
			else
				if c < b then nextCost = c else nextCost = b
			end if
			
			d[jMinus1] = lastCost
			lastCost = nextCost
			jMinus1 = j
		end for
		d[m] = lastCost
	end for
	
	return nextCost
end function

// string.fill: substitute values from args (a map or list) into
// this string at places identified by {key}.  Use {{ and }} for a
// literal { or }.  A {key} not found in args is left as it is.
// (See string.match for the inverse operation.)
string.fill = function(args)
	"Return this string with each {key} replaced by the corresponding value in args, and {{ and }} by { and }."
	s = self
	result = []
	i = 0
	while i < s.len
		// copy everything up to the next brace
		j = s.indexOf("{", i-1)
		k = s.indexOf("}", i-1)
		if j == null or (k != null and k < j) then j = k
		if j == null then
			result.push s[i:]
			break
		end if
		if j > i then result.push s[i:j]
		i = j
		c = s[i]
		if s[i+1:i+2] == c then		// {{ or }}
			result.push c
			i += 2
			continue
		end if
		close = null
		if c == "{" then close = s.indexOf("}", i)
		if close != null then
			key = s[i+1:close]
			found = false
			if args isa map and args.hasIndex(key) then
				value = @args[key]
				found = true
			else if key != "" and str(val(key)) == key and args.hasIndex(val(key)) then
				value = @args[val(key)]
				found = true
			end if
			if found then
				result.push str(@value)
				i = close + 1
				continue
			end if
		end if
		result.push c
		i += 1
	end while
	return result.join("")
end function

// string.match: takes a pattern string that may
// contain fields to fill in, identified by {key}.  If
// this string can be matched to that pattern, then
// it returns a map with the key-value pairs filled in
// with the corresponding parts of this string.  If it
// can't match, then returns null.
//
// A field matches any run of characters (possibly none).
// If the same key appears more than once, each must match
// the same (non-empty) text; so "{w} {w}" finds a doubled
// word.  An unnamed field, {}, has the key "" in the result.
// Use {{ and }} for a literal { or }.
//
// The pattern may match anywhere in this string, unless
// anchorStart (it must match at the start) or anchorEnd
// (it must match at the end) is true.  The leftmost match
// is found; a field at the start of the pattern starts as
// early as it can, a field at the end of the pattern runs
// to the end of the string, and other fields match as
// little as they can.  So "{name}.{ext}" applied to
// "a.b.c" gives name "a" and ext "b.c".
// (See string.fill for the inverse operation.)
string.match = function(pattern, anchorStart=false, anchorEnd=false)
	"Match this string to a pattern containing {key} fields; return a map of values, or null."
	// Split the pattern into parts: literal text (strings), and
	// fields (lists containing the key).
	parts = []
	lit = ""
	i = 0
	while i < pattern.len
		c = pattern[i]
		close = null
		if c == "{" then close = pattern.indexOf("}", i)
		if (c == "{" or c == "}") and pattern[i+1:i+2] == c then
			lit += c
			i += 2
		else if close != null then
			if lit != "" then parts.push lit
			lit = ""
			parts.push [pattern[i+1:close]]
			i = close + 1
		else
			lit += c
			i += 1
		end if
	end while
	if lit != "" then parts.push lit
	// Note which keys are used more than once.
	count = {}
	for part in parts
		if part isa list and part[0] != "" then
			if count.hasIndex(part[0]) then count[part[0]] += 1 else count[part[0]] = 1
		end if
	end for

	s = self
	// Try to match parts[i:] at position pos, filling in result;
	// return whether it matched.
	tryFrom = function(i, pos, result)
		if i == parts.len then return not anchorEnd or pos == s.len
		part = parts[i]
		if part isa string then
			if s[pos:pos + part.len] != part then return false
			return tryFrom(i + 1, pos + part.len, result)
		end if
		key = part[0]
		if key != "" and result.hasIndex(key) then
			// a repeated key must match the same text as before
			value = result[key]
			if s[pos:pos + value.len] != value then return false
			return tryFrom(i + 1, pos + value.len, result)
		end if
		if i == parts.len - 1 then
			// a field at the end takes the rest of the string
			result[key] = s[pos:]
			return true
		end if
		// otherwise, try the shortest text first
		nextLit = null
		if parts[i+1] isa string then nextLit = parts[i+1]
		endPos = pos
		if count.hasIndex(key) and count[key] > 1 then endPos += 1
		while endPos <= s.len
			if nextLit != null then
				// skip ahead to where the next literal could match
				endPos = s.indexOf(nextLit, endPos - 1)
				if endPos == null then break
			end if
			result[key] = s[pos:endPos]
			if tryFrom(i + 1, endPos, result) then return true
			endPos += 1
		end while
		if key != "" then result.remove key
		return false
	end function

	lastStart = s.len
	if anchorStart then lastStart = 0
	pos = 0
	while pos <= lastStart
		if parts and parts[0] isa string then
			// skip ahead to where the first literal could match
			pos = s.indexOf(parts[0], pos - 1)
			if pos == null or pos > lastStart then return null
		end if
		result = {}
		if tryFrom(0, pos, result) then return result
		pos += 1
	end while
	return null
end function

runUnitTests = function
	"Run unit tests on this module, printing any failures."
	print "Unit testing: stringUtil"
	
	errorCount = 0
	assertEqual = function(actual, expected, note)
		"Report a test failure if actual does not equal expected."
		if actual != expected then
			print "Unit test failure (" + testing + "): expected " + expected + ", got " + actual
			outer.errorCount = errorCount + 1
		end if
	end function
	
	testing = "capitalized"
	assertEqual "hello".capitalized, "Hello"
	assertEqual "miniScript".capitalized, "MiniScript"
	
	testing = "titleCase"
	assertEqual "a tale of two cities".titleCase, "A Tale of Two Cities"
	assertEqual "a word to live by".titleCase, "A Word to Live By"
	
	testing = "startsWith"
	assertEqual "hello world".startsWith("he"), true
	assertEqual "hello world".startsWith("world"), false
	assertEqual "hello world".startsWith("lo"), false
	assertEqual "hi".startsWith("hello"), false
	
	testing = "endsWith"
	assertEqual "hello world".endsWith("he"), false
	assertEqual "hello world".endsWith("world"), true
	assertEqual "hello world".endsWith("lo"), false
	assertEqual "hi".endsWith("hello"), false
	
	testing = "contains"
	assertEqual "hello world".contains("he"), true
	assertEqual "hello world".contains("world"), true
	assertEqual "hello world".contains("lo"), true
	assertEqual "hi".contains("hello"), false
	
	testing = "isNumeric"
	assertEqual "hello".isNumeric, false
	assertEqual "3.14abc".isNumeric, false
	assertEqual "abc3.14".isNumeric, false
	assertEqual "".isNumeric, false
	assertEqual "3.14".isNumeric, true
	assertEqual "-3.14".isNumeric, true
	assertEqual "+3.14".isNumeric, true
	assertEqual "3.14E6".isNumeric, true
	assertEqual "-3.14E-6".isNumeric, true
	assertEqual "  -3E-6".isNumeric, true
	
	assertEqual hexStr(123, 4), "007B"
	assertEqual hexVal("07b"), 123
	
	testing = "lastIndexOf"
	assertEqual "Hello world".lastIndexOf("l"), 9
	assertEqual "Hello world".lastIndexOf("l", 9), 3
	assertEqual "Hello world".lastIndexOf("l", 3), 2
	assertEqual "Hello world".lastIndexOf("l", 2), null
	assertEqual "big billy".lastIndexOf("bi"), 4
	assertEqual "big billy".lastIndexOf("bi", 4), 0
		
	testing = "pad"
	assertEqual "foo".pad(5), "foo  "
	assertEqual "foo".pad(2), "fo"
	assertEqual "foo".pad(10, "."), "foo......."
	assertEqual "foo".pad(2, " ", false), "foo"
	
	s = " " + char(9) + "hello" + char(9) + " "
	testing = "trim"
	assertEqual s.trim, "hello"
	testing = "trimLeft"
	assertEqual s.trimLeft, "hello" + char(9) + " "
	testing = "trimRight"
	assertEqual s.trimRight, " " + char(9) + "hello"
	
	s = "no extra"
	testing = "trim"; 		assertEqual s.trim, s
	testing = "trimLeft";	assertEqual s.trimLeft, s
	testing = "trimRight";	assertEqual s.trimRight, s
	
	testing = "compress"
	s = "Hi....  Bob.  SHHH"
	assertEqual s.compress, "Hi.... Bob. SHHH"
	assertEqual s.compress("."), "Hi.  Bob.  SHHH"
	assertEqual s.compress("H"), "Hi....  Bob.  SH"
	assertEqual "ooOOoo".compress("o"), "oOOo"
	assertEqual "ooOoo".compress("O"), "ooOoo"
	
	testing = "reverse"
	assertEqual "Hello world!".reverse, "!dlrow olleH"
	
	testing = "rot13"
	assertEqual "Hello world!".rot13, "Uryyb jbeyq!"
	assertEqual "Uryyb jbeyq!".rot13, "Hello world!"
	
	testing = "splitLines"
	assertEqual ("Hello" + CR + "world").splitLines, ["Hello", "world"]
	assertEqual ("Hello" + LF + "world").splitLines, ["Hello", "world"]
	assertEqual ("Hello" + CR + LF + "world").splitLines, ["Hello", "world"]
	assertEqual "No breaks".splitLines, ["No breaks"]
	
	testing = "wrap"
	assertEqual "".wrap(24), [""]
	assertEqual "Now is the time for all good folks to come together".wrap(24),
	["Now is the time for all", "good folks to come", "together"]

	if intrinsics.hasIndex("RawData") then
		testing = "urlEncode/urlDecode"
		assertEqual "Hello François!".urlEncode, "Hello%20Fran%C3%A7ois%21"
		assertEqual "Hello%20Fran%C3%A7ois%21".urlDecode, "Hello François!"
	end if
	
	testing = "between"
	s = "foobarbaz"
	assertEqual s.between("foo","baz"), "bar"
	assertEqual s.between("oba","rba"), ""
	assertEqual s.between("foo",""), "barbaz"
	assertEqual s.between("","baz"), "foobar"
	
	testing = "editDistance"
	assertEqual "Foo".editDistance(""), 3
	assertEqual "".editDistance("Foo"), 3
	assertEqual "Foo".editDistance("FOO"), 2
	assertEqual "FOO".editDistance("Foo"), 2
	assertEqual "Foobar".editDistance("Boobear"), 2
	assertEqual "Boobear".editDistance("Foobar"), 2
	
	testing = "fill"
	m = {"greeting":"Hello", "place":"world"}
	assertEqual "{greeting} {place}!".fill(m), "Hello world!"
	assertEqual "{greeting} {extra}!".fill(m), "Hello {extra}!"
	assertEqual "a {1} and a {2}".fill(["zero", "one", "two"]), "a one and a two"
	assertEqual "{{greeting}} {greeting}".fill(m), "{greeting} Hello"
	assertEqual "}} } { {x".fill(m), "} } { {x"
	assertEqual "{n} + {n}".fill({"n":42}), "42 + 42"
	assertEqual "{a}{b}".fill({"a":"{b}", "b":"x"}), "{b}x"
	
	testing = "match"
	pat = "Give {who} a {what}"
	m = "Give me a treat".match(pat)
	assertEqual m, {"who":"me", "what":"treat"}	
	assertEqual "Lend me a book".match(pat), null
	pat = "{verb} the {noun}!"
	m = "Jump the shark!".match(pat)
	assertEqual m, {"verb":"Jump", "noun":"shark"}
	m = "Batten down the hatches!".match(pat)
	assertEqual m, {"verb":"Batten down", "noun":"hatches"}
	assertEqual "xfoo1.txt.bak".match("foo{x}.txt"), {"x":"1"}
	assertEqual "a.b.c".match("{name}.{ext}"), {"name":"a", "ext":"b.c"}
	assertEqual "<b>x</b><b>y</b>".match("<b>{t}</b>"), {"t":"x"}
	assertEqual "abc".match("{a}{b}"), {"a":"", "b":"abc"}
	assertEqual "a=1".match("{}={v}"), {"":"a", "v":"1"}
	assertEqual "x=".match("{k}={v}"), {"k":"x", "v":""}
	assertEqual "abc".match(""), {}
	assertEqual "a{b".match("a{b"), {}
	assertEqual "f{x} = 1".match("f{{x}} = {v}"), {"v":"1"}
	assertEqual "say the the end".match("{w} {w}"), {"w":"the"}
	assertEqual "a b c".match("{w} {w}"), null
	assertEqual "x-y-x".match("{a}-{b}-{a}"), {"a":"x", "b":"y"}
	assertEqual "abab".match("{w}{w}"), {"w":"ab"}
	assertEqual "xfoo.txt".match("foo{x}", true), null
	assertEqual "foo.txt".match("foo{x}", true), {"x":".txt"}
	assertEqual "foo.txt.bak".match("{x}.txt", false, true), null
	assertEqual "a.txt.txt".match("{x}.txt", false, true), {"x":"a.txt"}
	assertEqual "abc".match("b", true, true), null
	assertEqual "".match("", true, true), {}
	
	if errorCount == 0 then
		print "All tests passed.  Yay!"
	else
		print errorCount + " error" + "s" * (errorCount!=1) + " found."
	end if
	
end function

if globals == locals then runUnitTests

