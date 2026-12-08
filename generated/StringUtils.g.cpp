// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: StringUtils.cs

#include "StringUtils.g.h"
#include <cctype>
#include <cstdlib>
#include "IOHelper.g.h"

namespace MiniScript {

const String StringUtils::hexDigits = "0123456789ABCDEF";
String StringUtils::ToHex(UInt32 value) {
	char hexChars[9]{};
	for (Int32 i = 7; i >= 0; i--) {
		hexChars[i] = hexDigits[(int)(value & 0xF)];
		value >>= 4;
	}
	return  String::New(hexChars);
}
String StringUtils::ToHex(Byte value) {
	char hexChars[3]{};
	for (Int32 i = 1; i >= 0; i--) {
		hexChars[i] = hexDigits[(int)(value & 0xF)];
		value >>= 4;
	}
	return  String::New(hexChars);
}
Boolean StringUtils::TryParseDouble(String str,Double* result) {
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
}
String StringUtils::Repeat(String s,Int32 repeats,Int32 extraChars) {
	return s.Repeat(repeats, extraChars);
}
String StringUtils::ZeroPad(Int32 value,Int32 digits ) {
	// set width and fill
	char format[] = "%05d";
	format[2] = '0' + digits;
	char buffer[20];
	snprintf(buffer, 20, format, value);
	return String(buffer);
}
String StringUtils::Spaces(Int32 count) {
	if (count < 1) return "";
	char* spaces = (char*)malloc(count + 1);
	memset(spaces, ' ', count);
	spaces[count] = '\0';
	String result(spaces);
	free(spaces);
	return result;
}
String StringUtils::SpacePad(String text,Int32 width) {
	// (null not possible)
	if (text.Length() >= width) return text.Substring(0, width);
	return text + Spaces(width - text.Length());
}
String StringUtils::Str(List<String> list) {
	// (null not possible)
	if (list.Count() == 0) return "[]";
	return  String::New("[\"") + String::Join("\", \"", list) + "\"]";
}
String StringUtils::CountNoun(Int32 count,String noun) {
	if (count == 1) return StringUtils::Format("1 {0}", noun);
	return StringUtils::Format("{0} {1}s", count, noun);
}
String StringUtils::SummarizeMap(Value map) {
	Int32 funcCount = 0;
	Int32 mapCount = 0;
	Int32 otherCount = 0;
	Value iterKey, iterVal;
	MapIterator iter = map.Iterator();
	while (map_iterator_next(&iter, &iterKey, &iterVal)) {
		Value v = iterVal;
		if (v.IsFuncRef()) funcCount++;
		else if (v.IsMap()) mapCount++;
		else otherCount++;
	}
	List<String> parts =  List<String>::New();
	if (funcCount > 0) parts.Add(CountNoun(funcCount, "function"));
	if (mapCount > 0) parts.Add(CountNoun(mapCount, "map"));
	if (otherCount > 0) {
		if (parts.Count() > 0) parts.Add(CountNoun(otherCount, "other value"));
		else parts.Add(CountNoun(otherCount, "value"));
	}
	String desc;
	if (parts.Count() == 1) desc = parts[0];
	else if (parts.Count() == 2) desc = parts[0] + " and " + parts[1];
	else desc = parts[0] + ", " + parts[1] + ", and " + parts[2];
	return "(map with " + desc + ")";
}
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

} // end of namespace MiniScript
