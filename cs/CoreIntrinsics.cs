// CoreIntrinsics.cs - Definitions of all built-in intrinsic functions.

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "ErrorTypes.g.h"
// CPP: #include "Intrinsic.g.h"
// H: #include "GCManager.g.h"
// CPP: #include "value_list.h"
// CPP: #include "value_string.h"
// CPP: #include "value_map.h"
// CPP: #include "IOHelper.g.h"
// CPP: #include "StringUtils.g.h"
// CPP: #include "VM.g.h"
// CPP: #include "IntrinsicAPI.g.h"
// CPP: #include "CS_Math.h"
// CPP: #include "CS_value_util.h"
// CPP: #include "Interpreter.g.h"
// CPP: #include "PRNG.g.h"
// CPP: #include "PerProgram.g.h"
// CPP: #include "Globals.g.h"

/*** BEGIN CPP_ONLY ***
#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <fstream>
#include <string>
#endif
*** END CPP_ONLY ***/

namespace MiniScript {

// H: typedef void (*VoidCallback)();

public static class CoreIntrinsics {

	public static String BuildDate() {
		//*** BEGIN CS_ONLY ***
		String buildDate = "unknown";
		String asmPath = System.Reflection.Assembly.GetExecutingAssembly().Location;
		if (asmPath != null && asmPath.Length > 0) {
			System.DateTime dt = System.IO.File.GetLastWriteTime(asmPath);
			buildDate = dt.ToString("yyyy-MM-dd");
		}
		return buildDate;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		String mmm_dd_yyyy(__DATE__);
		String dd = mmm_dd_yyyy.Substring(4, 2).Replace(' ', '0');
		String yyyy = mmm_dd_yyyy.Substring(7, 4);
		String mmm = mmm_dd_yyyy.Substring(0, 3);
		String mm;
		if (mmm == "Jan") mm = "01";
		else if (mmm == "Feb") mm = "02";
		else if (mmm == "Mar") mm = "03";
		else if (mmm == "Apr") mm = "04";
		else if (mmm == "May") mm = "05";
		else if (mmm == "Jun") mm = "06";
		else if (mmm == "Jul") mm = "07";
		else if (mmm == "Aug") mm = "08";
		else if (mmm == "Sep") mm = "09";
		else if (mmm == "Oct") mm = "10";
		else if (mmm == "Nov") mm = "11";
		else if (mmm == "Dec") mm = "12";
		else mm = mmm;
		return yyyy + "-" + mm + "-" + dd;
		*** END CPP_ONLY ***/
	}
	
	public static String PlatformName() {
		//*** BEGIN CS_ONLY ***
		return System.Runtime.InteropServices.RuntimeInformation.OSDescription;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#if defined(__APPLE__)
		String platform = "macOS";
		char osversion[32];
		size_t osversion_len = sizeof(osversion);
		if (sysctlbyname("kern.osproductversion", osversion, &osversion_len, NULL, 0) == 0) {
			platform = String("macOS ") + osversion;
		}
		return platform;
		#elif defined(_WIN32)
		String platform = "Windows";
		typedef LONG(WINAPI* RtlGetVersionPtr)(OSVERSIONINFOW*);
		HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
		if (ntdll) {
			RtlGetVersionPtr fn = (RtlGetVersionPtr)GetProcAddress(ntdll, "RtlGetVersion");
			if (fn) {
				OSVERSIONINFOW osvi = {};
				osvi.dwOSVersionInfoSize = sizeof(osvi);
				if (fn(&osvi) == 0) {
					platform = Interp("Windows {}.{}", (int)osvi.dwMajorVersion, (int)osvi.dwMinorVersion);
				}
			}
		}
		return platform;
		#elif defined(__linux__)
		String platform = "Linux";
		{
			std::ifstream osrelease("/etc/os-release");
			std::string line;
			while (std::getline(osrelease, line)) {
				if (line.compare(0, 12, "PRETTY_NAME=") == 0) {
					std::string val = line.substr(12);
					if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
						val = val.substr(1, val.size() - 2);
					}
					platform = String(val.c_str());
					break;
				}
			}
		}
		return platform;
		#else
		return String("Unknown");
		#endif
		*** END CPP_ONLY ***/
	}

	// The version of MiniScript itself (as opposed to the host app).  This is
	// also part of the stamp on compiled bytecode files (see BytecodeFile).
	public const String MiniScriptVersion = "2.0.0";

	// Host app identity — set these before the first call to `version`.
	public static String hostName = "";
	public static String hostInfo = "";
	public static String hostVersion = "";

	// Coerce a numeric argument per the language's number/string policy.
	// Returns Value.Null on success (with `result` set); otherwise returns an
	// error Value to be returned from the intrinsic: a TypeError when the value
	// is the wrong type (not a number or string), or a FormatError when it is a
	// string that does not parse as a number.  (v is never an error: the VM
	// refuses error arguments before an intrinsic runs; see VM.RefusedErrorArg.)
	private static Value RequireNumber(Value v, out double result) {
		if (v.IsNumber()) { result = v.NumericVal(); return Value.Null; }
		if (v.IsString()) {
			if (StringUtils.TryParseDouble(v.AsCString(), out result)) return Value.Null;
			result = 0.0;
			return ErrorTypes.FormatError(StringUtils.Format("'{0}' is not a valid number", v.AsCString()));
		}
		result = 0.0;
		return ErrorTypes.TypeError("number", v);
	}

	// Parse the longest prefix of s (after leading whitespace) that forms a
	// decimal number, as MiniScript 1.x's val did: "12abc" gives 12, and "abc"
	// gives 0.  Written out here, rather than leaning on a platform parser, so
	// that C# and C++ agree exactly.
	private static Double ParseNumericPrefix(String s) {
		Int32 len = s.Length;
		Int32 start = 0;
		while (start < len && (s[start] == ' ' || s[start] == '\t'
			|| s[start] == '\n' || s[start] == '\r')) start++;
		Int32 pos = start;
		if (pos < len && (s[pos] == '+' || s[pos] == '-')) pos++;
		Int32 digits = 0;
		while (pos < len && s[pos] >= '0' && s[pos] <= '9') { pos++; digits++; }
		if (pos < len && s[pos] == '.') {
			Int32 afterDot = pos + 1;
			Int32 fracDigits = 0;
			while (afterDot < len && s[afterDot] >= '0' && s[afterDot] <= '9') { afterDot++; fracDigits++; }
			if (digits + fracDigits > 0) { pos = afterDot; digits += fracDigits; }
		}
		if (digits == 0) return 0;
		if (pos < len && (s[pos] == 'e' || s[pos] == 'E')) {
			Int32 expPos = pos + 1;
			if (expPos < len && (s[expPos] == '+' || s[expPos] == '-')) expPos++;
			if (expPos < len && s[expPos] >= '0' && s[expPos] <= '9') {
				while (expPos < len && s[expPos] >= '0' && s[expPos] <= '9') expPos++;
				pos = expPos;
			}
		}
		return StringUtils.ParseDouble(s.Substring(start, pos - start));
	}

	// Convert an argument used as a substring (by remove, replace, etc.) to a
	// string, as `str` would; but null becomes the empty string.
	private static Value ArgAsString(Value v, Context ctx) {
		if (v.IsString()) return v;
		if (v.IsNull()) return Value.make_string("");
		return v.ToStringValue();
	}

	private static void AddIntrinsicToMap(Value map, String methodName) {
		Intrinsic intr = Intrinsic.GetByName(methodName);
		if (intr != null) {
			map.MapSet(methodName, intr.GetFunc());
		} else {
			IOHelper.Print(StringUtils.Format("Intrinsic not found: {0}", methodName));
		}
	}

	//
	// Built-in type map templates.
	//
	// ListType, StringType, etc. here are process-wide *templates*.  Scripts
	// never see them: each global namespace makes its own shallow copy of a
	// template the first time it needs it (see Globals.ListType), so changes a
	// script makes to `list`, `string`, etc. stay within that program, and
	// `reset` can discard them.  A host may add methods to a template to make
	// them available to every program; do that before running scripts, since a
	// namespace that has already copied a template does not see later changes.
	//
	// ListType: the template for the `list` type map, which provides the
	// intrinsic methods that can be invoked on a list via dot syntax.
	//
	public static Value ListType() {
		if (_listType.IsNull()) {
			_listType = Value.make_map(16);
			AddIntrinsicToMap(_listType, "hasIndex");
			AddIntrinsicToMap(_listType, "indexes");
			AddIntrinsicToMap(_listType, "indexOf");
			AddIntrinsicToMap(_listType, "insert");
			AddIntrinsicToMap(_listType, "join");
			AddIntrinsicToMap(_listType, "len");
			AddIntrinsicToMap(_listType, "pop");
			AddIntrinsicToMap(_listType, "pull");
			AddIntrinsicToMap(_listType, "push");
			AddIntrinsicToMap(_listType, "shuffle");
			AddIntrinsicToMap(_listType, "sort");
			AddIntrinsicToMap(_listType, "sum");
			AddIntrinsicToMap(_listType, "remove");
			AddIntrinsicToMap(_listType, "replace");
			AddIntrinsicToMap(_listType, "values");
			Intrinsic.AddShortName(_listType, "list");
		}
		return _listType;
	}
	private static Value _listType = Value.Null;

	// 
	// StringType: the template for the `string` type map, which provides the
	// intrinsic methods that can be invoked on a string via dot syntax.
	// 
	public static Value StringType() {
		if (_stringType.IsNull()) {
			_stringType = Value.make_map(16);
			AddIntrinsicToMap(_stringType, "hasIndex");
			AddIntrinsicToMap(_stringType, "indexes");
			AddIntrinsicToMap(_stringType, "indexOf");
			AddIntrinsicToMap(_stringType, "insert");
			AddIntrinsicToMap(_stringType, "code");
			AddIntrinsicToMap(_stringType, "len");
			AddIntrinsicToMap(_stringType, "lower");
			AddIntrinsicToMap(_stringType, "val");
			AddIntrinsicToMap(_stringType, "remove");
			AddIntrinsicToMap(_stringType, "replace");
			AddIntrinsicToMap(_stringType, "split");
			AddIntrinsicToMap(_stringType, "upper");
			AddIntrinsicToMap(_stringType, "values");
			Intrinsic.AddShortName(_stringType, "string");
		}
		return _stringType;
	}
	private static Value _stringType = Value.Null;

	// 
	// MapType: the template for the `map` type map, which provides the
	// intrinsic methods that can be invoked on a map via dot syntax.
	// 
	public static Value MapType() {
		if (_mapType.IsNull()) {
			_mapType = Value.make_map(16);
			AddIntrinsicToMap(_mapType, "hasIndex");
			AddIntrinsicToMap(_mapType, "indexes");
			AddIntrinsicToMap(_mapType, "indexOf");
			AddIntrinsicToMap(_mapType, "len");
			AddIntrinsicToMap(_mapType, "pop");
			AddIntrinsicToMap(_mapType, "push");
			AddIntrinsicToMap(_mapType, "pull");
			AddIntrinsicToMap(_mapType, "shuffle");
			AddIntrinsicToMap(_mapType, "sum");
			AddIntrinsicToMap(_mapType, "remove");
			AddIntrinsicToMap(_mapType, "replace");
			AddIntrinsicToMap(_mapType, "values");
			Intrinsic.AddShortName(_mapType, "map");
		}
		return _mapType;
	}
	private static Value _mapType = Value.Null;
	
	// 
	// NumberType: the template for the `number` type map.
	// 
	public static Value NumberType() {
		if (_numberType.IsNull()) {
			_numberType = Value.make_map(4);
			Intrinsic.AddShortName(_numberType, "number");
		}
		return _numberType;
	}
	private static Value _numberType = Value.Null;	

	// 
	// FunctionType: the template for the `funcRef` type map.
	// 
	public static Value FunctionType() {
		if (_functionType.IsNull()) {
			_functionType = Value.make_map(4);
			Intrinsic.AddShortName(_functionType, "funcRef");
		}
		return _functionType;
	}
	private static Value _functionType = Value.Null;

	//
	// ErrorType: the template for the `error` type map, which provides the
	// intrinsic methods that can be invoked on an error via dot syntax
	// (notably `err` for creating a specialization).
	//
	public static Value ErrorType() {
		if (_errorType.IsNull()) {
			_errorType = Value.make_map(4);
			if (_errorErrIntr != null) {
				_errorType.MapSet("err", _errorErrIntr.GetFunc());
			}
			Intrinsic.AddShortName(_errorType, "error");
		}
		return _errorType;
	}
	private static Value _errorType = Value.Null;
	private static Intrinsic _errorErrIntr = null;

	// ── Each program's own type maps ─────────────────────────────────────────
	// Each program gets a shallow copy of each template above, the first time it
	// needs one (see PerProgram.cs).  The VM reaches them through these
	// XxxTypeIn methods (see VM.ListType and friends).

	private static PerProgram _listTypePP = null;
	private static PerProgram _stringTypePP = null;
	private static PerProgram _mapTypePP = null;
	private static PerProgram _numberTypePP = null;
	private static PerProgram _functionTypePP = null;
	private static PerProgram _errorTypePP = null;

	private static Value CopyListType() {
		return ListType().MapConcat(Value.Null);
	}

	private static Value CopyStringType() {
		return StringType().MapConcat(Value.Null);
	}

	private static Value CopyMapType() {
		return MapType().MapConcat(Value.Null);
	}

	private static Value CopyNumberType() {
		return NumberType().MapConcat(Value.Null);
	}

	private static Value CopyFunctionType() {
		return FunctionType().MapConcat(Value.Null);
	}

	private static Value CopyErrorType() {
		return ErrorType().MapConcat(Value.Null);
	}

	private static void EnsureTypeMapPerPrograms() {
		if (_listTypePP != null) return;
		_listTypePP = new PerProgram(CopyListType, "list"); // CPP: _listTypePP = PerProgram::New(CoreIntrinsics::CopyListType, "list");
		_stringTypePP = new PerProgram(CopyStringType, "string"); // CPP: _stringTypePP = PerProgram::New(CoreIntrinsics::CopyStringType, "string");
		_mapTypePP = new PerProgram(CopyMapType, "map"); // CPP: _mapTypePP = PerProgram::New(CoreIntrinsics::CopyMapType, "map");
		_numberTypePP = new PerProgram(CopyNumberType, "number"); // CPP: _numberTypePP = PerProgram::New(CoreIntrinsics::CopyNumberType, "number");
		_functionTypePP = new PerProgram(CopyFunctionType, "funcRef"); // CPP: _functionTypePP = PerProgram::New(CoreIntrinsics::CopyFunctionType, "funcRef");
		_errorTypePP = new PerProgram(CopyErrorType, "error"); // CPP: _errorTypePP = PerProgram::New(CoreIntrinsics::CopyErrorType, "error");
	}

	public static Value ListTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _listTypePP.GetFor(g);
	}

	public static Value StringTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _stringTypePP.GetFor(g);
	}

	public static Value MapTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _mapTypePP.GetFor(g);
	}

	public static Value NumberTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _numberTypePP.GetFor(g);
	}

	public static Value FunctionTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _functionTypePP.GetFor(g);
	}

	public static Value ErrorTypeIn(Globals g) {
		EnsureTypeMapPerPrograms();
		return _errorTypePP.GetFor(g);
	}

	private static Value _EOL = Value.make_string("\n");

	// REPL history lists, set by App.RunREPL at startup and by the reset intrinsic.
	public static Value replInList = Value.Null;
	public static Value replOutList = Value.Null;

	public static void MarkRoots(object user_data) {
		GCManager.Mark(_listType);
		GCManager.Mark(_stringType);
		GCManager.Mark(_mapType);
		GCManager.Mark(_numberType);
		GCManager.Mark(_functionType);
		GCManager.Mark(_errorType);
		GCManager.Mark(_gcMap);
		GCManager.Mark(_versionMap);
		GCManager.Mark(replInList);
		GCManager.Mark(replOutList);
	}

	public static void Init() {
		GCManager.RegisterMarkCallback(MarkRoots, null); // CPP: GCManager::RegisterMarkCallback(CoreIntrinsics::MarkRoots, nullptr);

		Intrinsic f;

		// print(s="")
		f = Intrinsic.Create("print");
		f.SetNote("Print s to the output, followed by delimiter (by default, a line break).");
		f.AffectsState = true;
		f.AddParam("s", Value.make_string(""), true);
		f.AddParam("delimiter", _EOL);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			String s = ctx.GetArg(0).ToStringValue().AsCString();
			Value delimiterVal = ctx.GetArg(1);
			Interpreter interp = ctx.vm.GetInterpreter();
			if (interp != null && interp.standardOutput != null) {
				if (delimiterVal.IsNull()) {
					interp.standardOutput(s, true);
				} else {
					String delimiter = delimiterVal.AsCString();
					if (delimiter == "\n") {
						interp.standardOutput(s, true);
					} else {
						interp.standardOutput(s + delimiter, false);
					}
				}
			} else {
				IOHelper.Print(s);
			}
			return new IntrinsicResult(Value.Null);
		};

		// input(prompt=null)
		f = Intrinsic.Create("input");
		f.SetNote("Show the prompt, wait for a line of text from the user, and return it as a string.");
		f.AffectsState = true;
		f.AddParam("prompt", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			String prompt = new String("");
			if (!ctx.GetArg(0).IsNull()) {
				prompt = StringUtils.Format("{0}", ctx.GetArg(0));
			}
			String result;
			// At end of file we return null, which a script can test for; any
			// string we could return instead would collide with a line the user
			// might actually type, leaving no way to break out of an input loop.
			if (!IOHelper.TryInput(prompt, out result)) {
				// A Ctrl-C handled by the host (the REPL) cuts the read short; stop
				// the program here rather than letting it carry on with a null.
				if (IOHelper.InterruptRequested()) ctx.vm.Stop();
				return new IntrinsicResult(Value.Null);
			}
			return new IntrinsicResult(Value.make_string(result));
		};

		// err(msg, inner=null) — global intrinsic: create a new error value.
		f = Intrinsic.Create("err");
		f.SetNote("Return a new error value with the given message, and optionally an inner error it wraps.");
		f.AddParam("msg");
		f.AddParam("inner", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value msg = ctx.GetArg(0);
			Value inner = ctx.GetArg(1);
			if (!msg.IsString()) msg = msg.ToStringValue();
			return new IntrinsicResult(Value.make_error(msg, inner, ctx.vm.BuildStackTrace(), Value.Null));
		};

		// err method on ErrorType: se.err(msg, inner=null) creates a new error
		// whose __isa is se.  Terminates if this would create an __isa cycle.
		_errorErrIntr = Intrinsic.Create("");
		f = _errorErrIntr;
		f.SetNote("Return a new error of this error type (its __isa is self), with the given message and optional inner error.");
		f.AddParam("self", Value.Null, true);
		f.AddParam("msg");
		f.AddParam("inner", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value msg = ctx.GetArg(1);
			Value inner = ctx.GetArg(2);
			if (!self.IsError()) {
				ctx.vm.RaiseRuntimeError("err method called on non-error value");
				return IntrinsicResult.Null;
			}
			if (!msg.IsString()) msg = msg.ToStringValue();
			// Build the new error with self as __isa.  Then verify no cycle.
			Value newErr = Value.make_error(msg, inner, ctx.vm.BuildStackTrace(), self);
			// Walk chain from newErr to check for loop (if newErr appears again).
			Value current = self;
			for (int depth = 0; depth < 256; depth++) {
				if (current.IsNull()) break;
				if (!current.IsError()) break;
				if (current.RefEquals(newErr)) {
					ctx.vm.RaiseRuntimeError("err: __isa chain would form a cycle");
					return IntrinsicResult.Null;
				}
				current = current.Isa();
			}
			return new IntrinsicResult(newErr);
		};

		// info(ref)
		f = Intrinsic.Create("info");
		f.SetNote("Return a frozen map describing ref: its type, plus details such as a function's name, note and params, or an error's message.");
		f.AddParam("ref", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value arg = ctx.GetArg(0);
			Value result = Value.make_map(8);
			Value parameters = Value.Null;
			Value pinfo = Value.Null;
			result.MapSet("type", arg.TypeName());
			if (arg.IsList()) {
				Boolean computed = GCManager.Lists.Get(arg.ItemIndex()).Computed;
				result.MapSet("computed", Value.Truth(computed));
				result.MapSet("frozen", Value.Truth(arg.IsFrozen()));
			} else if (arg.IsMap()) {
				result.MapSet("frozen", Value.Truth(arg.IsFrozen()));
			} else if (arg.IsFuncRef()) {
				FuncDef func = arg.FunctionDef();
				result.MapSet("name", func.Name);
				result.MapSet("note", func.Note);
				// Where the function was defined, in stack-trace form.  Empty for
				// a function with no source of its own -- an intrinsic, or one
				// assembled from .msa -- and reported as null rather than "".
				if (func.SourceLoc == "") {
					result.MapSet("sourceLoc", Value.Null);
				} else {
					result.MapSet("sourceLoc", Value.make_string(func.SourceLoc));
				}
				parameters = Value.make_list(func.ParamNames.Count);
				for (int i=0; i < func.ParamNames.Count; i++) {
					pinfo = Value.make_map(2);
					pinfo.MapSet("name", func.ParamNames[i]);
					pinfo.MapSet("default", func.ParamDefaults[i]);
					parameters.Push(pinfo);
				}
				result.MapSet("params", parameters);
				if (arg.OuterVars().IsNull()) {
					result.MapSet("closure", Value.zero);
				} else {
					result.MapSet("closure", Value.one);
				}
			} else if (arg.IsError()) {
				result.MapSet("message", arg.Message());
				result.MapSet("inner", arg.Inner());
				result.MapSet("stack", arg.Stack());
				result.MapSet("isa", arg.Isa());
			}
			result.Freeze();
			return new IntrinsicResult(result);
		};

		// val(self=0)
		f = Intrinsic.Create("val");
		f.SetNote("Return the numeric value of a string (or number); returns 0 if it is not a valid number.");
		f.AddParam("self", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			if (v.IsNumber()) return new IntrinsicResult(v);
			if (v.IsString()) return new IntrinsicResult(new Value(ParseNumericPrefix(v.AsCString())));
			return new IntrinsicResult(Value.Null);
		};

		// str(x="")
		f = Intrinsic.Create("str");
		f.SetNote("Convert x to a string.");
		f.AddParam("x", Value.make_string(""));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			if (v.IsNull()) return new IntrinsicResult(Value.make_string(""));
			return new IntrinsicResult(v.ToStringValue());
		};

		// upper(self)
		f = Intrinsic.Create("upper");
		f.SetNote("Return a copy of the string with all letters converted to upper case.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			return new IntrinsicResult(v.Upper());
		};

		// lower(self)
		f = Intrinsic.Create("lower");
		f.SetNote("Return a copy of the string with all letters converted to lower case.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			return new IntrinsicResult(v.Lower());
		};

		// char(codePoint=65)
		f = Intrinsic.Create("char");
		f.SetNote("Return a one-character string for the given Unicode code point.");
		f.AddParam("codePoint", new Value(65));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double cp;
			Value e = RequireNumber(v, out cp);
			if (!e.IsNull()) return new IntrinsicResult(e);
			// Reject anything that isn't a Unicode scalar value (this also catches NaN).
			if (!(cp >= 0 && cp < 0x110000) || (cp >= 0xD800 && cp < 0xE000)) {
				return new IntrinsicResult(ErrorTypes.RuntimeError(StringUtils.Format(
					"char: {0} is not a valid code point", v)));
			}
			return new IntrinsicResult(Value.string_from_code_point((int)cp));
		};

		// code(self)
		f = Intrinsic.Create("code");
		f.SetNote("Return the Unicode code point of the first character of the string.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			if (!v.IsString()) return new IntrinsicResult(ErrorTypes.TypeError("string", v));
			return new IntrinsicResult(new Value(v.CodePoint()));
		};

		// len(x)
		f = Intrinsic.Create("len");
		f.SetNote("Return the length of a string (in characters), list, or map.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value container = ctx.GetArg(0);
			Value result = Value.Null;
			if (container.IsList()) {
				result = new Value(container.ListCount());
			} else if (container.IsString()) {
				result = new Value(container.Length());
			} else if (container.IsMap()) {
				result = new Value(container.MapCount());
			}
			return new IntrinsicResult(result);
		};

		// remove(self, index)
		f = Intrinsic.Create("remove");
		f.SetNote("Remove an element from a list (by index) or map (by key), in place, returning 1 if removed; for a string, return a copy with the first occurrence of the given substring removed.");
		f.AffectsState = true;
		f.AddParam("self");
		f.AddParam("index", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value container = ctx.GetArg(0);
			Value index = ctx.GetArg(1);
			int result = 0;
			if (container.IsList()) {
				if (index.IsError()) return ctx.vm.RaiseUncaughtError(index);
				int i = index.IntValue();
				int count = container.ListCount();
				if (i < -count || i >= count) {
					ctx.vm.RaiseRuntimeError("Index Error: list index {0} out of range", new Value(i));
					return IntrinsicResult.Null;
				}
				result = container.ListRemove(i) ? 1 : 0;
			} else if (container.IsMap()) {
				// An error is a legitimate map key; but if it is not one here,
				// terminate rather than quietly answer 0.
				result = container.MapRemove(index) ? 1 : 0;
				if (result == 1) ctx.vm.NoteKeyRemoved(index);
				if (result == 0 && index.IsError()) return ctx.vm.RaiseUncaughtError(index);
			} else if (container.IsString()) {
				// Remove the first occurrence of the given substring.
				if (index.IsError()) return new IntrinsicResult(index);
				if (index.IsNull()) {
					return new IntrinsicResult(ErrorTypes.RuntimeError("remove: argument must not be null"));
				}
				return new IntrinsicResult(container.ReplaceMax(ArgAsString(index, ctx), Value.make_string(""), 1));
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list, map, or string", container));
			}
			return new IntrinsicResult(new Value(result));
		};

		// freeze(x)
		f = Intrinsic.Create("freeze");
		f.SetNote("Make a list or map (and everything it contains) read-only, in place.");
		f.AffectsState = true;
		f.AddParam("x");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			v.Freeze();
			return new IntrinsicResult(Value.Null);
		};

		// isFrozen(x)
		f = Intrinsic.Create("isFrozen");
		f.SetNote("Return 1 if x is frozen (read-only), else 0.");
		f.AddParam("x");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			return new IntrinsicResult(Value.Truth(v.IsFrozen()));
		};

		// frozenCopy(x)
		f = Intrinsic.Create("frozenCopy");
		f.SetNote("Return a frozen (read-only) copy of x, leaving x itself unchanged.");
		f.AddParam("x");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			return new IntrinsicResult(v.FrozenCopy());
		};

		// abs(x=0)
		f = Intrinsic.Create("abs");
		f.SetNote("Return the absolute value of x.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Abs(x)));
		};

		// acos(x=0)
		f = Intrinsic.Create("acos");
		f.SetNote("Return the arc cosine of x, in radians.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Acos(x)));
		};

		// asin(x=0)
		f = Intrinsic.Create("asin");
		f.SetNote("Return the arc sine of x, in radians.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Asin(x)));
		};

		// atan(y=0, x=1)
		f = Intrinsic.Create("atan");
		f.SetNote("Return the arc tangent of y/x, in radians, using the signs of both to find the correct quadrant.");
		f.AddParam("y", Value.zero);
		f.AddParam("x", Value.one);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value vy = ctx.GetArg(0);
			Value vx = ctx.GetArg(1);
			double y, x;
			Value e = RequireNumber(vy, out y);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(vx, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			if (x == 1.0) return new IntrinsicResult(new Value(Math.Atan(y)));
			return new IntrinsicResult(new Value(Math.Atan2(y, x)));
		};

		// ceil(x=0)
		f = Intrinsic.Create("ceil");
		f.SetNote("Return the smallest integer greater than or equal to x.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Ceiling(x)));
		};

		// cos(radians=0)
		f = Intrinsic.Create("cos");
		f.SetNote("Return the cosine of an angle given in radians.");
		f.AddParam("radians", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Cos(x)));
		};

		// floor(x=0)
		f = Intrinsic.Create("floor");
		f.SetNote("Return the largest integer less than or equal to x.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Floor(x)));
		};

		// log(x=0, base=10)
		f = Intrinsic.Create("log");
		f.SetNote("Return the logarithm of x in the given base (default 10).");
		f.AddParam("x", Value.zero);
		f.AddParam("base", new Value(10));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value vx = ctx.GetArg(0);
			Value vb = ctx.GetArg(1);
			double x, b;
			Value e = RequireNumber(vx, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(vb, out b);
			if (!e.IsNull()) return new IntrinsicResult(e);
			double result;
			if (Math.Abs(b - 2.718282) < 0.000001) result = Math.Log(x);
			else result = Math.Log(x) / Math.Log(b);
			return new IntrinsicResult(new Value(result));
		};

		// pi
		f = Intrinsic.Create("pi");
		f.SetNote("Return the value of pi, the ratio of a circle's circumference to its diameter.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(new Value(Math.PI));
		};

		// round(x=0, decimalPlaces=0)
		f = Intrinsic.Create("round");
		f.SetNote("Round x to the given number of decimal places (default 0).");
		f.AddParam("x", Value.zero);
		f.AddParam("decimalPlaces", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value vx = ctx.GetArg(0);
			Value vd = ctx.GetArg(1);
			double num, decimals;
			Value e = RequireNumber(vx, out num);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(vd, out decimals);
			if (!e.IsNull()) return new IntrinsicResult(e);
			int decimalPlaces = (int)decimals;
			if (decimalPlaces >= 0) {
				if (decimalPlaces > 15) decimalPlaces = 15;
				num = Math.Round(num, decimalPlaces, MidpointRounding.AwayFromZero); // CPP: num = Math::Round(num, decimalPlaces);
			} else {
				double pow10 = Math.Pow(10, -decimalPlaces);
				num /= pow10;
				num = Math.Round(num, MidpointRounding.AwayFromZero); // CPP: num = Math::Round(num);
				num *= pow10;
			}
			return new IntrinsicResult(new Value(num));
		};

		// rnd(seed)
		f = Intrinsic.Create("rnd");
		f.SetNote("Return a random number from 0 up to (but not including) 1.  If a seed is given, reseed the generator first.");
		f.AffectsState = true;
		f.AddParam("seed");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			// If a seed is supplied, reseed the generator before drawing.  null
			// means "no seed"; a number (or numeric string) reseeds; any other
			// type is a parameter error.
			if (!v.IsNull()) {
				double seed;
				Value e = RequireNumber(v, out seed);
				if (!e.IsNull()) return new IntrinsicResult(e);
				PRNG.Seed((UInt64)(Int64)seed);
			}
			return new IntrinsicResult(new Value(PRNG.Next()));
		};

		// sign(x=0)
		f = Intrinsic.Create("sign");
		f.SetNote("Return -1 if x is negative, 1 if positive, or 0 if zero.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Sign(x)));
		};

		// sin(radians=0)
		f = Intrinsic.Create("sin");
		f.SetNote("Return the sine of an angle given in radians.");
		f.AddParam("radians", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Sin(x)));
		};

		// sqrt(x=0)
		f = Intrinsic.Create("sqrt");
		f.SetNote("Return the square root of x.");
		f.AddParam("x", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Sqrt(x)));
		};

		// tan(radians=0)
		f = Intrinsic.Create("tan");
		f.SetNote("Return the tangent of an angle given in radians.");
		f.AddParam("radians", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			double x;
			Value e = RequireNumber(v, out x);
			if (!e.IsNull()) return new IntrinsicResult(e);
			return new IntrinsicResult(new Value(Math.Tan(x)));
		};
		// push(self, value)
		f = Intrinsic.Create("push");
		f.SetNote("Append value to the end of a list, or add it as a key (with value 1) to a map; returns self.");
		f.AffectsState = true;
		f.AddParam("self");
		f.AddParam("value", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value value = ctx.GetArg(1);
			if (self.IsList()) {
				self.Push(value);
				return new IntrinsicResult(self);
			} else if (self.IsMap()) {
				self.MapSet(value, Value.one);
				return new IntrinsicResult(self);
			}
			return new IntrinsicResult(ErrorTypes.TypeError("list or map", self));
		};

		// pop(self)
		f = Intrinsic.Create("pop");
		f.SetNote("Remove and return the last element of a list, or remove and return some key of a map.");
		f.AffectsState = true;
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value result = Value.Null;
			if (self.IsList()) {
				result = self.Pop();
			} else if (self.IsMap()) {
				if (self.MapCount() == 0) return new IntrinsicResult(Value.Null);
				MapIterator iter = self.Iterator();
				if (Value.map_iterator_next(ref iter)) { // CPP: if (map_iterator_next(&iter, &result, nullptr)) {
					result = iter.Key;             // CPP: // remove key that was found
					self.MapRemove(result);
					ctx.vm.NoteKeyRemoved(result);
				}
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list or map", self));
			}
			return new IntrinsicResult(result);
		};

		// pull(self)
		f = Intrinsic.Create("pull");
		f.SetNote("Remove and return the first element of a list, or remove and return some key of a map.");
		f.AffectsState = true;
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value result = Value.Null;
			if (self.IsList()) {
				result = self.Pull();
			} else if (self.IsMap()) {
				if (self.MapCount() == 0) return new IntrinsicResult(Value.Null);
				MapIterator iter = self.Iterator();
				if (Value.map_iterator_next(ref iter)) { // CPP: if (map_iterator_next(&iter, &result, nullptr)) {
					result = iter.Key;             // CPP: // remove key that was found
					self.MapRemove(result);
					ctx.vm.NoteKeyRemoved(result);
				}
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list or map", self));
			}
			return new IntrinsicResult(result);
		};

		// insert(self, index, value)
		f = Intrinsic.Create("insert");
		f.SetNote("Insert value into a list at the given index, in place; for a string, return a copy with value inserted at that index.");
		f.AffectsState = true;
		f.AddParam("self");
		f.AddParam("index");
		f.AddParam("value", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			int index = (int)ctx.GetArg(1).NumericVal();
			Value value = ctx.GetArg(2);
			// Valid indexes run from -(count+1) to count, inclusive.
			if (self.IsList()) {
				int count = self.ListCount();
				if (index < -count - 1 || index > count) {
					ctx.vm.RaiseRuntimeError("Index Error: list index {0} out of range", new Value(index));
					return IntrinsicResult.Null;
				}
				self.ListInsert(index, value);
				return new IntrinsicResult(self);
			} else if (self.IsString()) {
				if (value.IsError()) return new IntrinsicResult(value);
				int len = self.Length();
				if (index < -len - 1 || index > len) {
					ctx.vm.RaiseRuntimeError("Index Error: string index {0} out of range", new Value(index));
					return IntrinsicResult.Null;
				}
				return new IntrinsicResult(self.StringInsert(index, value));
			}
			return new IntrinsicResult(ErrorTypes.TypeError("list or string", self));
		};

		// indexOf(self, value, after=null)
		f = Intrinsic.Create("indexOf");
		f.SetNote("Return the index (or key) of the first occurrence of value in a string, list, or map, after the given index if any; null if not found.");
		f.AddParam("self");
		f.AddParam("value", Value.Null, true);
		f.AddParam("after");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value value = ctx.GetArg(1);
			Value after = ctx.GetArg(2);
			Value result = Value.Null;
			Boolean found = false;
			// CPP: Value iterKey, iterVal;
			if (self.IsList()) {
				int afterIdx = -1;
				if (!after.IsNull()) {
					afterIdx = (int)after.NumericVal();
					if (afterIdx < -1) afterIdx += self.ListCount();
				}
				int idx = self.ListIndexOf(value, afterIdx);
				if (idx >= 0) { result = new Value(idx); found = true; }
			} else if (self.IsString()) {
				if (!value.IsString()) return new IntrinsicResult(value.IsError() ? value : Value.Null);
				int afterIdx = -1;
				if (!after.IsNull()) {
					afterIdx = (int)after.NumericVal();
					if (afterIdx < -1) afterIdx += self.Length();
				}
				int idx = self.StringIndexOf(value, afterIdx + 1);
				if (idx >= 0) { result = new Value(idx); found = true; }
			} else if (self.IsMap()) {
				// Find key where value matches
				bool pastAfter = after.IsNull();
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
					if (!pastAfter) {
						if (iter.Key == after) { // CPP: if (iterKey == after) {
							pastAfter = true;
						}
						continue;
					}
					if (iter.Val == value) {  // CPP: if (iterVal == value) {
						result = iter.Key; // CPP: result = iterKey;
						found = true;
						break;
					}
				}
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list, string, or map", self));
			}
			// Searching for an error that is not there answers with the error
			// itself, so that it cannot silently vanish.
			if (!found && value.IsError()) return new IntrinsicResult(value);
			return new IntrinsicResult(result);
		};

		// sort(self, byKey=null, ascending=1)
		f = Intrinsic.Create("sort");
		f.SetNote("Sort a list in place, optionally by the given key of each element, and descending if ascending is false; returns self.");
		f.AffectsState = true;
		f.AddParam("self");
		f.AddParam("byKey");
		f.AddParam("ascending", Value.one);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value byKey = ctx.GetArg(1);
			bool ascending = ctx.GetArg(2).BoolValue();
			if (!self.IsList()) return new IntrinsicResult(ErrorTypes.TypeError("list", self));
			if (self.ListCount() < 2) return new IntrinsicResult(self);
			if (byKey.IsNull()) {
				self.Sort(ascending);
			} else {
				self.SortByKey(byKey, ascending);
			}
			return new IntrinsicResult(self);
		};

		// shuffle(self)
		f = Intrinsic.Create("shuffle");
		f.SetNote("Randomly reorder the elements of a list (or the values of a map), in place.");
		f.AffectsState = true;
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value temp;
			// CPP: Value iterKey, iterVal;
			if (self.IsList()) {
				if (self.IsFrozen()) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen list"); return new IntrinsicResult(Value.Null); }
				// Work on the list's items directly, rather than through
				// ListGet/ListSet, which look up and copy the list on every call.
				int listIdx = self.ItemIndex();
				GCList list = GCManager.Lists.Get(listIdx);
				if (list.Computed) {
					list.Materialize();
					GCManager.Lists.Set(listIdx, list);  // write back materialization
				}
				List<Value> items = list.Items;
				int count = list.Count();
				for (int i = count - 1; i > 0; i--) {
					int j = (int)(PRNG.Next() * (i + 1));
					temp = items[i];
					items[i] = items[j];
					items[j] = temp;
				}
			} else if (self.IsMap()) {
				if (self.IsFrozen()) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen map"); return new IntrinsicResult(Value.Null); }
				// Collect keys and values
				int count = self.MapCount();
				List<Value> keys = new List<Value>(count);
				List<Value> vals = new List<Value>(count);
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
					keys.Add(iter.Key);               // CPP: vals.Add(iterKey);
					vals.Add(iter.Val);               // CPP: vals.Add(iterVal);
				}
				// Fisher-Yates shuffle on values
				for (int i = count - 1; i > 0; i--) {
					int j = (int)(PRNG.Next() * (i + 1));
					temp = vals[i];
					vals[i] = vals[j];
					vals[j] = temp;
				}
				for (int i = 0; i < count; i++) {
					self.MapSet(keys[i], vals[i]);
				}
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list or map", self));
			}
			return new IntrinsicResult(Value.Null);
		};

		// join(self, delimiter=" ")
		f = Intrinsic.Create("join");
		f.SetNote("Join the elements of a list into a string, with delimiter between them.");
		f.AddParam("self");
		f.AddParam("delimiter", Value.make_string(" "));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			if (!self.IsList()) return new IntrinsicResult(ErrorTypes.TypeError("list", self));
			return new IntrinsicResult(self.ListJoin(ctx.GetArg(1)));
		};

		// split(self, delimiter=" ", maxCount=-1)
		f = Intrinsic.Create("split");
		f.SetNote("Split a string into a list of substrings at each delimiter, making at most maxCount parts (if maxCount is not -1).");
		f.AddParam("self");
		f.AddParam("delimiter", Value.make_string(" "));
		f.AddParam("maxCount", new Value(-1));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			if (!self.IsString()) return new IntrinsicResult(ErrorTypes.TypeError("string", self));
			Value delim = ctx.GetArg(1);
			int maxCount = (int)ctx.GetArg(2).NumericVal();
			return new IntrinsicResult(self.SplitMax(delim, maxCount));
		};

		// replace(self, oldval, newval, maxCount=null)
		f = Intrinsic.Create("replace");
		f.SetNote("Replace occurrences of oldval with newval (at most maxCount, if given); in place for a list or map, or as a new copy for a string.");
		f.AffectsState = true;
		f.AddParam("self");
		f.AddParam("oldval", Value.Null, true);
		f.AddParam("newval", Value.Null, true);
		f.AddParam("maxCount");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value oldVal = ctx.GetArg(1);
			Value newVal = ctx.GetArg(2);
			Value maxCountVal = ctx.GetArg(3);
			// CPP: Value iterKey, iterVal;
			int maxCount = maxCountVal.IsNull() ? -1 : (int)maxCountVal.NumericVal();
			if (self.IsList()) {
				// Read the list's items directly, rather than through ListGet/
				// ListSet, which look up and copy the list on every call.  A
				// computed list is materialized only once something matches.
				int listIdx = self.ItemIndex();
				GCList list = GCManager.Lists.Get(listIdx);
				int count = list.Count();
				int found = 0;
				for (int i = 0; i < count; i++) {
					Value item = list.Computed ? list.Get(i) : list.Items[i];
					if (item == oldVal) {
						if (list.Frozen) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen list"); return new IntrinsicResult(Value.Null); }
						if (list.Computed) {
							list.Materialize();
							GCManager.Lists.Set(listIdx, list);  // write back materialization
						}
						list.Items[i] = newVal;
						found++;
						if (maxCount > 0 && found >= maxCount) break;
					}
				}
				if (found == 0 && oldVal.IsError()) return ctx.vm.RaiseUncaughtError(oldVal);
				return new IntrinsicResult(self);
			} else if (self.IsMap()) {
				// Collect keys whose values match
				List<Value> keysToChange = new List<Value>();
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
					if (iter.Val == oldVal) { // CPP: if (iterVal == oldVal) {
						keysToChange.Add(iter.Key);  // CPP: keysToChange.Add(iterKey);
						if (maxCount > 0 && keysToChange.Count >= maxCount) break;
					}
				}
				if (keysToChange.Count == 0 && oldVal.IsError()) return ctx.vm.RaiseUncaughtError(oldVal);
				for (int i = 0; i < keysToChange.Count; i++) {
					self.MapSet(keysToChange[i], newVal);
				}
				return new IntrinsicResult(self);
			} else if (self.IsString()) {
				// A string can hold no error, so one given here comes straight back.
				if (oldVal.IsError()) return new IntrinsicResult(oldVal);
				if (newVal.IsError()) return new IntrinsicResult(newVal);
				oldVal = ArgAsString(oldVal, ctx);
				if (oldVal.Length() == 0) {
					return new IntrinsicResult(ErrorTypes.RuntimeError("replace: oldval argument is empty"));
				}
				return new IntrinsicResult(self.ReplaceMax(oldVal, ArgAsString(newVal, ctx), maxCount));
			}
			return new IntrinsicResult(ErrorTypes.TypeError("list, map, or string", self));
		};

		// sum(self)
		f = Intrinsic.Create("sum");
		f.SetNote("Return the sum of the elements of a list, or the values of a map.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			// CPP: Value iterVal;
			double total = 0;
			if (self.IsList()) {
				// Fetch the list once, rather than per element via ListGet (which
				// looks it up in GCManager.Lists and copies it on every call).
				GCList list = GCManager.Lists.Get(self.ItemIndex());
				int count = list.Count();
				if (list.Computed) {
					for (int i = 0; i < count; i++) {
						Value item = list.Get(i);
						if (item.IsError()) return new IntrinsicResult(item);
						total += item.NumericVal();
					}
				} else {
					List<Value> items = list.Items;
					for (int i = 0; i < count; i++) {
						Value item = items[i];
						if (item.IsError()) return new IntrinsicResult(item);
						total += item.NumericVal();
					}
				}
			} else if (self.IsMap()) {
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, nullptr, &iterVal)) {
					if (iter.Val.IsError()) return new IntrinsicResult(iter.Val);  // CPP: if (iterVal.IsError()) return IntrinsicResult(iterVal);
					total += iter.Val.NumericVal();   // CPP: total += iterVal.NumericVal();
				}
			} else {
				return new IntrinsicResult(Value.zero);
			}
			if (total == (int)total && total >= Int32.MinValue && total <= Int32.MaxValue) {
				return new IntrinsicResult(new Value((int)total));
			}
			return new IntrinsicResult(new Value(total));
		};

		// slice(seq, from=0, to=null)
		f = Intrinsic.Create("slice");
		f.SetNote("Return the part of a string or list from index `from` up to (but not including) index `to`.");
		f.AddParam("seq");
		f.AddParam("from", Value.zero);
		f.AddParam("to");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value seq = ctx.GetArg(0);
			int fromIdx = (int)ctx.GetArg(1).NumericVal();
			if (seq.IsList()) {
				int count = seq.ListCount();
				int toIdx = ctx.GetArg(2).IsNull() ? count : (int)ctx.GetArg(2).NumericVal();
				return new IntrinsicResult(seq.ListSlice(fromIdx, toIdx));
			} else if (seq.IsString()) {
				int slen = seq.Length();
				int toIdx = ctx.GetArg(2).IsNull() ? slen : (int)ctx.GetArg(2).NumericVal();
				return new IntrinsicResult(seq.StringSlice(fromIdx, toIdx));
			}
			return new IntrinsicResult(ErrorTypes.TypeError("list or string", seq));
		};

		// indexes(self)
		f = Intrinsic.Create("indexes");
		f.SetNote("Return a list of the valid indexes of a string or list, or the keys of a map.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value result = Value.Null;
			// CPP: Value iterKey;
			if (self.IsList()) {
				int count = self.ListCount();
				result = Value.make_list(count);
				for (int i = 0; i < count; i++) {
					result.Push(new Value(i));
				}
				return new IntrinsicResult(result);
			} else if (self.IsString()) {
				int slen = self.Length();
				result = Value.make_list(slen);
				for (int i = 0; i < slen; i++) {
					result.Push(new Value(i));
				}
				return new IntrinsicResult(result);
			} else if (self.IsMap()) {
				result = Value.make_list(self.MapCount());
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, nullptr)) {
					result.Push(iter.Key);  // CPP: result.Push(iterKey);
				}
			} else {
				return new IntrinsicResult(ErrorTypes.TypeError("list, string, or map", self));
			}
			return new IntrinsicResult(result);
		};

		// hasIndex(self, index)
		f = Intrinsic.Create("hasIndex");
		f.SetNote("Return 1 if index is a valid index of the string or list, or a key of the map; else 0.");
		f.AddParam("self");
		f.AddParam("index", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value index = ctx.GetArg(1);
			if (self.IsList()) {
				if (!index.IsNumber()) return new IntrinsicResult(index.IsError() ? index : Value.zero);
				int i = (int)index.NumericVal();
				int count = self.ListCount();
				return new IntrinsicResult(Value.Truth(i >= -count && i < count));
			} else if (self.IsString()) {
				if (!index.IsNumber()) return new IntrinsicResult(index.IsError() ? index : Value.zero);
				int i = (int)index.NumericVal();
				int slen = self.Length();
				return new IntrinsicResult(Value.Truth(i >= -slen && i < slen));
			} else if (self.IsMap()) {
				if (self.HasKey(index)) return new IntrinsicResult(Value.one);
				return new IntrinsicResult(index.IsError() ? index : Value.zero);
			}
			return new IntrinsicResult(ErrorTypes.TypeError("list, string, or map", self));
		};

		// values(self)
		f = Intrinsic.Create("values");
		f.SetNote("Return a list of the values of a map, the characters of a string, or the elements of a list.");
		f.AddParam("self");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value result = self;
			// CPP: Value iterVal;
			if (self.IsMap()) {
				result = Value.make_list(self.MapCount());
				MapIterator iter = self.Iterator();
				while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, nullptr, &iterVal)) {
					result.Push(iter.Val);      // CPP: result.Push(iterVal);
				}
			} else if (self.IsString()) {
				int slen = self.Length();
				result = Value.make_list(slen);
				for (int i = 0; i < slen; i++) {
					result.Push(self.Substring(i, 1));
				}
			} else if (!self.IsList()) {
				// A list returns itself (its values are its elements); any other
				// non-container type is an error.
				return new IntrinsicResult(ErrorTypes.TypeError("list, string, or map", self));
			}
			return new IntrinsicResult(result);
		};

		// range(from=0, to=0, step=null)
		f = Intrinsic.Create("range");
		f.SetNote("Return a list of numbers from `from` to `to` (inclusive), counting by step (default 1 or -1).");
		f.AddParam("from", Value.zero);
		f.AddParam("to", Value.zero);
		f.AddParam("step");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value vFrom = ctx.GetArg(0);
			Value vTo = ctx.GetArg(1);
			Value vStep = ctx.GetArg(2);
			double fromVal, toVal;
			Value e = RequireNumber(vFrom, out fromVal);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(vTo, out toVal);
			if (!e.IsNull()) return new IntrinsicResult(e);
			double step;
			if (vStep.IsNull()) {
				step = (toVal >= fromVal) ? 1 : -1;
			} else {
				e = RequireNumber(vStep, out step);
				if (!e.IsNull()) return new IntrinsicResult(e);
			}
			if (step == 0) {
				return new IntrinsicResult(ErrorTypes.RuntimeError("range() step may not be zero"));
			}
			// Note: floor (not truncation toward zero) is required here, so that
			// a partial step in the wrong direction yields no elements at all.
			double rawCount = Math.Floor((toVal - fromVal) / step) + 1.0;
			if (StringUtils.IsNaN(rawCount) || rawCount > Value.MAX_COLLECTION_SIZE) {
				return new IntrinsicResult(ErrorTypes.RuntimeError(
					"range() result too large (exceeds maximum list size)"));
			}
			int count = (rawCount < 0) ? 0 : (int)rawCount;
			// Build a computed list: element i is fromVal + step*i.  This is O(1)
			// to construct and materializes lazily only if the list is mutated.
			Value result = GCManager.NewComputedList(new Value(fromVal), new Value(step), count);
			return new IntrinsicResult(result);
		};

		// list
		//    Returns a map that represents the list datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable refers to a list.  You can also
		//    assign new methods here to make them available on all lists.
		f = Intrinsic.Create("list");
		f.SetNote("Return the list type map.  Use with `isa` to test for a list, or add methods to it for all lists.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.ListType());
		};

		// string
		//    Returns a map that represents the string datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable refers to a string.  You can also
		//    assign new methods here to make them available on all strings.
		f = Intrinsic.Create("string");
		f.SetNote("Return the string type map.  Use with `isa` to test for a string, or add methods to it for all strings.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.StringType());
		};

		// map
		//    Returns a map that represents the map datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable refers to a map.  You can also
		//    assign new methods here to make them available on all maps.
		f = Intrinsic.Create("map");
		f.SetNote("Return the map type map.  Use with `isa` to test for a map, or add methods to it for all maps.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.MapType());
		};

		// number
		//    Returns a map that represents the number datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable contains a number.
		f = Intrinsic.Create("number");
		f.SetNote("Return the number type map.  Use with `isa` to test for a number.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.NumberType());
		};

		// funcRef
		//    Returns a map that represents the funcRef datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable refers to a function.
		//    (Remember to use @ to avoid invoking the function!)
		f = Intrinsic.Create("funcRef");
		f.SetNote("Return the funcRef type map.  Use with `isa` to test for a function (with @ to avoid calling it).");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.FunctionType());
		};

		// error
		//    Returns a map that represents the error datatype in
		//    MiniScript's core type system.  This can be used with `isa`
		//    to check whether a variable refers to an error.
		f = Intrinsic.Create("error");
		f.SetNote("Return the error type map.  Use with `isa` to test for an error; its subtypes are the built-in error types.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.ErrorType());
		};

		// time
		//    Returns the number of seconds (double) elapsed since the VM
		//    started running (i.e., since VM.Reset was called).
		f = Intrinsic.Create("time");
		f.SetNote("Return the number of seconds since the script started running.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(new Value(ctx.vm.ElapsedTime()));
		};

		// wait(seconds=1)
		//    Pause execution of this script for some amount of time.
		// seconds (default 1.0): how many seconds to wait
		// See also: time, yield
		f = Intrinsic.Create("wait");
		f.SetNote("Pause execution for the given number of seconds.");
		f.AffectsState = true;
		f.AddParam("seconds", Value.one);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			double now = ctx.vm.ElapsedTime();
			Value vSeconds;
			if (partialResult.done) {
				// Fresh call: calculate end time and return as partial result
				vSeconds = ctx.GetArg(0);
				double interval = vSeconds.NumericVal();
				// We are about to be idle for a while, so this is a cheap moment
				// to collect -- the pause hides inside the wait.  Only on the
				// fresh call: the continuation below runs on every VM step until
				// the wait expires, and collecting there would fire repeatedly.
				GCManager.MaybeCollect(true);
				return new IntrinsicResult(new Value(now + interval), false);
			} else {
				// Continuation: check if we've waited long enough
				if (now > partialResult.result.NumericVal()) return IntrinsicResult.Null;
				return partialResult;
			}
		};

		// yield
		//    Pause execution of the script until the next "tick" of the
		//    host app.  In Mini Micro, for example, this waits until the
		//    next 60Hz frame.  If you're doing something in a tight loop,
		//    calling yield is polite to the host app or other scripts.
		f = Intrinsic.Create("yield");
		f.SetNote("Pause until the next tick of the host app, letting other work proceed.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			ctx.vm.RequestYield();
			// Control is going back to the host anyway; take the opportunity.
			GCManager.MaybeCollect(true);
			return IntrinsicResult.Null;
		};

		// stackTrace
		//    Return the current call stack as a list of strings, innermost
		//    (most recent) call first.  Each string has the form
		//    "{file} line {lineNum}", e.g. "listUtil.ms line 42".
		//    The file name is "(current program)" for source loaded without
		//    a file name.
		f = Intrinsic.Create("stackTrace");
		f.SetNote("Return the current call stack as a list of strings, innermost call first.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.BuildStackTrace());
		};

		// _in
		//    Return the REPL input history list.  Each entry is a string
		//    containing one complete (possibly multi-line) REPL interaction.
		//    Only meaningful when running in REPL mode; otherwise returns null.
		f = Intrinsic.Create("_in");
		f.SetNote("Return the list of REPL inputs (null if not running the REPL).");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(replInList);
		};

		// _out
		//    Return the REPL output history list.  Each entry corresponds to
		//    the implicit (expression-result) output of the matching _in entry,
		//    or null if that interaction produced no implicit output.
		//    Only meaningful when running in REPL mode; otherwise returns null.
		f = Intrinsic.Create("_out");
		f.SetNote("Return the list of REPL results, matching the entries of _in (null if not running the REPL).");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(replOutList);
		};

		// Note: `_` is no longer an intrinsic.  Instead, the REPL loop assigns
		// the global variable `_` to the most recent implicit result (see
		// App.cs / Interpreter.SetGlobalValue).  In non-REPL contexts `_` is
		// simply undefined unless the user assigns to it.

		// reset
		//    Clear all user-defined globals and reset the REPL history lists.
		//    Takes effect immediately: any code following reset in the same
		//    statement sees the cleared state.
		f = Intrinsic.Create("reset");
		f.SetNote("Clear all user-defined globals, and the REPL history.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			replInList = Value.make_list(0);
			replOutList = Value.make_list(0);
			Interpreter interp = ctx.vm.GetInterpreter();
			if (interp != null) interp.ClearGlobals();
			GCManager.FullCollectGarbage();
			return IntrinsicResult.Null;
		};

		// bitAnd(i=0, j=0)
		f = Intrinsic.Create("bitAnd");
		f.SetNote("Return the bitwise AND of integers i and j.");
		f.AddParam("i", Value.zero);
		f.AddParam("j", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value ai = ctx.GetArg(0);
			Value aj = ctx.GetArg(1);
			Double vi, vj;
			Value e = RequireNumber(ai, out vi);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(aj, out vj);
			if (!e.IsNull()) return new IntrinsicResult(e);
			UInt64 ui = (UInt64)Math.Abs(vi);
			UInt64 uj = (UInt64)Math.Abs(vj);
			Int32 si = vi < 0 ? 1 : 0;
			Int32 sj = vj < 0 ? 1 : 0;
			Int32 sign = si & sj;
			Double result = (Double)(ui & uj);
			return new IntrinsicResult(new Value(sign != 0 ? -result : result));
		};

		// bitOr(i=0, j=0)
		f = Intrinsic.Create("bitOr");
		f.SetNote("Return the bitwise OR of integers i and j.");
		f.AddParam("i", Value.zero);
		f.AddParam("j", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value ai = ctx.GetArg(0);
			Value aj = ctx.GetArg(1);
			Double vi, vj;
			Value e = RequireNumber(ai, out vi);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(aj, out vj);
			if (!e.IsNull()) return new IntrinsicResult(e);
			UInt64 ui = (UInt64)Math.Abs(vi);
			UInt64 uj = (UInt64)Math.Abs(vj);
			Int32 si = vi < 0 ? 1 : 0;
			Int32 sj = vj < 0 ? 1 : 0;
			Int32 sign = si | sj;
			Double result = (Double)(ui | uj);
			return new IntrinsicResult(new Value(sign != 0 ? -result : result));
		};

		// bitXor(i=0, j=0)
		f = Intrinsic.Create("bitXor");
		f.SetNote("Return the bitwise exclusive OR of integers i and j.");
		f.AddParam("i", Value.zero);
		f.AddParam("j", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value ai = ctx.GetArg(0);
			Value aj = ctx.GetArg(1);
			Double vi, vj;
			Value e = RequireNumber(ai, out vi);
			if (!e.IsNull()) return new IntrinsicResult(e);
			e = RequireNumber(aj, out vj);
			if (!e.IsNull()) return new IntrinsicResult(e);
			UInt64 ui = (UInt64)Math.Abs(vi);
			UInt64 uj = (UInt64)Math.Abs(vj);
			Int32 si = vi < 0 ? 1 : 0;
			Int32 sj = vj < 0 ? 1 : 0;
			Int32 sign = si ^ sj;
			Double result = (Double)(ui ^ uj);
			return new IntrinsicResult(new Value(sign != 0 ? -result : result));
		};

		// hash(obj)
		f = Intrinsic.Create("hash");
		f.SetNote("Return a hash code for obj.  Equal values have equal hashes; the hash may differ between runs or platforms.");
		f.AddParam("obj", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value v = ctx.GetArg(0);
			// Report the hash as unsigned, as C++ does (rather than as a negative number
			// whenever the top bit is set).  The hash itself is arbitrary: consistent
			// within a run, but not guaranteed across runs, versions, or platforms.
			return new IntrinsicResult(new Value((UInt32)v.Hash()));
		};

		// refEquals(a, b)
		f = Intrinsic.Create("refEquals");
		f.SetNote("Return 1 if a and b are the very same object (not merely equal values), else 0.");
		f.AddParam("a", Value.Null, true);
		f.AddParam("b", Value.Null, true);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value a = ctx.GetArg(0);
			Value b = ctx.GetArg(1);
			return new IntrinsicResult(Value.Truth(a.RefEquals(b)));
		};

		// version
		f = Intrinsic.Create("version");
		f.SetNote("Return a map of version information about MiniScript, the platform, and the host app.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (_versionMap.IsNull()) {
				_versionMap = Value.make_map(6);
				_versionMap.MapSet("miniscript", MiniScriptVersion);
				_versionMap.MapSet("buildDate", BuildDate());
				_versionMap.MapSet("platform", PlatformName());
				_versionMap.MapSet("host", hostVersion);
				_versionMap.MapSet("hostName", hostName);
				_versionMap.MapSet("hostInfo", hostInfo);
				_versionMap.Freeze();
			}
			return new IntrinsicResult(_versionMap);
		};

		// gc.collect(full=false)  — underlying implementation for gc.collect
		_gcCollectIntr = Intrinsic.Create("");
		f = _gcCollectIntr;
		f.SetNote("Run the garbage collector; pass true for a full collection.");
		f.AffectsState = true;
		f.AddParam("full", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value vFull = ctx.GetArg(0);
			if (vFull.BoolValue()) {
				GCManager.FullCollectGarbage();
			} else {
				GCManager.CollectGarbage();
			}
			return IntrinsicResult.Null;
		};

		// gc.stats  — underlying implementation for gc.stats
		_gcStatsIntr = Intrinsic.Create("");
		f = _gcStatsIntr;
		f.SetNote("Return a map giving the number of live objects of each kind.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value result = Value.make_map(8);
			int bigStrings     = GCManager.BigStrings.LiveCount();
			int internedStrings = GCManager.InternedStrings.LiveCount();
			int lists          = GCManager.Lists.LiveCount();
			int maps           = GCManager.Maps.LiveCount();
			int errors         = GCManager.Errors.LiveCount();
			int functions      = GCManager.Functions.LiveCount();
			int handles        = GCManager.Handles.LiveCount();
			int total = bigStrings + internedStrings + lists + maps + errors + functions + handles;
			result.MapSet("bigStrings",      new Value(bigStrings));
			result.MapSet("internedStrings", new Value(internedStrings));
			result.MapSet("lists",           new Value(lists));
			result.MapSet("maps",            new Value(maps));
			result.MapSet("errors",          new Value(errors));
			result.MapSet("functions",       new Value(functions));
			result.MapSet("handles",         new Value(handles));
			result.MapSet("total",           new Value(total));
			result.Freeze();
			return new IntrinsicResult(result);
		};

		// gc — returns a map with GC utility functions: collect and stats.
		f = Intrinsic.Create("gc");
		f.SetNote("Return a map of garbage-collector functions: collect and stats.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GCMap());
		};

		// intrinsics — returns a map of all the named intrinsic functions this VM has.
		f = Intrinsic.Create("intrinsics");
		f.SetNote("Return a map of all the named intrinsic functions available.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ctx.vm.IntrinsicsMap());
		};

	}

	public static Value GCMap() {
		if (_gcMap.IsNull()) {
			_gcMap = Value.make_map(2);
			if (_gcCollectIntr != null) _gcMap.MapSet("collect", _gcCollectIntr.GetFunc());
			if (_gcStatsIntr != null) _gcMap.MapSet("stats", _gcStatsIntr.GetFunc());
			_gcMap.Freeze();
		}
		return _gcMap;
	}
	private static Value _gcMap = Value.Null;
	private static Intrinsic _gcCollectIntr = null;
	private static Intrinsic _gcStatsIntr = null;
	private static Value _versionMap = Value.Null;

	public delegate void VoidCallback(); // H: 
	private static List<VoidCallback> _invalidateCallbacks = null;

	public static void RegisterInvalidateCallback(VoidCallback callback) {
		if (_invalidateCallbacks == null) _invalidateCallbacks = new List<VoidCallback>();
		_invalidateCallbacks.Add(callback);
	}

	// Discard the type map templates (and other cached maps), so they are rebuilt
	// from the current intrinsics on next use.  This affects only namespaces
	// that have not yet copied a template; to reset a running program's type
	// maps, use Globals.ResetTypeMaps (as the `reset` intrinsic does).
	public static void InvalidateTypeMaps() {
		_listType = Value.Null;
		_stringType = Value.Null;
		_mapType = Value.Null;
		_numberType = Value.Null;
		_functionType = Value.Null;
		_errorType = Value.Null;
		_gcMap = Value.Null;
		_versionMap = Value.Null;
		Intrinsic.ClearShortNames();
		if (_invalidateCallbacks != null) {
			for (Int32 i = 0; i < _invalidateCallbacks.Count; i++) _invalidateCallbacks[i]();
		}
	}


}

}
