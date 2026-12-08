// String utilities: conversion between ints and Strings, etc.

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using static System.Runtime.CompilerServices.MethodImplOptions;
// H: #include "CS_String.h"
// H: #include "value.h"
// H: #include "value_string.h"
// H: #include "value_list.h"
// H: #include "value_map.h"
// H: #include <sstream>
// CPP: #include <cctype>
// H: #include <cmath>
// CPP: #include <cstdlib>
// CPP: #include "IOHelper.g.h"

namespace MiniScript {

public static class StringUtils {
	public const String hexDigits = "0123456789ABCDEF";
	
	public static String ToHex(UInt32 value) {
		Char[] hexChars = new Char[8]; // CPP: char hexChars[9]{};
		for (Int32 i = 7; i >= 0; i--) {
			hexChars[i] = hexDigits[(int)(value & 0xF)];
			value >>= 4;
		}
		return new String(hexChars);
	}
	
	public static String ToHex(Byte value) {
		Char[] hexChars = new Char[2]; // CPP: char hexChars[3]{};
		for (Int32 i = 1; i >= 0; i--) {
			hexChars[i] = hexDigits[(int)(value & 0xF)];
			value >>= 4;
		}
		return new String(hexChars);
	}

	[MethodImpl(AggressiveInlining)]
	public static Int32 ParseInt32(String str) {
		return Int32.Parse(str);	// CPP: return std::stoi(str.c_str());
	}

	[MethodImpl(AggressiveInlining)]
	public static Double ParseDouble(String str) {
		// Use strtod (not stod) on the C++ side so out-of-range magnitudes
		// saturate to +/-infinity rather than throwing, matching C#'s
		// Double.Parse behavior of returning Infinity for such input.
		return Double.Parse(str);	// CPP: return std::strtod(str.c_str(), nullptr);
	}

	// Try to parse a string as a double.  Returns true and sets `result` on
	// success; returns false (result = 0) if the whole string (ignoring leading
	// and trailing whitespace) is not a valid number.
	public static Boolean TryParseDouble(String str, out Double result) {
		//*** BEGIN CS_ONLY ***
		return Double.TryParse(str, System.Globalization.NumberStyles.Float,
			System.Globalization.CultureInfo.InvariantCulture, out result);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		const char* s = str.c_str();
		while (*s == ' ' || *s == '\t') s++;
		if (*s == '\0') { *result = 0.0; return false; }
		char* end = nullptr;
		double v = std::strtod(s, &end);
		if (end == s) { *result = 0.0; return false; }
		while (*end == ' ' || *end == '\t') end++;
		if (*end != '\0') { *result = 0.0; return false; }
		*result = v;
		return true;
		*** END CPP_ONLY ***/
	}

	// Return `repeats` whole copies of s, followed by its first `extraChars`
	// characters (code points).  The result is built in one preallocated
	// buffer, never by repeated concatenation.  Callers are responsible for
	// keeping the result within MAX_COLLECTION_SIZE; as a last resort, a result
	// too large to build at all comes back null (or empty in C++).
	public static String Repeat(String s, Int32 repeats, Int32 extraChars) {
		//*** BEGIN CS_ONLY ***
		if (String.IsNullOrEmpty(s)) return "";
		if (repeats < 0) repeats = 0;
		int extraUnits = 0;
		for (int c = 0; c < extraChars && extraUnits < s.Length; c++) {
			if (Char.IsHighSurrogate(s[extraUnits]) && extraUnits + 1 < s.Length
					&& Char.IsLowSurrogate(s[extraUnits + 1])) extraUnits += 2;
			else extraUnits++;
		}
		long totalUnits = (long)s.Length * repeats + extraUnits;
		if (totalUnits > Int32.MaxValue) return null;
		var sb = new System.Text.StringBuilder((int)totalUnits);
		for (int i = 0; i < repeats; i++) sb.Append(s);
		if (extraUnits > 0) sb.Append(s, 0, extraUnits);
		return sb.ToString();
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return s.Repeat(repeats, extraChars);
		*** END CPP_ONLY ***/
	}

	[MethodImpl(AggressiveInlining)]
	public static Boolean IsNaN(Double x) {
		return double.IsNaN(x);	// CPP: return std::isnan(x);
	}

	[MethodImpl(AggressiveInlining)]
	public static Boolean IsInfinity(Double x) {
		return double.IsInfinity(x);	// CPP: return std::isinf(x);
	}

	public static String ZeroPad(Int32 value, Int32 digits = 5) {
		return value.ToString("D" + digits.ToString()); // CPP: // set width and fill
		/*** BEGIN CPP_ONLY ***
		char format[] = "%05d";
		format[2] = '0' + digits;
		char buffer[20];
		snprintf(buffer, 20, format, value);
		return String(buffer);
		*** END CPP_ONLY ***/
	}
	
	public static String Spaces(Int32 count) {
		if (count < 1) return "";
		return new String(' ', count); // CPP:
		/*** BEGIN CPP_ONLY ***
		char* spaces = (char*)malloc(count + 1);
		memset(spaces, ' ', count);
		spaces[count] = '\0';
		String result(spaces);
		free(spaces);
		return result;
		*** END CPP_ONLY ***/
	}

	public static String SpacePad(String text, Int32 width) {
		if (text == null) text = ""; // CPP: // (null not possible)
		if (text.Length >= width) return text.Substring(0, width);
		return text + Spaces(width - text.Length);
	}

	public static String Str(List<String> list) {
		if (list == null) return "null"; // CPP: // (null not possible)
		if (list.Count == 0) return "[]";
		return new String("[\"") + String.Join("\", \"", list) + "\"]";
	}

	[MethodImpl(AggressiveInlining)]
	public static String Str(Char c) {
		return c.ToString();	// CPP: return String(c);
	}

	// Return a count and noun, e.g. "1 function" or "3 functions".
	public static String CountNoun(Int32 count, String noun) {
		if (count == 1) return StringUtils.Format("1 {0}", noun);
		return StringUtils.Format("{0} {1}s", count, noun);
	}

	// Summarize a (non-empty) map by the types of its values, e.g.
	// "(map with 4 functions, 3 maps, and 12 other values)".
	public static String SummarizeMap(Value map) {
		Int32 funcCount = 0;
		Int32 mapCount = 0;
		Int32 otherCount = 0;
		// CPP: Value iterKey, iterVal;
		MapIterator iter = map.Iterator();
		while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
			Value v = iter.Val; // CPP: Value v = iterVal;
			if (v.IsFuncRef()) funcCount++;
			else if (v.IsMap()) mapCount++;
			else otherCount++;
		}
		List<String> parts = new List<String>();
		if (funcCount > 0) parts.Add(CountNoun(funcCount, "function"));
		if (mapCount > 0) parts.Add(CountNoun(mapCount, "map"));
		if (otherCount > 0) {
			if (parts.Count > 0) parts.Add(CountNoun(otherCount, "other value"));
			else parts.Add(CountNoun(otherCount, "value"));
		}
		String desc;
		if (parts.Count == 1) desc = parts[0];
		else if (parts.Count == 2) desc = parts[0] + " and " + parts[1];
		else desc = parts[0] + ", " + parts[1] + ", and " + parts[2];
		return "(map with " + desc + ")";
	}

	// Convert a Value to its representation (quoted string for strings, plain for others)
	// This is used when displaying values in source code form.
	//*** BEGIN CS_ONLY ***
	public static String Left(this String s, int n) {
		if (String.IsNullOrEmpty(s)) return "";
		return s.Substring(0, Math.Min(n, s.Length));
	}

	public static String Right(this String s, int n) {
		if (String.IsNullOrEmpty(s)) return "";
		return s.Substring(Math.Max(s.Length-n, 0));
	}

	public static String makeRepr(Value v) {
		if (v.IsString()) {
			String str = v.AsCString();
			// Replace quotes: " becomes ""
			String escaped = str.Replace("\"", "\"\"");
			// Wrap in quotes
			return "\"" + escaped + "\"";
		}
		return v.ToString(null);
	}
	
	// Usage: StringUtils.Format("Hello {0}, x={1}, {{braces}}", name, 42)
	// ToDo: maybe remove this, make use of string interpolation instead.
	public static string Format(String fmt, params object[] args)
	{
		if (String.IsNullOrEmpty(fmt)) return "";
		var sb = new System.Text.StringBuilder(fmt.Length + 16 * (args?.Length ?? 0));
		for (int i = 0; i < fmt.Length;) {
			Char c = fmt[i];
			if (c == '{') {
				if (i + 1 < fmt.Length && fmt[i + 1] == '{') { 
					sb.Append('{'); i += 2; continue;
				}
				int j = i + 1, num = 0; bool any = false;
				while (j < fmt.Length && Char.IsDigit(fmt[j])) {
					any = true;
					num = num * 10 + (fmt[j] - '0');
					j++;
				}
				if (!any || j >= fmt.Length || fmt[j] != '}') {
					throw new FormatException("Invalid placeholder; expected {n}.");
				}
				if (args == null || num < 0 || num >= args.Length) {
					throw new FormatException("Placeholder index out of range.");
				}
				sb.Append(args[num]?.ToString());
				i = j + 1;
			} else if (c == '}') {
				if (i + 1 < fmt.Length && fmt[i + 1] == '}') {
					sb.Append('}');
					i += 2;
					continue;
				}
				throw new FormatException("Single '}' in format string.");
			} else {
				sb.Append(c);
				i++;
			}
		}
		return sb.ToString();
	}
	//*** END CS_ONLY ***
	/*** BEGIN H_ONLY ***
	//--- The following is all to support a Format function, equivalent to
	//--- the one in C#.  The C++ one requires templates and helper functions.
	public: static String FormatList(const String& fmt, const List<String>& values);

	// --- stringify helpers ---
	public:
	inline static String makeString(uint8_t, const String& s) {
		return s;
	}
	inline static String makeString(const Char* s) {
		if (s) return String(s);
		return "";
	}
	inline static String makeString(Char c) {
		Char buf[2] = {c, '\0'};
		return String(buf);
	}
	// Value type: delegate to ToStringValue (handles all types, raw string for strings)
	inline static String makeString(Value v) {
		return String(v.ToStringValue(NULL).AsCString());
	}
	// Value type with VM context: enables short-name display for maps/lists
	inline static String makeString(Value v, void* vm) {
		return String(v.ToStringValue(vm).AsCString());
	}
	// Value repr (strings quoted): delegate to Repr
	inline static String makeRepr(const Value v) {
		return String(v.Repr(NULL).AsCString());
	}

	// Generic fallback for numbers and streamable types.
	template <typename T>
	inline static String makeString(const T& v) {
		std::ostringstream oss; oss << v;
		const std::string tmp = oss.str();
		return String(tmp.c_str());
	}
	// Generic fallback with VM context (ignores vm for non-Value types).
	template <typename T>
	inline static String makeString(const T& v, void* vm) {
		(void)vm;
		return makeString(v);
	}

	template <typename... Args>
	inline static void addValues(List<String>& list, Args&&... args) {
		String tmp[] = { makeString(std::forward<Args>(args))... };
		for (const auto& s : tmp) list.Add(s);
	}
	// VM-aware addValues: passes vm to makeString for each argument.
	template <typename... Args>
	inline static void addValuesVM(List<String>& list, void* vm, Args&&... args) {
		String tmp[] = { makeString(std::forward<Args>(args), vm)... };
		for (const auto& s : tmp) list.Add(s);
	}

	public:
	template <typename... Args>
	inline static String Format(const String& fmt, Args&&... args) {
		List<String> vals;
		addValues(vals, std::forward<Args>(args)...);
		return StringUtils::FormatList(fmt, vals);
	}
	// VM-aware Format: use when formatting Values that may be maps/lists.
	template <typename... Args>
	inline static String FormatVM(const String& fmt, void* vm, Args&&... args) {
		List<String> vals;
		addValuesVM(vals, vm, std::forward<Args>(args)...);
		return StringUtils::FormatList(fmt, vals);
	}
	*** END H_ONLY ***/
	/*** BEGIN CPP_ONLY ***
	String StringUtils::FormatList(const String& fmt, const List<String>& values) {
		// Scanned by byte rather than by character: everything we look for
		// (braces, digits) is ASCII, and UTF-8 never puts an ASCII byte inside a
		// multi-byte sequence, so the two are equivalent here -- but byte access
		// is O(1), where character access has to walk the string.
		const int n = fmt.LengthB();

		List<String> parts; // collect chunks, then Join
		int i = 0;

		while (i < n) {
			const char c = fmt.AtB(i);

			if (c == '{') {
				if (i + 1 < n && fmt.AtB(i + 1) == '{') {
					parts.Add(String("{")); i += 2; continue;
				}
				int j = i + 1;
				if (j >= n || !std::isdigit(static_cast<unsigned char>(fmt.AtB(j))))
					throw std::runtime_error("Invalid placeholder; expected {n}.");
				int num = 0;
				while (j < n && std::isdigit(static_cast<unsigned char>(fmt.AtB(j)))) {
					num = num * 10 + (fmt.AtB(j) - '0'); ++j;
				}
				if (j >= n || fmt.AtB(j) != '}')
					throw std::runtime_error("Invalid placeholder; expected closing '}'.");
				// bounds check
				if (num < 0 || num >= values.Count())
					throw std::runtime_error("Placeholder index out of range.");
				parts.Add(values[num]);
				i = j + 1;
			}
			else if (c == '}') {
				if (i + 1 < n && fmt.AtB(i + 1) == '}') {
					parts.Add(String("}")); i += 2; continue;
				}
				throw std::runtime_error("Single '}' in format string.");
			}
			else {
				// consume a run of non-brace bytes as one chunk
				int start = i;
				while (i < n) {
					char ch = fmt.AtB(i);
					if (ch == '{' || ch == '}') break;
					++i;
				}
				parts.Add(fmt.SubstringB(start, i - start));
			}
		}
	
		return String::Join(String(""), parts);  // join with empty separator
	}
	*** END CPP_ONLY ***/
}

}
