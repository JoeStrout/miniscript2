// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CoreIntrinsics.cs

#include "CoreIntrinsics.g.h"
#include "Intrinsic.g.h"
#include "value_list.h"
#include "value_string.h"
#include "value_map.h"
#include "IOHelper.g.h"
#include "StringUtils.g.h"
#include "VM.g.h"
#include "IntrinsicAPI.g.h"
#include "CS_Math.h"
#include "CS_value_util.h"
#include "Interpreter.g.h"
#include "PRNG.g.h"
#include "PerProgram.g.h"
#include "Globals.g.h"
#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <fstream>
#include <string>
#endif

namespace MiniScript {

String CoreIntrinsics::BuildDate() {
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
}
String CoreIntrinsics::PlatformName() {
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
}
String CoreIntrinsics::hostName = "";
String CoreIntrinsics::hostInfo = "";
String CoreIntrinsics::hostVersion = "";
Value CoreIntrinsics::RequireNumber(Value v,double* result) {
	if (v.IsNumber()) { *result = v.NumericVal(); return Value::Null; }
	if (v.IsString()) {
		if (StringUtils::TryParseDouble(v.AsCString(), &*result)) return Value::Null;
		*result = 0.0;
		return ErrorTypes::FormatError(StringUtils::Format("'{0}' is not a valid number", v.AsCString()));
	}
	*result = 0.0;
	return ErrorTypes::TypeError("number", v);
}
Double CoreIntrinsics::ParseNumericPrefix(String s) {
	Int32 len = s.Length();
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
	return StringUtils::ParseDouble(s.Substring(start, pos - start));
}
Value CoreIntrinsics::ArgAsString(Value v,Context ctx) {
	if (v.IsString()) return v;
	if (v.IsNull()) return Value::make_string("");
	return v.ToStringValue(ctx.vm);
}
void CoreIntrinsics::AddIntrinsicToMap(Value map,String methodName) {
	Intrinsic intr = Intrinsic::GetByName(methodName);
	if (!IsNull(intr)) {
		map.MapSet(methodName, intr.GetFunc());
	} else {
		IOHelper::Print(StringUtils::Format("Intrinsic not found: {0}", methodName));
	}
}
Value CoreIntrinsics::ListType() {
	if (_listType.IsNull()) {
		_listType = Value::make_map(16);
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
		Intrinsic::AddShortName(_listType, "list");
	}
	return _listType;
}
Value CoreIntrinsics::_listType = Value::Null;
Value CoreIntrinsics::StringType() {
	if (_stringType.IsNull()) {
		_stringType = Value::make_map(16);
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
		Intrinsic::AddShortName(_stringType, "string");
	}
	return _stringType;
}
Value CoreIntrinsics::_stringType = Value::Null;
Value CoreIntrinsics::MapType() {
	if (_mapType.IsNull()) {
		_mapType = Value::make_map(16);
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
		Intrinsic::AddShortName(_mapType, "map");
	}
	return _mapType;
}
Value CoreIntrinsics::_mapType = Value::Null;
Value CoreIntrinsics::NumberType() {
	if (_numberType.IsNull()) {
		_numberType = Value::make_map(4);
		Intrinsic::AddShortName(_numberType, "number");
	}
	return _numberType;
}
Value CoreIntrinsics::_numberType = Value::Null;
Value CoreIntrinsics::FunctionType() {
	if (_functionType.IsNull()) {
		_functionType = Value::make_map(4);
		Intrinsic::AddShortName(_functionType, "funcRef");
	}
	return _functionType;
}
Value CoreIntrinsics::_functionType = Value::Null;
Value CoreIntrinsics::ErrorType() {
	if (_errorType.IsNull()) {
		_errorType = Value::make_map(4);
		if (!IsNull(_errorErrIntr)) {
			_errorType.MapSet("err", _errorErrIntr.GetFunc());
		}
		Intrinsic::AddShortName(_errorType, "error");
	}
	return _errorType;
}
Value CoreIntrinsics::_errorType = Value::Null;
Intrinsic CoreIntrinsics::_errorErrIntr = nullptr;
PerProgram CoreIntrinsics::_listTypePP = nullptr;
PerProgram CoreIntrinsics::_stringTypePP = nullptr;
PerProgram CoreIntrinsics::_mapTypePP = nullptr;
PerProgram CoreIntrinsics::_numberTypePP = nullptr;
PerProgram CoreIntrinsics::_functionTypePP = nullptr;
PerProgram CoreIntrinsics::_errorTypePP = nullptr;
Value CoreIntrinsics::CopyListType() {
	return ListType().MapConcat(Value::Null);
}
Value CoreIntrinsics::CopyStringType() {
	return StringType().MapConcat(Value::Null);
}
Value CoreIntrinsics::CopyMapType() {
	return MapType().MapConcat(Value::Null);
}
Value CoreIntrinsics::CopyNumberType() {
	return NumberType().MapConcat(Value::Null);
}
Value CoreIntrinsics::CopyFunctionType() {
	return FunctionType().MapConcat(Value::Null);
}
Value CoreIntrinsics::CopyErrorType() {
	return ErrorType().MapConcat(Value::Null);
}
void CoreIntrinsics::EnsureTypeMapPerPrograms() {
	if (!IsNull(_listTypePP)) return;
	_listTypePP = PerProgram::New(CoreIntrinsics::CopyListType, "list");
	_stringTypePP = PerProgram::New(CoreIntrinsics::CopyStringType, "string");
	_mapTypePP = PerProgram::New(CoreIntrinsics::CopyMapType, "map");
	_numberTypePP = PerProgram::New(CoreIntrinsics::CopyNumberType, "number");
	_functionTypePP = PerProgram::New(CoreIntrinsics::CopyFunctionType, "funcRef");
	_errorTypePP = PerProgram::New(CoreIntrinsics::CopyErrorType, "error");
}
Value CoreIntrinsics::ListTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _listTypePP.GetFor(g);
}
Value CoreIntrinsics::StringTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _stringTypePP.GetFor(g);
}
Value CoreIntrinsics::MapTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _mapTypePP.GetFor(g);
}
Value CoreIntrinsics::NumberTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _numberTypePP.GetFor(g);
}
Value CoreIntrinsics::FunctionTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _functionTypePP.GetFor(g);
}
Value CoreIntrinsics::ErrorTypeIn(Globals g) {
	EnsureTypeMapPerPrograms();
	return _errorTypePP.GetFor(g);
}
Value CoreIntrinsics::_EOL = Value::make_string("\n");
Value CoreIntrinsics::replInList = Value::Null;
Value CoreIntrinsics::replOutList = Value::Null;
void CoreIntrinsics::MarkRoots(object user_data) {
	GCManager::Mark(_listType);
	GCManager::Mark(_stringType);
	GCManager::Mark(_mapType);
	GCManager::Mark(_numberType);
	GCManager::Mark(_functionType);
	GCManager::Mark(_errorType);
	GCManager::Mark(_gcMap);
	GCManager::Mark(_versionMap);
	GCManager::Mark(replInList);
	GCManager::Mark(replOutList);
}
void CoreIntrinsics::Init() {
	GCManager::RegisterMarkCallback(CoreIntrinsics::MarkRoots, nullptr);

	Intrinsic f;

	// print(s="")
	f = Intrinsic::Create("print");
	f.set_AffectsState(Boolean(true));
	f.AddParam("s", Value::make_string(""), Boolean(true));
	f.AddParam("delimiter", _EOL);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		String s = ctx.GetArg(0).ToStringValue(ctx.vm).AsCString();
		Value delimiterVal = ctx.GetArg(1);
		Interpreter interp = ctx.vm.GetInterpreter();
		if (!IsNull(interp) && !IsNull(interp.standardOutput())) {
			if (delimiterVal.IsNull()) {
				interp.standardOutput()(s, Boolean(true));
			} else {
				String delimiter = delimiterVal.AsCString();
				if (delimiter == "\n") {
					interp.standardOutput()(s, Boolean(true));
				} else {
					interp.standardOutput()(s + delimiter, Boolean(false));
				}
			}
		} else {
			IOHelper::Print(s);
		}
		return IntrinsicResult(Value::Null);
	});

	// input(prompt=null)
	f = Intrinsic::Create("input");
	f.set_AffectsState(Boolean(true));
	f.AddParam("prompt", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		String prompt =  String::New("");
		if (!ctx.GetArg(0).IsNull()) {
			prompt = StringUtils::Format("{0}", ctx.GetArg(0));
		}
		String result;
		// At end of file we return null, which a script can test for; any
		// string we could return instead would collide with a line the user
		// might actually type, leaving no way to break out of an input loop.
		if (!IOHelper::TryInput(prompt, &result)) {
			// A Ctrl-C handled by the host (the REPL) cuts the read short; stop
			// the program here rather than letting it carry on with a null.
			if (IOHelper::InterruptRequested()) ctx.vm.Stop();
			return IntrinsicResult(Value::Null);
		}
		return IntrinsicResult(Value::make_string(result));
	});

	// err(msg, inner=null) — global intrinsic: create a new error value.
	f = Intrinsic::Create("err");
	f.AddParam("msg");
	f.AddParam("inner", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value msg = ctx.GetArg(0);
		Value inner = ctx.GetArg(1);
		if (!msg.IsString()) msg = msg.ToStringValue(ctx.vm);
		return IntrinsicResult(Value::make_error(msg, inner, ctx.vm.BuildStackTrace(), Value::Null));
	});

	// err method on ErrorType: se.err(msg, inner=null) creates a new error
	// whose __isa is se.  Terminates if this would create an __isa cycle.
	_errorErrIntr = Intrinsic::Create("");
	f = _errorErrIntr;
	f.AddParam("self", Value::Null, Boolean(true));
	f.AddParam("msg");
	f.AddParam("inner", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value msg = ctx.GetArg(1);
		Value inner = ctx.GetArg(2);
		if (!self.IsError()) {
			ctx.vm.RaiseRuntimeError("err method called on non-error value");
			return IntrinsicResult::Null;
		}
		if (!msg.IsString()) msg = msg.ToStringValue(ctx.vm);
		// Build the new error with self as __isa.  Then verify no cycle.
		Value newErr = Value::make_error(msg, inner, ctx.vm.BuildStackTrace(), self);
		// Walk chain from newErr to check for loop (if newErr appears again).
		Value current = self;
		for (int depth = 0; depth < 256; depth++) {
			if (current.IsNull()) break;
			if (!current.IsError()) break;
			if (current.RefEquals(newErr)) {
				ctx.vm.RaiseRuntimeError("err: __isa chain would form a cycle");
				return IntrinsicResult::Null;
			}
			current = current.Isa();
		}
		return IntrinsicResult(newErr);
	});

	// info(ref)
	f = Intrinsic::Create("info");
	f.AddParam("ref", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value arg = ctx.GetArg(0);
		Value result = Value::make_map(8);
		Value parameters = Value::Null;
		Value pinfo = Value::Null;
		result.MapSet("type", arg.TypeName());
		if (arg.IsList()) {
			Boolean computed = GCManager::Lists.Get(arg.ItemIndex()).Computed;
			result.MapSet("computed", Value::Truth(computed));
			result.MapSet("frozen", Value::Truth(arg.IsFrozen()));
		} else if (arg.IsMap()) {
			result.MapSet("frozen", Value::Truth(arg.IsFrozen()));
		} else if (arg.IsFuncRef()) {
			FuncDef func = arg.FunctionDef();
			result.MapSet("name", func.Name());
			result.MapSet("note", func.Note());
			// Where the function was defined, in stack-trace form.  Empty for
			// a function with no source of its own -- an intrinsic, or one
			// assembled from .msa -- and reported as null rather than "".
			if (func.SourceLoc() == "") {
				result.MapSet("sourceLoc", Value::Null);
			} else {
				result.MapSet("sourceLoc", Value::make_string(func.SourceLoc()));
			}
			parameters = Value::make_list(func.ParamNames().Count());
			for (int i=0; i < func.ParamNames().Count(); i++) {
				pinfo = Value::make_map(2);
				pinfo.MapSet("name", func.ParamNames()[i]);
				pinfo.MapSet("default", func.ParamDefaults()[i]);
				parameters.Push(pinfo);
			}
			result.MapSet("params", parameters);
			if (arg.OuterVars().IsNull()) {
				result.MapSet("closure", Value::zero);
			} else {
				result.MapSet("closure", Value::one);
			}
		} else if (arg.IsError()) {
			result.MapSet("message", arg.Message());
			result.MapSet("inner", arg.Inner());
			result.MapSet("stack", arg.Stack());
			result.MapSet("isa", arg.Isa());
		}
		result.Freeze();
		return IntrinsicResult(result);
	});

	// val(self=0)
	f = Intrinsic::Create("val");
	f.AddParam("self", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		if (v.IsNumber()) return IntrinsicResult(v);
		if (v.IsString()) return IntrinsicResult(Value(ParseNumericPrefix(v.AsCString())));
		return IntrinsicResult(Value::Null);
	});

	// str(x="")
	f = Intrinsic::Create("str");
	f.AddParam("x", Value::make_string(""));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		if (v.IsNull()) return IntrinsicResult(Value::make_string(""));
		return IntrinsicResult(v.ToStringValue(ctx.vm));
	});

	// upper(self)
	f = Intrinsic::Create("upper");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		return IntrinsicResult(v.Upper());
	});

	// lower(self)
	f = Intrinsic::Create("lower");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		return IntrinsicResult(v.Lower());
	});

	// char(codePoint=65)
	f = Intrinsic::Create("char");
	f.AddParam("codePoint", Value(65));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double cp;
		Value e = RequireNumber(v, &cp);
		if (!e.IsNull()) return IntrinsicResult(e);
		// Reject anything that isn't a Unicode scalar value (this also catches NaN).
		if (!(cp >= 0 && cp < 0x110000) || (cp >= 0xD800 && cp < 0xE000)) {
			return IntrinsicResult(ErrorTypes::RuntimeError(StringUtils::Format(
				"char: {0} is not a valid code point", v)));
		}
		return IntrinsicResult(Value::string_from_code_point((int)cp));
	});

	// code(self)
	f = Intrinsic::Create("code");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		if (!v.IsString()) return IntrinsicResult(ErrorTypes::TypeError("string", v));
		return IntrinsicResult(Value(v.CodePoint()));
	});

	// len(x)
	f = Intrinsic::Create("len");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value container = ctx.GetArg(0);
		Value result = Value::Null;
		if (container.IsList()) {
			result = Value(container.ListCount());
		} else if (container.IsString()) {
			result = Value(container.Length());
		} else if (container.IsMap()) {
			result = Value(container.MapCount());
		}
		return IntrinsicResult(result);
	});

	// remove(self, index)
	f = Intrinsic::Create("remove");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.AddParam("index", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value container = ctx.GetArg(0);
		Value index = ctx.GetArg(1);
		int result = 0;
		if (container.IsList()) {
			if (index.IsError()) return ctx.vm.RaiseUncaughtError(index);
			int i = index.IntValue();
			int count = container.ListCount();
			if (i < -count || i >= count) {
				ctx.vm.RaiseRuntimeError("Index Error: list index {0} out of range", Value(i));
				return IntrinsicResult::Null;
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
			if (index.IsError()) return IntrinsicResult(index);
			if (index.IsNull()) {
				return IntrinsicResult(ErrorTypes::RuntimeError("remove: argument must not be null"));
			}
			return IntrinsicResult(container.ReplaceMax(ArgAsString(index, ctx), Value::make_string(""), 1));
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list, map, or string", container));
		}
		return IntrinsicResult(Value(result));
	});

	// freeze(x)
	f = Intrinsic::Create("freeze");
	f.set_AffectsState(Boolean(true));
	f.AddParam("x");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		v.Freeze();
		return IntrinsicResult(Value::Null);
	});

	// isFrozen(x)
	f = Intrinsic::Create("isFrozen");
	f.AddParam("x");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		return IntrinsicResult(Value::Truth(v.IsFrozen()));
	});

	// frozenCopy(x)
	f = Intrinsic::Create("frozenCopy");
	f.AddParam("x");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		return IntrinsicResult(v.FrozenCopy());
	});

	// abs(x=0)
	f = Intrinsic::Create("abs");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Abs(x)));
	});

	// acos(x=0)
	f = Intrinsic::Create("acos");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Acos(x)));
	});

	// asin(x=0)
	f = Intrinsic::Create("asin");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Asin(x)));
	});

	// atan(y=0, x=1)
	f = Intrinsic::Create("atan");
	f.AddParam("y", Value::zero);
	f.AddParam("x", Value::one);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value vy = ctx.GetArg(0);
		Value vx = ctx.GetArg(1);
		double y, x;
		Value e = RequireNumber(vy, &y);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(vx, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		if (x == 1.0) return IntrinsicResult(Value(Math::Atan(y)));
		return IntrinsicResult(Value(Math::Atan2(y, x)));
	});

	// ceil(x=0)
	f = Intrinsic::Create("ceil");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Ceiling(x)));
	});

	// cos(radians=0)
	f = Intrinsic::Create("cos");
	f.AddParam("radians", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Cos(x)));
	});

	// floor(x=0)
	f = Intrinsic::Create("floor");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Floor(x)));
	});

	// log(x=0, base=10)
	f = Intrinsic::Create("log");
	f.AddParam("x", Value::zero);
	f.AddParam("base", Value(10));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value vx = ctx.GetArg(0);
		Value vb = ctx.GetArg(1);
		double x, b;
		Value e = RequireNumber(vx, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(vb, &b);
		if (!e.IsNull()) return IntrinsicResult(e);
		double result;
		if (Math::Abs(b - 2.718282) < 0.000001) result = Math::Log(x);
		else result = Math::Log(x) / Math::Log(b);
		return IntrinsicResult(Value(result));
	});

	// pi
	f = Intrinsic::Create("pi");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(Value(Math::PI));
	});

	// round(x=0, decimalPlaces=0)
	f = Intrinsic::Create("round");
	f.AddParam("x", Value::zero);
	f.AddParam("decimalPlaces", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value vx = ctx.GetArg(0);
		Value vd = ctx.GetArg(1);
		double num, decimals;
		Value e = RequireNumber(vx, &num);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(vd, &decimals);
		if (!e.IsNull()) return IntrinsicResult(e);
		int decimalPlaces = (int)decimals;
		if (decimalPlaces >= 0) {
			if (decimalPlaces > 15) decimalPlaces = 15;
			num = Math::Round(num, decimalPlaces);
		} else {
			double pow10 = Math::Pow(10, -decimalPlaces);
			num /= pow10;
			num = Math::Round(num);
			num *= pow10;
		}
		return IntrinsicResult(Value(num));
	});

	// rnd(seed)
	f = Intrinsic::Create("rnd");
	f.set_AffectsState(Boolean(true));
	f.AddParam("seed");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		// If a seed is supplied, reseed the generator before drawing.  null
		// means "no seed"; a number (or numeric string) reseeds; any other
		// type is a parameter error.
		if (!v.IsNull()) {
			double seed;
			Value e = RequireNumber(v, &seed);
			if (!e.IsNull()) return IntrinsicResult(e);
			PRNG::Seed((UInt64)(Int64)seed);
		}
		return IntrinsicResult(Value(PRNG::Next()));
	});

	// sign(x=0)
	f = Intrinsic::Create("sign");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Sign(x)));
	});

	// sin(radians=0)
	f = Intrinsic::Create("sin");
	f.AddParam("radians", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Sin(x)));
	});

	// sqrt(x=0)
	f = Intrinsic::Create("sqrt");
	f.AddParam("x", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Sqrt(x)));
	});

	// tan(radians=0)
	f = Intrinsic::Create("tan");
	f.AddParam("radians", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		double x;
		Value e = RequireNumber(v, &x);
		if (!e.IsNull()) return IntrinsicResult(e);
		return IntrinsicResult(Value(Math::Tan(x)));
	});
	// push(self, value)
	f = Intrinsic::Create("push");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.AddParam("value", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value value = ctx.GetArg(1);
		if (self.IsList()) {
			self.Push(value);
			return IntrinsicResult(self);
		} else if (self.IsMap()) {
			self.MapSet(value, Value::one);
			return IntrinsicResult(self);
		}
		return IntrinsicResult(ErrorTypes::TypeError("list or map", self));
	});

	// pop(self)
	f = Intrinsic::Create("pop");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value result = Value::Null;
		if (self.IsList()) {
			result = self.Pop();
		} else if (self.IsMap()) {
			if (self.MapCount() == 0) return IntrinsicResult(Value::Null);
			MapIterator iter = self.Iterator();
			if (map_iterator_next(&iter, &result, nullptr)) {
				// remove key that was found
				self.MapRemove(result);
				ctx.vm.NoteKeyRemoved(result);
			}
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list or map", self));
		}
		return IntrinsicResult(result);
	});

	// pull(self)
	f = Intrinsic::Create("pull");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value result = Value::Null;
		if (self.IsList()) {
			result = self.Pull();
		} else if (self.IsMap()) {
			if (self.MapCount() == 0) return IntrinsicResult(Value::Null);
			MapIterator iter = self.Iterator();
			if (map_iterator_next(&iter, &result, nullptr)) {
				// remove key that was found
				self.MapRemove(result);
				ctx.vm.NoteKeyRemoved(result);
			}
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list or map", self));
		}
		return IntrinsicResult(result);
	});

	// insert(self, index, value)
	f = Intrinsic::Create("insert");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.AddParam("index");
	f.AddParam("value", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		int index = (int)ctx.GetArg(1).NumericVal();
		Value value = ctx.GetArg(2);
		// Valid indexes run from -(count+1) to count, inclusive.
		if (self.IsList()) {
			int count = self.ListCount();
			if (index < -count - 1 || index > count) {
				ctx.vm.RaiseRuntimeError("Index Error: list index {0} out of range", Value(index));
				return IntrinsicResult::Null;
			}
			self.ListInsert(index, value);
			return IntrinsicResult(self);
		} else if (self.IsString()) {
			if (value.IsError()) return IntrinsicResult(value);
			int len = self.Length();
			if (index < -len - 1 || index > len) {
				ctx.vm.RaiseRuntimeError("Index Error: string index {0} out of range", Value(index));
				return IntrinsicResult::Null;
			}
			return IntrinsicResult(self.StringInsert(index, value, ctx.vm));
		}
		return IntrinsicResult(ErrorTypes::TypeError("list or string", self));
	});

	// indexOf(self, value, after=null)
	f = Intrinsic::Create("indexOf");
	f.AddParam("self");
	f.AddParam("value", Value::Null, Boolean(true));
	f.AddParam("after");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value value = ctx.GetArg(1);
		Value after = ctx.GetArg(2);
		Value result = Value::Null;
		Boolean found = Boolean(false);
		Value iterKey, iterVal;
		if (self.IsList()) {
			int afterIdx = -1;
			if (!after.IsNull()) {
				afterIdx = (int)after.NumericVal();
				if (afterIdx < -1) afterIdx += self.ListCount();
			}
			int idx = self.ListIndexOf(value, afterIdx);
			if (idx >= 0) { result = Value(idx); found = Boolean(true); }
		} else if (self.IsString()) {
			if (!value.IsString()) return IntrinsicResult(value.IsError() ? value : Value::Null);
			int afterIdx = -1;
			if (!after.IsNull()) {
				afterIdx = (int)after.NumericVal();
				if (afterIdx < -1) afterIdx += self.Length();
			}
			int idx = self.StringIndexOf(value, afterIdx + 1);
			if (idx >= 0) { result = Value(idx); found = Boolean(true); }
		} else if (self.IsMap()) {
			// Find key where value matches
			bool pastAfter = after.IsNull();
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, &iterKey, &iterVal)) {
				if (!pastAfter) {
					if (iterKey == after) {
						pastAfter = Boolean(true);
					}
					continue;
				}
				if (iterVal == value) {
					result = iterKey;
					found = Boolean(true);
					break;
				}
			}
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list, string, or map", self));
		}
		// Searching for an error that is not there answers with the error
		// itself, so that it cannot silently vanish.
		if (!found && value.IsError()) return IntrinsicResult(value);
		return IntrinsicResult(result);
	});

	// sort(self, byKey=null, ascending=1)
	f = Intrinsic::Create("sort");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.AddParam("byKey");
	f.AddParam("ascending", Value::one);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value byKey = ctx.GetArg(1);
		bool ascending = ctx.GetArg(2).BoolValue();
		if (!self.IsList()) return IntrinsicResult(ErrorTypes::TypeError("list", self));
		if (self.ListCount() < 2) return IntrinsicResult(self);
		if (byKey.IsNull()) {
			self.Sort(ascending);
		} else {
			self.SortByKey(byKey, ascending);
		}
		return IntrinsicResult(self);
	});

	// shuffle(self)
	f = Intrinsic::Create("shuffle");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value temp;
		Value iterKey, iterVal;
		if (self.IsList()) {
			if (self.IsFrozen()) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen list"); return IntrinsicResult(Value::Null); }
			// Work on the list's items directly, rather than through
			// ListGet/ListSet, which look up and copy the list on every call.
			int listIdx = self.ItemIndex();
			GCList list = GCManager::Lists.Get(listIdx);
			if (list.Computed) {
				list.Materialize();
				GCManager::Lists.Set(listIdx, list);  // write back materialization
			}
			List<Value> items = list.Items;
			int count = list.Count();
			for (int i = count - 1; i > 0; i--) {
				int j = (int)(PRNG::Next() * (i + 1));
				temp = items[i];
				items[i] = items[j];
				items[j] = temp;
			}
		} else if (self.IsMap()) {
			if (self.IsFrozen()) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen map"); return IntrinsicResult(Value::Null); }
			// Collect keys and values
			int count = self.MapCount();
			List<Value> keys =  List<Value>::New(count);
			List<Value> vals =  List<Value>::New(count);
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, &iterKey, &iterVal)) {
				vals.Add(iterKey);
				vals.Add(iterVal);
			}
			// Fisher-Yates shuffle on values
			for (int i = count - 1; i > 0; i--) {
				int j = (int)(PRNG::Next() * (i + 1));
				temp = vals[i];
				vals[i] = vals[j];
				vals[j] = temp;
			}
			for (int i = 0; i < count; i++) {
				self.MapSet(keys[i], vals[i]);
			}
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list or map", self));
		}
		return IntrinsicResult(Value::Null);
	});

	// join(self, delimiter=" ")
	f = Intrinsic::Create("join");
	f.AddParam("self");
	f.AddParam("delimiter", Value::make_string(" "));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		if (!self.IsList()) return IntrinsicResult(ErrorTypes::TypeError("list", self));
		return IntrinsicResult(self.ListJoin(ctx.GetArg(1)));
	});

	// split(self, delimiter=" ", maxCount=-1)
	f = Intrinsic::Create("split");
	f.AddParam("self");
	f.AddParam("delimiter", Value::make_string(" "));
	f.AddParam("maxCount", Value(-1));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		if (!self.IsString()) return IntrinsicResult(ErrorTypes::TypeError("string", self));
		Value delim = ctx.GetArg(1);
		int maxCount = (int)ctx.GetArg(2).NumericVal();
		return IntrinsicResult(self.SplitMax(delim, maxCount));
	});

	// replace(self, oldval, newval, maxCount=null)
	f = Intrinsic::Create("replace");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self");
	f.AddParam("oldval", Value::Null, Boolean(true));
	f.AddParam("newval", Value::Null, Boolean(true));
	f.AddParam("maxCount");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value oldVal = ctx.GetArg(1);
		Value newVal = ctx.GetArg(2);
		Value maxCountVal = ctx.GetArg(3);
		Value iterKey, iterVal;
		int maxCount = maxCountVal.IsNull() ? -1 : (int)maxCountVal.NumericVal();
		if (self.IsList()) {
			// Read the list's items directly, rather than through ListGet/
			// ListSet, which look up and copy the list on every call.  A
			// computed list is materialized only once something matches.
			int listIdx = self.ItemIndex();
			GCList list = GCManager::Lists.Get(listIdx);
			int count = list.Count();
			int found = 0;
			for (int i = 0; i < count; i++) {
				Value item = list.Computed ? list.Get(i) : list.Items[i];
				if (item == oldVal) {
					if (list.Frozen) { ctx.vm.RaiseRuntimeError("Attempt to modify a frozen list"); return IntrinsicResult(Value::Null); }
					if (list.Computed) {
						list.Materialize();
						GCManager::Lists.Set(listIdx, list);  // write back materialization
					}
					list.Items[i] = newVal;
					found++;
					if (maxCount > 0 && found >= maxCount) break;
				}
			}
			if (found == 0 && oldVal.IsError()) return ctx.vm.RaiseUncaughtError(oldVal);
			return IntrinsicResult(self);
		} else if (self.IsMap()) {
			// Collect keys whose values match
			List<Value> keysToChange =  List<Value>::New();
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, &iterKey, &iterVal)) {
				if (iterVal == oldVal) {
					keysToChange.Add(iterKey);
					if (maxCount > 0 && keysToChange.Count() >= maxCount) break;
				}
			}
			if (keysToChange.Count() == 0 && oldVal.IsError()) return ctx.vm.RaiseUncaughtError(oldVal);
			for (int i = 0; i < keysToChange.Count(); i++) {
				self.MapSet(keysToChange[i], newVal);
			}
			return IntrinsicResult(self);
		} else if (self.IsString()) {
			// A string can hold no error, so one given here comes straight back.
			if (oldVal.IsError()) return IntrinsicResult(oldVal);
			if (newVal.IsError()) return IntrinsicResult(newVal);
			oldVal = ArgAsString(oldVal, ctx);
			if (oldVal.Length() == 0) {
				return IntrinsicResult(ErrorTypes::RuntimeError("replace: oldval argument is empty"));
			}
			return IntrinsicResult(self.ReplaceMax(oldVal, ArgAsString(newVal, ctx), maxCount));
		}
		return IntrinsicResult(ErrorTypes::TypeError("list, map, or string", self));
	});

	// sum(self)
	f = Intrinsic::Create("sum");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value iterVal;
		double total = 0;
		if (self.IsList()) {
			// Fetch the list once, rather than per element via ListGet (which
			// looks it up in GCManager.Lists and copies it on every call).
			GCList list = GCManager::Lists.Get(self.ItemIndex());
			int count = list.Count();
			if (list.Computed) {
				for (int i = 0; i < count; i++) {
					Value item = list.Get(i);
					if (item.IsError()) return IntrinsicResult(item);
					total += item.NumericVal();
				}
			} else {
				List<Value> items = list.Items;
				for (int i = 0; i < count; i++) {
					Value item = items[i];
					if (item.IsError()) return IntrinsicResult(item);
					total += item.NumericVal();
				}
			}
		} else if (self.IsMap()) {
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, nullptr, &iterVal)) {
				if (iterVal.IsError()) return IntrinsicResult(iterVal);
				total += iterVal.NumericVal();
			}
		} else {
			return IntrinsicResult(Value::zero);
		}
		if (total == (int)total && total >= Int32MinValue && total <= Int32MaxValue) {
			return IntrinsicResult(Value((int)total));
		}
		return IntrinsicResult(Value(total));
	});

	// slice(seq, from=0, to=null)
	f = Intrinsic::Create("slice");
	f.AddParam("seq");
	f.AddParam("from", Value::zero);
	f.AddParam("to");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value seq = ctx.GetArg(0);
		int fromIdx = (int)ctx.GetArg(1).NumericVal();
		if (seq.IsList()) {
			int count = seq.ListCount();
			int toIdx = ctx.GetArg(2).IsNull() ? count : (int)ctx.GetArg(2).NumericVal();
			return IntrinsicResult(seq.ListSlice(fromIdx, toIdx));
		} else if (seq.IsString()) {
			int slen = seq.Length();
			int toIdx = ctx.GetArg(2).IsNull() ? slen : (int)ctx.GetArg(2).NumericVal();
			return IntrinsicResult(seq.StringSlice(fromIdx, toIdx));
		}
		return IntrinsicResult(ErrorTypes::TypeError("list or string", seq));
	});

	// indexes(self)
	f = Intrinsic::Create("indexes");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value result = Value::Null;
		Value iterKey;
		if (self.IsList()) {
			int count = self.ListCount();
			result = Value::make_list(count);
			for (int i = 0; i < count; i++) {
				result.Push(Value(i));
			}
			return IntrinsicResult(result);
		} else if (self.IsString()) {
			int slen = self.Length();
			result = Value::make_list(slen);
			for (int i = 0; i < slen; i++) {
				result.Push(Value(i));
			}
			return IntrinsicResult(result);
		} else if (self.IsMap()) {
			result = Value::make_list(self.MapCount());
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, &iterKey, nullptr)) {
				result.Push(iterKey);
			}
		} else {
			return IntrinsicResult(ErrorTypes::TypeError("list, string, or map", self));
		}
		return IntrinsicResult(result);
	});

	// hasIndex(self, index)
	f = Intrinsic::Create("hasIndex");
	f.AddParam("self");
	f.AddParam("index", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value index = ctx.GetArg(1);
		if (self.IsList()) {
			if (!index.IsNumber()) return IntrinsicResult(index.IsError() ? index : Value::zero);
			int i = (int)index.NumericVal();
			int count = self.ListCount();
			return IntrinsicResult(Value::Truth(i >= -count && i < count));
		} else if (self.IsString()) {
			if (!index.IsNumber()) return IntrinsicResult(index.IsError() ? index : Value::zero);
			int i = (int)index.NumericVal();
			int slen = self.Length();
			return IntrinsicResult(Value::Truth(i >= -slen && i < slen));
		} else if (self.IsMap()) {
			if (self.HasKey(index)) return IntrinsicResult(Value::one);
			return IntrinsicResult(index.IsError() ? index : Value::zero);
		}
		return IntrinsicResult(ErrorTypes::TypeError("list, string, or map", self));
	});

	// values(self)
	f = Intrinsic::Create("values");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value result = self;
		Value iterVal;
		if (self.IsMap()) {
			result = Value::make_list(self.MapCount());
			MapIterator iter = self.Iterator();
			while (map_iterator_next(&iter, nullptr, &iterVal)) {
				result.Push(iterVal);
			}
		} else if (self.IsString()) {
			int slen = self.Length();
			result = Value::make_list(slen);
			for (int i = 0; i < slen; i++) {
				result.Push(self.Substring(i, 1));
			}
		} else if (!self.IsList()) {
			// A list returns itself (its values are its elements); any other
			// non-container type is an error.
			return IntrinsicResult(ErrorTypes::TypeError("list, string, or map", self));
		}
		return IntrinsicResult(result);
	});

	// range(from=0, to=0, step=null)
	f = Intrinsic::Create("range");
	f.AddParam("from", Value::zero);
	f.AddParam("to", Value::zero);
	f.AddParam("step");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value vFrom = ctx.GetArg(0);
		Value vTo = ctx.GetArg(1);
		Value vStep = ctx.GetArg(2);
		double fromVal, toVal;
		Value e = RequireNumber(vFrom, &fromVal);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(vTo, &toVal);
		if (!e.IsNull()) return IntrinsicResult(e);
		double step;
		if (vStep.IsNull()) {
			step = (toVal >= fromVal) ? 1 : -1;
		} else {
			e = RequireNumber(vStep, &step);
			if (!e.IsNull()) return IntrinsicResult(e);
		}
		if (step == 0) {
			return IntrinsicResult(ErrorTypes::RuntimeError("range() step may not be zero"));
		}
		// Note: floor (not truncation toward zero) is required here, so that
		// a partial step in the wrong direction yields no elements at all.
		double rawCount = Math::Floor((toVal - fromVal) / step) + 1.0;
		if (StringUtils::IsNaN(rawCount) || rawCount > Value::MAX_COLLECTION_SIZE) {
			return IntrinsicResult(ErrorTypes::RuntimeError(
				"range() result too large (exceeds maximum list size)"));
		}
		int count = (rawCount < 0) ? 0 : (int)rawCount;
		// Build a computed list: element i is fromVal + step*i.  This is O(1)
		// to construct and materializes lazily only if the list is mutated.
		Value result = GCManager::NewComputedList(Value(fromVal), Value(step), count);
		return IntrinsicResult(result);
	});

	// list
	//    Returns a map that represents the list datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable refers to a list.  You can also
	//    assign new methods here to make them available on all lists.
	f = Intrinsic::Create("list");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.ListType());
	});

	// string
	//    Returns a map that represents the string datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable refers to a string.  You can also
	//    assign new methods here to make them available on all strings.
	f = Intrinsic::Create("string");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.StringType());
	});

	// map
	//    Returns a map that represents the map datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable refers to a map.  You can also
	//    assign new methods here to make them available on all maps.
	f = Intrinsic::Create("map");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.MapType());
	});

	// number
	//    Returns a map that represents the number datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable contains a number.
	f = Intrinsic::Create("number");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.NumberType());
	});

	// funcRef
	//    Returns a map that represents the funcRef datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable refers to a function.
	//    (Remember to use @ to avoid invoking the function!)
	f = Intrinsic::Create("funcRef");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.FunctionType());
	});

	// error
	//    Returns a map that represents the error datatype in
	//    MiniScript's core type system.  This can be used with `isa`
	//    to check whether a variable refers to an error.
	f = Intrinsic::Create("error");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.ErrorType());
	});

	// time
	//    Returns the number of seconds (double) elapsed since the VM
	//    started running (i.e., since VM.Reset was called).
	f = Intrinsic::Create("time");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(Value(ctx.vm.ElapsedTime()));
	});

	// wait(seconds=1)
	//    Pause execution of this script for some amount of time.
	// seconds (default 1.0): how many seconds to wait
	// See also: time, yield
	f = Intrinsic::Create("wait");
	f.set_AffectsState(Boolean(true));
	f.AddParam("seconds", Value::one);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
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
			GCManager::MaybeCollect(Boolean(true));
			return IntrinsicResult(Value(now + interval), Boolean(false));
		} else {
			// Continuation: check if we've waited long enough
			if (now > partialResult.result.NumericVal()) return IntrinsicResult::Null;
			return partialResult;
		}
	});

	// yield
	//    Pause execution of the script until the next "tick" of the
	//    host app.  In Mini Micro, for example, this waits until the
	//    next 60Hz frame.  If you're doing something in a tight loop,
	//    calling yield is polite to the host app or other scripts.
	f = Intrinsic::Create("yield");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		ctx.vm.yielding = Boolean(true);
		// Control is going back to the host anyway; take the opportunity.
		GCManager::MaybeCollect(Boolean(true));
		return IntrinsicResult::Null;
	});

	// stackTrace
	//    Return the current call stack as a list of strings, innermost
	//    (most recent) call first.  Each string has the form
	//    "{file} line {lineNum}", e.g. "listUtil.ms line 42".
	//    The file name is "(current program)" for source loaded without
	//    a file name.
	f = Intrinsic::Create("stackTrace");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.BuildStackTrace());
	});

	// _in
	//    Return the REPL input history list.  Each entry is a string
	//    containing one complete (possibly multi-line) REPL interaction.
	//    Only meaningful when running in REPL mode; otherwise returns null.
	f = Intrinsic::Create("_in");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(replInList);
	});

	// _out
	//    Return the REPL output history list.  Each entry corresponds to
	//    the implicit (expression-result) output of the matching _in entry,
	//    or null if that interaction produced no implicit output.
	//    Only meaningful when running in REPL mode; otherwise returns null.
	f = Intrinsic::Create("_out");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(replOutList);
	});

	// Note: `_` is no longer an intrinsic.  Instead, the REPL loop assigns
	// the global variable `_` to the most recent implicit result (see
	// App.cs / Interpreter.SetGlobalValue).  In non-REPL contexts `_` is
	// simply undefined unless the user assigns to it.

	// reset
	//    Clear all user-defined globals and reset the REPL history lists.
	//    Takes effect immediately: any code following reset in the same
	//    statement sees the cleared state.
	f = Intrinsic::Create("reset");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		replInList = Value::make_list(0);
		replOutList = Value::make_list(0);
		Interpreter interp = ctx.vm.GetInterpreter();
		if (!IsNull(interp)) interp.ClearGlobals();
		GCManager::FullCollectGarbage();
		return IntrinsicResult::Null;
	});

	// bitAnd(i=0, j=0)
	f = Intrinsic::Create("bitAnd");
	f.AddParam("i", Value::zero);
	f.AddParam("j", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value ai = ctx.GetArg(0);
		Value aj = ctx.GetArg(1);
		Double vi, vj;
		Value e = RequireNumber(ai, &vi);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(aj, &vj);
		if (!e.IsNull()) return IntrinsicResult(e);
		UInt64 ui = (UInt64)Math::Abs(vi);
		UInt64 uj = (UInt64)Math::Abs(vj);
		Int32 si = vi < 0 ? 1 : 0;
		Int32 sj = vj < 0 ? 1 : 0;
		Int32 sign = si & sj;
		Double result = (Double)(ui & uj);
		return IntrinsicResult(Value(sign != 0 ? -result : result));
	});

	// bitOr(i=0, j=0)
	f = Intrinsic::Create("bitOr");
	f.AddParam("i", Value::zero);
	f.AddParam("j", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value ai = ctx.GetArg(0);
		Value aj = ctx.GetArg(1);
		Double vi, vj;
		Value e = RequireNumber(ai, &vi);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(aj, &vj);
		if (!e.IsNull()) return IntrinsicResult(e);
		UInt64 ui = (UInt64)Math::Abs(vi);
		UInt64 uj = (UInt64)Math::Abs(vj);
		Int32 si = vi < 0 ? 1 : 0;
		Int32 sj = vj < 0 ? 1 : 0;
		Int32 sign = si | sj;
		Double result = (Double)(ui | uj);
		return IntrinsicResult(Value(sign != 0 ? -result : result));
	});

	// bitXor(i=0, j=0)
	f = Intrinsic::Create("bitXor");
	f.AddParam("i", Value::zero);
	f.AddParam("j", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value ai = ctx.GetArg(0);
		Value aj = ctx.GetArg(1);
		Double vi, vj;
		Value e = RequireNumber(ai, &vi);
		if (!e.IsNull()) return IntrinsicResult(e);
		e = RequireNumber(aj, &vj);
		if (!e.IsNull()) return IntrinsicResult(e);
		UInt64 ui = (UInt64)Math::Abs(vi);
		UInt64 uj = (UInt64)Math::Abs(vj);
		Int32 si = vi < 0 ? 1 : 0;
		Int32 sj = vj < 0 ? 1 : 0;
		Int32 sign = si ^ sj;
		Double result = (Double)(ui ^ uj);
		return IntrinsicResult(Value(sign != 0 ? -result : result));
	});

	// hash(obj)
	f = Intrinsic::Create("hash");
	f.AddParam("obj", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value v = ctx.GetArg(0);
		// Report the hash as unsigned, as C++ does (rather than as a negative number
		// whenever the top bit is set).  The hash itself is arbitrary: consistent
		// within a run, but not guaranteed across runs, versions, or platforms.
		return IntrinsicResult(Value((UInt32)v.Hash()));
	});

	// refEquals(a, b)
	f = Intrinsic::Create("refEquals");
	f.AddParam("a", Value::Null, Boolean(true));
	f.AddParam("b", Value::Null, Boolean(true));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value a = ctx.GetArg(0);
		Value b = ctx.GetArg(1);
		return IntrinsicResult(Value::Truth(a.RefEquals(b)));
	});

	// version
	f = Intrinsic::Create("version");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (_versionMap.IsNull()) {
			_versionMap = Value::make_map(6);
			_versionMap.MapSet("miniscript", "2.0.0");
			_versionMap.MapSet("buildDate", BuildDate());
			_versionMap.MapSet("platform", PlatformName());
			_versionMap.MapSet("host", hostVersion);
			_versionMap.MapSet("hostName", hostName);
			_versionMap.MapSet("hostInfo", hostInfo);
			_versionMap.Freeze();
		}
		return IntrinsicResult(_versionMap);
	});

	// gc.collect(full=false)  — underlying implementation for gc.collect
	_gcCollectIntr = Intrinsic::Create("");
	f = _gcCollectIntr;
	f.set_AffectsState(Boolean(true));
	f.AddParam("full", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value vFull = ctx.GetArg(0);
		if (vFull.BoolValue()) {
			GCManager::FullCollectGarbage();
		} else {
			GCManager::CollectGarbage();
		}
		return IntrinsicResult::Null;
	});

	// gc.stats  — underlying implementation for gc.stats
	_gcStatsIntr = Intrinsic::Create("");
	f = _gcStatsIntr;
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value result = Value::make_map(8);
		int bigStrings     = GCManager::BigStrings.LiveCount();
		int internedStrings = GCManager::InternedStrings.LiveCount();
		int lists          = GCManager::Lists.LiveCount();
		int maps           = GCManager::Maps.LiveCount();
		int errors         = GCManager::Errors.LiveCount();
		int functions      = GCManager::Functions.LiveCount();
		int handles        = GCManager::Handles.LiveCount();
		int total = bigStrings + internedStrings + lists + maps + errors + functions + handles;
		result.MapSet("bigStrings",      Value(bigStrings));
		result.MapSet("internedStrings", Value(internedStrings));
		result.MapSet("lists",           Value(lists));
		result.MapSet("maps",            Value(maps));
		result.MapSet("errors",          Value(errors));
		result.MapSet("functions",       Value(functions));
		result.MapSet("handles",         Value(handles));
		result.MapSet("total",           Value(total));
		result.Freeze();
		return IntrinsicResult(result);
	});

	// gc — returns a map with GC utility functions: collect and stats.
	f = Intrinsic::Create("gc");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GCMap());
	});

	// intrinsics — returns a map of all the named intrinsic functions this VM has.
	f = Intrinsic::Create("intrinsics");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ctx.vm.IntrinsicsMap());
	});

}
Value CoreIntrinsics::GCMap() {
	if (_gcMap.IsNull()) {
		_gcMap = Value::make_map(2);
		if (!IsNull(_gcCollectIntr)) _gcMap.MapSet("collect", _gcCollectIntr.GetFunc());
		if (!IsNull(_gcStatsIntr)) _gcMap.MapSet("stats", _gcStatsIntr.GetFunc());
		_gcMap.Freeze();
	}
	return _gcMap;
}
Value CoreIntrinsics::_gcMap = Value::Null;
Intrinsic CoreIntrinsics::_gcCollectIntr = nullptr;
Intrinsic CoreIntrinsics::_gcStatsIntr = nullptr;
Value CoreIntrinsics::_versionMap = Value::Null;
List<VoidCallback> CoreIntrinsics::_invalidateCallbacks = nullptr;
void CoreIntrinsics::RegisterInvalidateCallback(VoidCallback callback) {
	if (IsNull(_invalidateCallbacks)) _invalidateCallbacks =  List<VoidCallback>::New();
	_invalidateCallbacks.Add(callback);
}
void CoreIntrinsics::InvalidateTypeMaps() {
	_listType = Value::Null;
	_stringType = Value::Null;
	_mapType = Value::Null;
	_numberType = Value::Null;
	_functionType = Value::Null;
	_errorType = Value::Null;
	_gcMap = Value::Null;
	_versionMap = Value::Null;
	Intrinsic::ClearShortNames();
	if (!IsNull(_invalidateCallbacks)) {
		for (Int32 i = 0; i < _invalidateCallbacks.Count(); i++) _invalidateCallbacks[i]();
	}
}

} // end of namespace MiniScript
