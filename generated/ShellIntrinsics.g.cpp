// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: ShellIntrinsics.cs

#include "ShellIntrinsics.g.h"
#include "Intrinsic.g.h"
#include "IntrinsicAPI.g.h"
#include "VM.g.h"
#include "Interpreter.g.h"
#include "Parser.g.h"
#include "CodeGenerator.g.h"
#include "CodeEmitter.g.h"
#include "AST.g.h"
#include "FuncDef.g.h"
#include "value_list.h"
#include "value_map.h"
#include "value_string.h"
#include "StringUtils.g.h"
#include "CS_value_util.h"
#include "CoreIntrinsics.g.h"
#include "PerProgram.g.h"
#include "DateTimeUtils.g.h"
#include "keyboard.h"
#include "IOHelper.g.h"
#include "CompiledScripts.g.h"
#include "unicodeUtil.h"
#include <cstdlib>
#include <cstring>
#include <cstdio>
#ifdef _WIN32
    #include <windows.h>
    #include <direct.h>
    #include <io.h>
    #include <sys/stat.h>
    #ifndef getcwd
        #define getcwd _getcwd
    #endif
    #ifndef chdir
        #define chdir _chdir
    #endif
    #define PATHSEP "\\"
    #define GETC(f) getc(f)
#else
    #include <sys/wait.h>
    #include <signal.h>
    #include <fcntl.h>
    #include <unistd.h>
    #include <dirent.h>
    #include <libgen.h>
    #include <sys/stat.h>
    #include <stdlib.h>
    #if defined(__APPLE__) || defined(__FreeBSD__)
        #include <copyfile.h>   // for fcopyfile() in FsCopy
    #endif
    // (Other platforms copy via system("cp -p ...") and need no extra header.
    //  sys/sendfile.h was included here previously but sendfile() is never
    //  called, and that header is absent on Emscripten/macOS.)
    #define PATHSEP "/"
    // Each FILE* is used by only one thread, so skip the per-character locking.
    #define GETC(f) getc_unlocked(f)
extern "C" {
	extern char **environ;
}
#endif
#include <cerrno>
#include <ctime>

namespace MiniScript {

List<String> ShellIntrinsics::_shellArgStrings = nullptr;
Value ShellIntrinsics::_shellArgs = Value::Null;
PerProgram ShellIntrinsics::_env = nullptr;
const String ShellIntrinsics::kDefaultImportPath = "$MS_SCRIPT_DIR:$MS_SCRIPT_DIR/lib:$MS_EXE_DIR/lib";
List<ExecJob> ShellIntrinsics::_execJobs = nullptr;
PerProgram ShellIntrinsics::_fileModule = nullptr;
PerProgram ShellIntrinsics::_fileHandleClass = nullptr;
PerProgram ShellIntrinsics::_rawDataClass = nullptr;
Int32 ShellIntrinsics::_rdStart = -1, _fhStart = -1, _fmStart = -1;
List<String> ShellIntrinsics::_rdKeys = nullptr;
List<String> ShellIntrinsics::_fhKeys = nullptr;
List<String> ShellIntrinsics::_fmKeys = nullptr;
PerProgram ShellIntrinsics::_keyModule = nullptr;
Int32 ShellIntrinsics::_keyStart = -1;
List<String> ShellIntrinsics::_keyKeys = nullptr;
struct CppFileHandle {
	FILE* f;
	bool readable;		// false if opened in a write-only mode
	bool appending;		// true if every write goes to the end of the file
};
struct CppRawBuf    { uint8_t* bytes; int length; };
void ShellIntrinsics::SetShellArgs(List<String> args,Int32 startIdx) {
	_shellArgStrings =  List<String>::New();
	for (Int32 i = startIdx; i < args.Count(); i++) {
		_shellArgStrings.Add(args[i]);
	}
	_shellArgs = Value::Null;
}
Value ShellIntrinsics::GetShellArgs() {
	if (!_shellArgs.IsNull()) return _shellArgs;
	Int32 count = (IsNull(_shellArgStrings) ? 0 : _shellArgStrings.Count());
	_shellArgs = Value::make_list(count);
	for (Int32 i = 0; i < count; i++) {
		_shellArgs.Push(Value::make_string(_shellArgStrings[i]));
	}
	_shellArgs.Freeze();
	return _shellArgs;
}
Value ShellIntrinsics::GetEnvMap() {
	return _env.Get();
}
Value ShellIntrinsics::BuildEnvMap() {
	Value envMap = Value::make_map(64);
	for (char **current = environ; *current; current++) {
		char* eqPos = strchr(*current, '=');
		if (!eqPos) continue;
		String varName(*current, (size_t)(eqPos - *current));
		String valueStr(eqPos + 1);
		envMap.MapSet(Value::make_string(varName), Value::make_string(valueStr));
	}
	// Seed the default import search path, unless the user already set
	// MS_IMPORT_PATH in the environment.  Seeding it into the map (rather
	// than defaulting at import time) lets scripts read and extend it, e.g.
	// env.MS_IMPORT_PATH = env.MS_IMPORT_PATH + ":" + myDir.
	Value importPathKey = Value::make_string("MS_IMPORT_PATH");
	Value existing;
	if (!envMap.TryGet(importPathKey, &existing) || existing.IsNull()) {
		envMap.MapSet(importPathKey, Value::make_string(kDefaultImportPath));
	}
	return envMap;
}
void ShellIntrinsics::MarkRoots(object userData) {
	GCManager::Mark(_shellArgs);
}
void ShellIntrinsics::InvalidateCaches() {
	_shellArgs = Value::Null;
}
void ShellIntrinsics::SyncEnvMap(Value envMap) {
	MapIterator iter = envMap.Iterator();
	Value iterKey, iterVal;
	while (map_iterator_next(&iter, &iterKey, &iterVal)) {
		String key = iterKey.AsCString();
		String val = iterVal.AsCString();
		#ifdef _WIN32
			_putenv_s(key.c_str(), val.c_str());
		#else
			setenv(key.c_str(), val.c_str(), 1);
		#endif
	}
}
Int32 ShellIntrinsics::StoreExecJob(ExecJob job) {
	if (IsNull(_execJobs)) _execJobs =  List<ExecJob>::New();
	for (Int32 i = 0; i < _execJobs.Count(); i++) {
		if (!_execJobs[i].InUse) {
			_execJobs[i] = job;
			return i;
		}
	}
	_execJobs.Add(job);
	return _execJobs.Count() - 1;
}
Value ShellIntrinsics::BeginExec(String cmd,Double endTime) {
	ExecJob job;
	job.InUse = Boolean(true);
	job.EndTime = endTime;
	job.Output = "";
	job.Errors = "";
	// If the `key` module has the terminal in raw mode, drop to cooked first
	// so the child process (which inherits this terminal on stdin) gets
	// normal echo and line editing. Left cooked afterward; the next key
	// operation re-enters raw mode.
	Keyboard::EnterCookedMode();
	#ifdef _WIN32
		// Create a pipe each for the child's stdout and stderr.  Only the write
		// ends are inherited by the child.
		SECURITY_ATTRIBUTES sa;
		sa.nLength = sizeof(sa);
		sa.bInheritHandle = TRUE;
		sa.lpSecurityDescriptor = nullptr;
		HANDLE outRd = nullptr, outWr = nullptr, errRd = nullptr, errWr = nullptr;
		if (!CreatePipe(&outRd, &outWr, &sa, 0)) return Value::null;
		if (!CreatePipe(&errRd, &errWr, &sa, 0)) {
			CloseHandle(outRd); CloseHandle(outWr);
			return Value::null;
		}
		SetHandleInformation(outRd, HANDLE_FLAG_INHERIT, 0);
		SetHandleInformation(errRd, HANDLE_FLAG_INHERIT, 0);
		STARTUPINFOA si;
		ZeroMemory(&si, sizeof(si));
		si.cb = sizeof(si);
		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		si.hStdOutput = outWr;
		si.hStdError = errWr;
		si.dwFlags |= STARTF_USESTDHANDLES;
		PROCESS_INFORMATION pi;
		ZeroMemory(&pi, sizeof(pi));
		// CreateProcessA may modify the command line, so give it a writable copy.
		std::string cmdLine = std::string("cmd.exe /c ") + cmd.c_str();
		std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
		cmdBuf.push_back('\0');
		BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
			0, nullptr, nullptr, &si, &pi);
		// Close our copies of the write ends, so we see EOF when the child exits.
		CloseHandle(outWr);
		CloseHandle(errWr);
		if (!ok) {
			CloseHandle(outRd); CloseHandle(errRd);
			return Value::null;
		}
		CloseHandle(pi.hThread);
		job.ProcHandle = pi.hProcess;
		job.OutPipe = outRd;
		job.ErrPipe = errRd;
	#else
		// Create a pipe each for the child's stdout and stderr; element 0 is
		// the read end, element 1 the write end.  Mark all four close-on-exec,
		// so they don't leak into this or any later child process.
		int outPipe[2], errPipe[2];
		if (pipe(outPipe) != 0) return Value::null;
		if (pipe(errPipe) != 0) {
			close(outPipe[0]); close(outPipe[1]);
			return Value::null;
		}
		fcntl(outPipe[0], F_SETFD, FD_CLOEXEC);
		fcntl(outPipe[1], F_SETFD, FD_CLOEXEC);
		fcntl(errPipe[0], F_SETFD, FD_CLOEXEC);
		fcntl(errPipe[1], F_SETFD, FD_CLOEXEC);
		const char* cmdC = cmd.c_str();
		pid_t pid = fork();
		if (pid < 0) {
			close(outPipe[0]); close(outPipe[1]);
			close(errPipe[0]); close(errPipe[1]);
			return Value::null;
		}
		if (pid == 0) {
			// Child process: send stdout and stderr into our pipes (dup2 clears
			// close-on-exec on the new descriptors), then run the shell.
			dup2(outPipe[1], STDOUT_FILENO);
			dup2(errPipe[1], STDERR_FILENO);
			execl("/bin/sh", "sh", "-c", cmdC, (char*)nullptr);
			_exit(127);
		}
		// Parent process: close the write ends, so we see EOF when the child
		// exits, and make the read ends non-blocking for polling.
		close(outPipe[1]);
		close(errPipe[1]);
		fcntl(outPipe[0], F_SETFL, O_NONBLOCK);
		fcntl(errPipe[0], F_SETFL, O_NONBLOCK);
		job.Pid = pid;
		job.OutFd = outPipe[0];
		job.ErrFd = errPipe[0];
	#endif
	return Value(StoreExecJob(job));
}
IntrinsicResult ShellIntrinsics::FinishExec(Value handle,Double now) {
	Int32 idx = (Int32)handle.DoubleValue();
	String output = "";
	String errors = "";
	Int32 status = 0;
	Boolean timedOut = Boolean(false);
	ExecJob& job = _execJobs[idx];
	// Read whatever is available on a pipe, without blocking, and close it at EOF.
	// (Capped per call, so a command producing output nonstop can't stall the VM.)
	#ifdef _WIN32
		auto drain = [](void*& pipe, String& dest) {
			char buf[4096];
			std::string got;
			for (int i = 0; i < 256 && pipe; i++) {
				DWORD avail = 0, n = 0;
				if (!PeekNamedPipe((HANDLE)pipe, nullptr, 0, nullptr, &avail, nullptr)) {
					CloseHandle((HANDLE)pipe);	// broken pipe: the writer has closed
					pipe = nullptr;
					break;
				}
				if (avail == 0) break;
				DWORD toRead = avail < sizeof(buf) ? avail : (DWORD)sizeof(buf);
				if (!ReadFile((HANDLE)pipe, buf, toRead, &n, nullptr) || n == 0) {
					CloseHandle((HANDLE)pipe);
					pipe = nullptr;
					break;
				}
				got.append(buf, (size_t)n);
			}
			if (!got.empty()) dest += String(got.data(), got.size());
		};
		DWORD waitResult = WaitForSingleObject((HANDLE)job.ProcHandle, 0);
		drain(job.OutPipe, job.Output);
		drain(job.ErrPipe, job.Errors);
		if (waitResult == WAIT_TIMEOUT) {
			if (now < job.EndTime) return IntrinsicResult(handle, false);
			TerminateProcess((HANDLE)job.ProcHandle, 124);
			WaitForSingleObject((HANDLE)job.ProcHandle, INFINITE);
			timedOut = true;
		} else {
			DWORD code = 0;
			status = GetExitCodeProcess((HANDLE)job.ProcHandle, &code) ? (Int32)code : -1;
		}
		CloseHandle((HANDLE)job.ProcHandle);
		if (job.OutPipe) CloseHandle((HANDLE)job.OutPipe);
		if (job.ErrPipe) CloseHandle((HANDLE)job.ErrPipe);
	#else
		auto drain = [](int& fd, String& dest) {
			char buf[4096];
			std::string got;
			for (int i = 0; i < 256 && fd >= 0; i++) {
				ssize_t n = read(fd, buf, sizeof(buf));
				if (n > 0) got.append(buf, (size_t)n);
				else if (n < 0 && errno == EINTR) continue;
				else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
				else { close(fd); fd = -1; }	// EOF (or error)
			}
			if (!got.empty()) dest += String(got.data(), got.size());
		};
		// Check for exit before draining, so that once the child has exited,
		// this drain picks up the last of its output.
		int ws = 0;
		pid_t waitResult = waitpid(job.Pid, &ws, WNOHANG);
		drain(job.OutFd, job.Output);
		drain(job.ErrFd, job.Errors);
		if (waitResult == 0) {
			if (now < job.EndTime) return IntrinsicResult(handle, false);
			kill(job.Pid, SIGKILL);
			waitpid(job.Pid, &ws, 0);
			timedOut = true;
		} else {
			status = (waitResult > 0 && WIFEXITED(ws)) ? WEXITSTATUS(ws) : -1;
		}
		if (job.OutFd >= 0) close(job.OutFd);
		if (job.ErrFd >= 0) close(job.ErrFd);
	#endif
	output = job.Output;
	errors = job.Errors;
	job.Output = "";
	job.Errors = "";
	job.InUse = false;		// free the slot for reuse
	if (timedOut) {
		// As in MS1, report "Timed out" and the status used by `timeout`.  Unlike
		// MS1, keep whatever stdout and stderr were collected before the timeout,
		// appending "Timed out" on its own line (C++ only; C# reads the streams
		// to end in one go, so it has nothing to keep).
		if (errors.Length() > 0 && !errors.EndsWith("\n")) errors = errors + "\n";
		errors = errors + "Timed out";
		status = 124;
	}
	// Trim one trailing \n or \r\n from output and errors (matching MS1 behavior).
	if (output.EndsWith("\r\n")) output = output.Substring(0, output.Length() - 2);
	else if (output.EndsWith("\n")) output = output.Substring(0, output.Length() - 1);
	if (errors.EndsWith("\r\n")) errors = errors.Substring(0, errors.Length() - 2);
	else if (errors.EndsWith("\n")) errors = errors.Substring(0, errors.Length() - 1);
	Value result = Value::make_map(3);
	result.MapSet("output", output);
	result.MapSet("errors", errors);
	result.MapSet("status", Value(status));
	return IntrinsicResult(result, Boolean(true));
}
List<String> ShellIntrinsics::SplitOn(String s,String delim) {
	List<String> result =  List<String>::New();
	String remaining = s;
	while (remaining.Length() > 0) {
		Int32 pos = remaining.IndexOf(delim);
		if (pos < 0) {
			result.Add(remaining);
			remaining = "";
		} else {
			if (pos > 0) result.Add(remaining.Substring(0, pos));
			remaining = remaining.Substring(pos + delim.Length());
		}
	}
	return result;
}
List<String> ShellIntrinsics::SplitImportPath(String s) {
	List<String> result =  List<String>::New();
	Int32 entryStart = 0;
	Int32 i = 0;
	while (i <= s.Length()) {
		Boolean atEnd = (i == s.Length());
		Boolean isSep = Boolean(false);
		if (!atEnd) {
			Char c = s[i];
			if (c == ';') {
				isSep = Boolean(true);
			} else if (c == ':') {
				// A drive letter is a single letter at the start of the entry,
				// followed by ':' and then a path separator.
				Char d = s[entryStart];
				Boolean isLetter = (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z');
				Boolean driveLetter = (i == entryStart + 1) && isLetter
					&& (i + 1 < s.Length()) && (s[i + 1] == '/' || s[i + 1] == '\\');
				isSep = !driveLetter;
			}
		}
		if (atEnd || isSep) {
			if (i > entryStart) result.Add(s.Substring(entryStart, i - entryStart));
			entryStart = i + 1;
		}
		i = i + 1;
	}
	return result;
}
String ShellIntrinsics::ExpandVariables(String path) {
	Value envMap = GetEnvMap();
	Value varVal;
	String varName;
	// Handle ${VAR} form
	Int32 p0 = path.IndexOf("${");
	while (p0 >= 0) {
		Int32 p1 = path.IndexOf("}", p0 + 1);
		if (p1 < 0) break;
		varName = path.Substring(p0 + 2, p1 - p0 - 2);
		String repl = "";
		if (envMap.TryGet(Value::make_string(varName), &varVal)) repl = varVal.AsCString();
		path = path.Substring(0, p0) + repl + path.Substring(p1 + 1);
		p0 = path.IndexOf("${");
	}
	// Handle $VAR form (name = alphanumerics + underscore)
	p0 = path.IndexOf("$");
	while (p0 >= 0 && p0 < path.Length() - 1) {
		Int32 p1 = p0 + 1;
		while (p1 < path.Length()) {
			Int32 code = (Int32)(unsigned char)path.AtB(p1);
			if (!((code >= (Int32)'A' && code <= (Int32)'Z') || (code >= (Int32)'a' && code <= (Int32)'z')
					|| (code >= (Int32)'0' && code <= (Int32)'9') || code == (Int32)'_')) break;
			p1++;
		}
		if (p1 > p0 + 1) {
			varName = path.Substring(p0 + 1, p1 - p0 - 1);
			String repl = "";
			if (envMap.TryGet(Value::make_string(varName), &varVal)) repl = varVal.AsCString();
			path = path.Substring(0, p0) + repl + path.Substring(p1);
			p0 = path.IndexOf("$");
		} else {
			break;  // lone $ with no valid name; stop
		}
	}
	return path;
}
String ShellIntrinsics::TryReadSource(String path) {
	FILE* handle = fopen(path.c_str(), "r");
	if (!handle) return String("");
	std::string result;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), handle)) > 0) result.append(buf, n);
	fclose(handle);
	return String(result.data(), result.size());
}
void ShellIntrinsics::FileHandleFinalizer(object userData) {
	CppFileHandle* h = (CppFileHandle*)userData;
	if (h) { if (h->f) fclose(h->f); delete h; }
}
void ShellIntrinsics::RawBufFinalizer(object userData) {
	CppRawBuf* b = (CppRawBuf*)userData;
	if (b) { free(b->bytes); delete b; }
	// C#: byte[] is managed; nothing explicit needed.
}
Value ShellIntrinsics::AllocRawBuf(Int32 size) {
	CppRawBuf* buf = new CppRawBuf();
	buf->bytes = size > 0 ? (uint8_t*)calloc(size, 1) : nullptr;
	buf->length = size;
	return GCManager::NewHandle(buf, RawBufFinalizer, size);
}
Int32 ShellIntrinsics::GetRawBufLen(Value handleVal) {
	if (!handleVal.IsHandle()) return -1;
	// Check the finalizer, so that some other kind of handle (such as a
	// FileHandle's) is never mistaken for a RawData buffer.
	if (GCManager::GetHandle(handleVal).Callback != RawBufFinalizer) return -1;
	CppRawBuf* buf = (CppRawBuf*)GCManager::GetHandle(handleVal).UserData;
	return buf ? buf->length : -1;
}
Boolean ShellIntrinsics::IsRawData(Value v) {
	Value rawDataClass = GetRawDataClassMap();
	Value cur = v;
	for (Int32 depth = 0; depth < 256; depth++) {
		Value next = Value::Null;
		if (!cur.TryGet(Value::magicIsA, &next)) return Boolean(false);
		if (next.RefEquals(rawDataClass)) return Boolean(true);
		cur = next;
	}
	return Boolean(false);
}
void ShellIntrinsics::RawCopy(Value srcHandle,Int32 srcOff,Value destHandle,Int32 destOff,Int32 count) {
	if (count <= 0) return;
	CppRawBuf* sb = (CppRawBuf*)GCManager::GetHandle(srcHandle).UserData;
	CppRawBuf* db = (CppRawBuf*)GCManager::GetHandle(destHandle).UserData;
	if (!sb || !sb->bytes || !db || !db->bytes) return;
	memmove(db->bytes + destOff, sb->bytes + srcOff, count);	// handles overlap
}
void ShellIntrinsics::ResizeRawBuf(Value self,Int32 newSize) {
	Value oldHandle = Value::Null;
	self.TryGet(Value::make_string("_handle"), &oldHandle);
	Value newHandle = AllocRawBuf(newSize);
	if (newHandle.IsNull()) return;
	// Copy up to min(old, new) bytes from old buffer to new one.
	if (!oldHandle.IsNull() && oldHandle.IsHandle()) {
		Int32 oldLen = GetRawBufLen(oldHandle);
		if (oldLen > 0 && newSize > 0) {
			Int32 copyLen = oldLen < newSize ? oldLen : newSize;
			CppRawBuf* ob = (CppRawBuf*)GCManager::GetHandle(oldHandle).UserData;
			CppRawBuf* nb = (CppRawBuf*)GCManager::GetHandle(newHandle).UserData;
			if (ob && ob->bytes && nb && nb->bytes) memcpy(nb->bytes, ob->bytes, copyLen);
		}
	}
	self.MapSet("_handle", newHandle);
}
Value ShellIntrinsics::ResizeRawData(Value self,Value newSize) {
	if (!newSize.IsNumber()) return ErrorTypes::TypeError("number", newSize);
	Double size = newSize.DoubleValue();
	if (!(size >= 0)) return ErrorTypes::RuntimeError("size must be >= 0");	// (catches NaN too)
	if (size > 2147483647.0) return ErrorTypes::RuntimeError("size is too large");
	ResizeRawBuf(self, (Int32)size);
	return Value::Null;
}
Value ShellIntrinsics::NewRawDataInstance(Value handleVal) {
	Value instance = Value::make_map(4);
	instance.MapSet(Value::magicIsA, GetRawDataClassMap());
	instance.MapSet("_handle", handleVal);
	instance.MapSet("littleEndian", Value::one);
	return instance;
}
Int32 ShellIntrinsics::RawGetByte(Value h,Int32 off) {
	if (!h.IsHandle()) return -1;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	return (b && b->bytes) ? (Int32)(Byte)b->bytes[off] : -1;
}
void ShellIntrinsics::RawSetByte(Value h,Int32 off,Int32 val) {
	if (!h.IsHandle()) return;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (b && b->bytes) b->bytes[off] = (uint8_t)val;
}
Int32 ShellIntrinsics::RawGetSByte(Value h,Int32 off) {
	if (!h.IsHandle()) return -1;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	return (b && b->bytes) ? (Int32)(int8_t)b->bytes[off] : -1;
}
void ShellIntrinsics::RawSetSByte(Value h,Int32 off,Int32 val) {
	if (!h.IsHandle()) return;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (b && b->bytes) b->bytes[off] = (uint8_t)(int8_t)val;
}
Int32 ShellIntrinsics::RawGetU16(Value h,Int32 off,Boolean le) {
	if (!h.IsHandle()) return -1;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return -1;
	UInt16 v = le ? ((UInt16)b->bytes[off] | ((UInt16)b->bytes[off+1] << 8))
	              : (((UInt16)b->bytes[off] << 8) | (UInt16)b->bytes[off+1]);
	return (Int32)v;
}
void ShellIntrinsics::RawSetU16(Value h,Int32 off,Int32 val,Boolean le) {
	if (!h.IsHandle()) return;
	UInt16 v = (UInt16)val;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return;
	if (le) { b->bytes[off] = (uint8_t)(v & 0xFF); b->bytes[off+1] = (uint8_t)(v >> 8); }
	else    { b->bytes[off] = (uint8_t)(v >> 8);   b->bytes[off+1] = (uint8_t)(v & 0xFF); }
}
Int32 ShellIntrinsics::RawGetI16(Value h,Int32 off,Boolean le) {
	return (Int32)(Int16)RawGetU16(h, off, le);
}
void ShellIntrinsics::RawSetI16(Value h,Int32 off,Int32 val,Boolean le) {
	RawSetU16(h, off, (Int32)(UInt16)(Int16)val, le);
}
Double ShellIntrinsics::RawGetU32(Value h,Int32 off,Boolean le) {
	if (!h.IsHandle()) return 0.0;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return 0.0;
	UInt32 v = le
		? ((UInt32)b->bytes[off] | ((UInt32)b->bytes[off+1]<<8) | ((UInt32)b->bytes[off+2]<<16) | ((UInt32)b->bytes[off+3]<<24))
		: (((UInt32)b->bytes[off]<<24) | ((UInt32)b->bytes[off+1]<<16) | ((UInt32)b->bytes[off+2]<<8) | (UInt32)b->bytes[off+3]);
	return (Double)v;
}
void ShellIntrinsics::RawSetU32(Value h,Int32 off,Double dval,Boolean le) {
	if (!h.IsHandle()) return;
	UInt32 v = (UInt32)dval;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return;
	if (le) {
		b->bytes[off]=(uint8_t)(v&0xFF); b->bytes[off+1]=(uint8_t)((v>>8)&0xFF);
		b->bytes[off+2]=(uint8_t)((v>>16)&0xFF); b->bytes[off+3]=(uint8_t)(v>>24);
	} else {
		b->bytes[off]=(uint8_t)(v>>24); b->bytes[off+1]=(uint8_t)((v>>16)&0xFF);
		b->bytes[off+2]=(uint8_t)((v>>8)&0xFF); b->bytes[off+3]=(uint8_t)(v&0xFF);
	}
}
Int32 ShellIntrinsics::RawGetI32(Value h,Int32 off,Boolean le) {
	return (Int32)(UInt32)RawGetU32(h, off, le);
}
void ShellIntrinsics::RawSetI32(Value h,Int32 off,Int32 val,Boolean le) {
	RawSetU32(h, off, (Double)(UInt32)val, le);
}
Double ShellIntrinsics::RawGetF32(Value h,Int32 off,Boolean le) {
	UInt32 bits = (UInt32)RawGetU32(h, off, le);
	Single fval;
	memcpy(&fval, &bits, sizeof(Single));
	return (Double)fval;
}
void ShellIntrinsics::RawSetF32(Value h,Int32 off,Double dval,Boolean le) {
	Single fval = (Single)dval;
	UInt32 bits;
	memcpy(&bits, &fval, sizeof(Single));
	RawSetU32(h, off, (Double)bits, le);
}
Double ShellIntrinsics::RawGetF64(Value h,Int32 off,Boolean le) {
	if (!h.IsHandle()) return 0.0;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return 0.0;
	UInt64 bits = le
		? ((UInt64)b->bytes[off] | ((UInt64)b->bytes[off+1]<<8) | ((UInt64)b->bytes[off+2]<<16) | ((UInt64)b->bytes[off+3]<<24)
		   | ((UInt64)b->bytes[off+4]<<32) | ((UInt64)b->bytes[off+5]<<40) | ((UInt64)b->bytes[off+6]<<48) | ((UInt64)b->bytes[off+7]<<56))
		: (((UInt64)b->bytes[off]<<56) | ((UInt64)b->bytes[off+1]<<48) | ((UInt64)b->bytes[off+2]<<40) | ((UInt64)b->bytes[off+3]<<32)
		   | ((UInt64)b->bytes[off+4]<<24) | ((UInt64)b->bytes[off+5]<<16) | ((UInt64)b->bytes[off+6]<<8) | (UInt64)b->bytes[off+7]);
	Double result;
	memcpy(&result, &bits, sizeof(Double));
	return result;
}
void ShellIntrinsics::RawSetF64(Value h,Int32 off,Double dval,Boolean le) {
	if (!h.IsHandle()) return;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes) return;
	UInt64 bits;
	memcpy(&bits, &dval, sizeof(Double));
	if (le) {
		for (int i = 0; i < 8; i++) b->bytes[off+i] = (uint8_t)(bits >> (i*8));
	} else {
		for (int i = 0; i < 8; i++) b->bytes[off+i] = (uint8_t)(bits >> (56 - i*8));
	}
}
String ShellIntrinsics::RawGetUTF8(Value h,Int32 off,Int32 byteCount) {
	if (!h.IsHandle()) return "";
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes || off < 0) return String("");
	if (byteCount < 0) byteCount = b->length - off;
	if (off + byteCount > b->length) byteCount = b->length - off;
	Int32 actual = 0;
	while (actual < byteCount && b->bytes[off + actual] != 0) actual++;
	return String((const char*)(b->bytes + off), actual);
}
Int32 ShellIntrinsics::RawSetUTF8(Value h,Int32 off,String val) {
	if (!h.IsHandle()) return 0;
	CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
	if (!b || !b->bytes || off < 0) return 0;
	Int32 copyLen = (Int32)val.LengthB();	// byte count, to match C# UTF-8 encoding
	if (off + copyLen > b->length) copyLen = b->length - off;
	if (copyLen < 0) copyLen = 0;
	if (copyLen > 0) memcpy(b->bytes + off, val.c_str(), copyLen);
	return copyLen;
}
Boolean ShellIntrinsics::IsValidFileMode(String mode) {
	return mode == "r" || mode == "r+" || mode == "rw+"
		|| mode == "w" || mode == "w+" || mode == "a" || mode == "a+";
}
Value ShellIntrinsics::MakeFileHandle(String path,String mode) {
	FILE* f = nullptr;
	if (mode == "r+" || mode == "rw+") {
		f = fopen(path.c_str(), "r+");
		if (!f) f = fopen(path.c_str(), "w+");
	} else {
		f = fopen(path.c_str(), mode.c_str());
	}
	if (!f) return Value::null;
	CppFileHandle* wrapper = new CppFileHandle();
	wrapper->f = f;
	wrapper->readable = !(mode == "w" || mode == "a");
	wrapper->appending = (mode == "a" || mode == "a+");
	// Where an appending file starts out reading varies by platform.
	if (wrapper->appending) fseek(f, 0, SEEK_END);
	return GCManager::NewHandle(wrapper, FileHandleFinalizer);
}
void ShellIntrinsics::CloseFileHandle(Value handleVal) {
	if (!handleVal.IsHandle()) return;
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	if (h && h->f) { fclose(h->f); h->f = nullptr; }
}
Boolean ShellIntrinsics::IsFileHandleOpen(Value handleVal) {
	if (!handleVal.IsHandle()) return Boolean(false);
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	return h != nullptr && h->f != nullptr;
}
Boolean ShellIntrinsics::IsFileReadable(Value handleVal) {
	if (!IsFileHandleOpen(handleVal)) return Boolean(false);
	return ((CppFileHandle*)GCManager::GetHandle(handleVal).UserData)->readable;
}
Int32 ShellIntrinsics::WriteToFile(Value handleVal,String data) {
	if (!handleVal.IsHandle()) return 0;
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	if (!h || !h->f) return 0;
	// C requires a seek when switching from reading to writing.  In "a+" mode
	// writes always go to the end, so go there explicitly.
	if (h->appending && h->readable) fseek(h->f, 0, SEEK_END);
	return (Int32)fwrite(data.c_str(), 1, data.LengthB(), h->f);	// byte count, to match C# UTF-8 encoding
}
String ShellIntrinsics::ReadFromFile(Value handleVal,Int32 charCount) {
	if (!handleVal.IsHandle()) return "";
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	if (!h || !h->f) return String("");
	if (charCount == 0) return String("");
	std::string result;
	char buf[4096];
	if (charCount < 0) {
		while (!feof(h->f)) {
			size_t n = fread(buf, 1, sizeof(buf), h->f);
			if (n == 0) break;
			result.append(buf, n);
		}
	} else {
		Int32 chars = 0;
		while (chars < charCount) {
			size_t want = (size_t)(charCount - chars);
			if (want > sizeof(buf)) want = sizeof(buf);
			size_t n = fread(buf, 1, want, h->f);
			if (n == 0) break;
			chars += UTF8CharacterCount((const unsigned char*)buf, (int)n);
			result.append(buf, n);
		}
		if (!result.empty()) {
			unsigned char* start = (unsigned char*)&result[0];
			unsigned char* end = start + result.size();
			unsigned char* lead = end;
			BackupUTF8(&lead, start, 1);
			Int32 missing = UTF8SequenceLength(*lead) - (Int32)(end - lead);
			for (; missing > 0; missing--) {
				int c = fgetc(h->f);
				if (c == EOF) break;
				if (!IsUTF8IntraChar((unsigned char)c)) { ungetc(c, h->f); break; }	// put it back
				result.push_back((char)c);
			}
		}
	}
	UTF8Sanitize(result);
	return String(result.data(), result.size());
}
Value ShellIntrinsics::ReadLineFromFile(Value handleVal) {
	if (!IsFileReadable(handleVal)) return Value::Null;
	FILE* f = ((CppFileHandle*)GCManager::GetHandle(handleVal).UserData)->f;
	std::string line;
	bool anyRead = false;
	int c;
	while ((c = GETC(f)) != EOF) {
		anyRead = true;
		if (c == '\n') break;
		if (c == '\r') {
			// Swallow the rest of a CRLF; put back anything else.
			int next = GETC(f);
			if (next != EOF && next != '\n') ungetc(next, f);
			break;
		}
		line.push_back((char)c);
	}
	if (!anyRead) return Value::null;
	UTF8Sanitize(line);
	return Value::make_string(String(line.data(), line.size()));
}
Int32 ShellIntrinsics::GetFilePosition(Value handleVal) {
	if (!handleVal.IsHandle()) return -1;
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	return (h && h->f) ? (Int32)ftell(h->f) : -1;
}
Boolean ShellIntrinsics::IsFileAtEnd(Value handleVal) {
	if (!handleVal.IsHandle()) return Boolean(true);
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	if (!h || !h->f || feof(h->f)) return true;
	// feof is set only once a read has *failed* for lack of data; so, as in
	// C#, compare the position to the size.  (Any write still buffered ends
	// at the current position, so the size on disk will do.)  Things like
	// pipes have no size, so for those, feof is all we have.
	struct stat stats;
	if (fstat(fileno(h->f), &stats) != 0 || (stats.st_mode & S_IFMT) != S_IFREG) return false;
	long pos = ftell(h->f);
	return pos >= 0 && pos >= stats.st_size;
}
void ShellIntrinsics::SeekFilePosition(Value handleVal,Int32 pos) {
	if (!handleVal.IsHandle()) return;
	CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
	if (h && h->f) fseek(h->f, pos, SEEK_SET);
}
String ShellIntrinsics::FsCurrentDir() {
	char buf[4096];
	return getcwd(buf, sizeof(buf)) ? String(buf) : String(".");
}
Boolean ShellIntrinsics::FsSetDir(String path) {
	return chdir(path.c_str()) == 0;
}
Value ShellIntrinsics::FsChildren(String path) {
	if (path.LengthB() == 0) path = FsCurrentDir();
	Value result = Value::make_list(16);
	#ifdef _WIN32
		String searchPath = path + "\\*";
		WIN32_FIND_DATA data;
		HANDLE hFind = FindFirstFile(searchPath.c_str(), &data);
		if (hFind == INVALID_HANDLE_VALUE) {
			return ErrorTypes::FileError("children: cannot read directory: " + path);
		}
		do {
			String name(data.cFileName);
			if (name != "." && name != "..") result.Push(Value::make_string(name));
		} while (FindNextFile(hFind, &data) != 0);
		FindClose(hFind);
	#else
		DIR* dir = opendir(path.c_str());
		if (!dir) {
			return ErrorTypes::FileError("children: cannot read directory: " + path);
		}
		while (struct dirent* entry = readdir(dir)) {
			String name(entry->d_name);
			if (name != "." && name != "..") result.Push(Value::make_string(name));
		}
		closedir(dir);
	#endif
	return result;
}
String ShellIntrinsics::FsBasename(String path) {
	#ifdef _WIN32
		char nameBuf[256], extBuf[256];
		_splitpath_s(path.c_str(), nullptr, 0, nullptr, 0, nameBuf, sizeof(nameBuf), extBuf, sizeof(extBuf));
		return String(nameBuf) + String(extBuf);
	#else
		char tmp[4096];
		strncpy(tmp, path.c_str(), sizeof(tmp)-1);
		tmp[sizeof(tmp)-1] = 0;
		return String(basename(tmp));
	#endif
}
String ShellIntrinsics::FsDirname(String path) {
	#ifdef _WIN32
		char driveBuf[3], dirBuf[256];
		_splitpath_s(path.c_str(), driveBuf, sizeof(driveBuf), dirBuf, sizeof(dirBuf), nullptr, 0, nullptr, 0);
		return String(driveBuf) + String(dirBuf);
	#else
		char tmp[4096];
		strncpy(tmp, path.c_str(), sizeof(tmp)-1);
		tmp[sizeof(tmp)-1] = 0;
		return String(dirname(tmp));
	#endif
}
String ShellIntrinsics::FsChild(String parent,String child) {
	if (parent == "") return child;
	if (parent.EndsWith("/") || parent.EndsWith("\\")) return parent + child;
	return parent + PATHSEP + child;
}
Boolean ShellIntrinsics::FsExists(String path) {
	#ifdef _WIN32
		DWORD attr = GetFileAttributes(path.c_str());
		return attr != INVALID_FILE_ATTRIBUTES;
	#else
		return access(path.c_str(), F_OK) == 0;
	#endif
}
Value ShellIntrinsics::FsInfo(String path) {
	if (path.LengthB() == 0) path = FsCurrentDir();
	#ifdef _WIN32
		struct _stati64 stats;
		if (_stati64(path.c_str(), &stats) != 0) return Value::null;
		char pathBuf[512];
		_fullpath(pathBuf, path.c_str(), sizeof(pathBuf));
		bool isDir = (stats.st_mode & _S_IFDIR) != 0;
		struct tm t;
		localtime_s(&t, &stats.st_mtime);
	#else
		struct stat stats;
		if (stat(path.c_str(), &stats) < 0) return Value::null;
		char pathBuf[4096];
		realpath(path.c_str(), pathBuf);
		bool isDir = S_ISDIR(stats.st_mode);
		struct tm t;
		#if defined(__APPLE__) || defined(__FreeBSD__)
			localtime_r(&stats.st_mtimespec.tv_sec, &t);
		#else
			localtime_r(&stats.st_mtime, &t);
		#endif
	#endif
	char dateBuf[72];  // (never need more than 20, but some compilers are dumb)
	snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d %02d:%02d:%02d",
		1900 + t.tm_year, 1 + t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
	Value result = Value::make_map(4);
	result.MapSet(Value::make_string("path"), Value::make_string(String(pathBuf)));
	result.MapSet(Value::make_string("isDirectory"), Value::Truth(isDir));
	result.MapSet(Value::make_string("size"), Value((Double)stats.st_size));
	result.MapSet(Value::make_string("date"), Value::make_string(String(dateBuf)));
	return result;
}
Boolean ShellIntrinsics::FsMakeDir(String path) {
	#ifdef _WIN32
		return CreateDirectory(path.c_str(), nullptr) != 0;
	#else
		return mkdir(path.c_str(), 0755) == 0;
	#endif
}
Boolean ShellIntrinsics::FsIsDir(String path) {
	#ifdef _WIN32
		DWORD attr = GetFileAttributes(path.c_str());
		return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
	#else
		struct stat stats;
		return stat(path.c_str(), &stats) == 0 && S_ISDIR(stats.st_mode);
	#endif
}
Boolean ShellIntrinsics::FsSameFile(String pathA,String pathB) {
	if (!FsExists(pathA) || !FsExists(pathB)) return Boolean(false);
	#ifdef _WIN32
		char fullA[4096], fullB[4096];
		if (!_fullpath(fullA, pathA.c_str(), sizeof(fullA))) return false;
		if (!_fullpath(fullB, pathB.c_str(), sizeof(fullB))) return false;
		return _stricmp(fullA, fullB) == 0;
	#else
		struct stat a, b;
		return stat(pathA.c_str(), &a) == 0 && stat(pathB.c_str(), &b) == 0
			&& a.st_dev == b.st_dev && a.st_ino == b.st_ino;
	#endif
}
String ShellIntrinsics::FsDestPath(String oldPath,String newPath) {
	if (!FsIsDir(newPath) || FsSameFile(oldPath, newPath)) return newPath;
	// Drop any trailing separators, which would make the name empty.
	String source = oldPath;
	while (source.EndsWith("/") || source.EndsWith("\\")) source = source.Substring(0, source.Length() - 1);
	return FsChild(newPath, FsBasename(source));
}
Boolean ShellIntrinsics::FsMove(String oldPath,String newPath) {
	newPath = FsDestPath(oldPath, newPath);
	return rename(oldPath.c_str(), newPath.c_str()) == 0;
}
Boolean ShellIntrinsics::FsCopy(String oldPath,String newPath) {
	if (FsIsDir(oldPath)) return Boolean(false);		// we copy only files
	newPath = FsDestPath(oldPath, newPath);
	// Copying a file onto itself does nothing.  (Opening it for output, as
	// below, would empty it before we could read it.)
	if (FsSameFile(oldPath, newPath)) return Boolean(true);
	#ifdef _WIN32
		return CopyFile(oldPath.c_str(), newPath.c_str(), false) != 0;
	#elif defined(__APPLE__) || defined(__FreeBSD__)
		int input = open(oldPath.c_str(), O_RDONLY);
		if (input == -1) return false;
		int output = creat(newPath.c_str(), 0660);
		if (output == -1) { close(input); return false; }
		int ok = fcopyfile(input, output, 0, COPYFILE_ALL);
		close(input); close(output);
		return ok == 0;
	#else
		String cmd = String("cp -p \"") + oldPath + "\" \"" + newPath + "\"";
		return system(cmd.c_str()) == 0;
	#endif
}
Boolean ShellIntrinsics::FsDelete(String path) {
	#ifdef _WIN32
		struct _stati64 stats;
		if (_stati64(path.c_str(), &stats) == 0 && (stats.st_mode & _S_IFDIR))
			return RemoveDirectory(path.c_str()) != 0;
		return DeleteFile(path.c_str()) != 0;
	#else
		return remove(path.c_str()) == 0;
	#endif
}
Value ShellIntrinsics::FsReadLines(String path) {
	FILE* f = fopen(path.c_str(), "r");
	if (!f) return ErrorTypes::FileError("readLines: cannot open: " + path);
	Value result = Value::make_list(16);
	char buf[4096];
	std::string partial;	// start of a line that continues into the next buffer
	bool endedWithCR = false;	// true if the previous buffer ended with '\r'
	while (!feof(f)) {
		size_t n = fread(buf, 1, sizeof(buf), f);
		if (n == 0) break;
		// A '\n' here may be the rest of a CRLF split between buffers.
		int start = (endedWithCR && buf[0] == '\n') ? 1 : 0;
		endedWithCR = (buf[n-1] == '\r');
		for (int i = start; i < (int)n; i++) {
			if (buf[i] == '\n' || buf[i] == '\r') {
				String line(buf + start, i - start);
				if (!partial.empty()) {
					partial.append(buf + start, i - start);
					line = String(partial.data(), partial.size());
					partial.clear();
				}
				result.Push(Value::make_string(line));
				if (buf[i] == '\r' && i+1 < (int)n && buf[i+1] == '\n') i++;
				start = i + 1;
			}
		}
		if (start < (int)n) partial.append(buf + start, n - start);
	}
	if (!partial.empty()) result.Push(Value::make_string(String(partial.data(), partial.size())));
	fclose(f);
	return result;
}
Value ShellIntrinsics::FsWriteLines(String path,Value lines) {
	FILE* f = fopen(path.c_str(), "w");
	if (!f) return ErrorTypes::FileError("writeLines: cannot open: " + path);
	Int32 count = lines.IsList() ? lines.ListCount() : 1;
	for (Int32 i = 0; i < count; i++) {
		String s = (lines.IsList() ? lines.ListGet(i) : lines).ToString();
		fwrite(s.c_str(), 1, s.LengthB(), f);
		fputc('\n', f);
	}
	bool ok = !ferror(f);
	if (fclose(f) != 0) ok = false;
	if (!ok) return ErrorTypes::FileError("writeLines: write error: " + path);
	return Value::null;
}
Value ShellIntrinsics::FsLoadRaw(String path) {
	FILE* f = fopen(path.c_str(), "rb");
	if (!f) return ErrorTypes::FileError("loadRaw: cannot open: " + path);
	fseek(f, 0, SEEK_END);
	int size = (int)ftell(f);
	fseek(f, 0, SEEK_SET);
	CppRawBuf* buf = new CppRawBuf();
	buf->length = size;
	buf->bytes = size > 0 ? (uint8_t*)malloc(size) : nullptr;
	if (size > 0) fread(buf->bytes, 1, size, f);
	fclose(f);
	Value handleVal = GCManager::NewHandle(buf, RawBufFinalizer, size);
	return NewRawDataInstance(handleVal);
}
Value ShellIntrinsics::FsSaveRaw(String path,Value rawDataMap) {
	Value handleVal = Value::Null;
	rawDataMap.TryGet(Value::make_string("_handle"), &handleVal);
	// A RawData with no buffer yet (a bare `new RawData`) has no _handle;
	// like `len`, treat it as holding 0 bytes.
	Int32 len = GetRawBufLen(handleVal);
	if (len < 0 && handleVal.IsNull() && IsRawData(rawDataMap)) len = 0;
	if (len < 0) return ErrorTypes::FileError("saveRaw: data is not a RawData object");
	FILE* f = fopen(path.c_str(), "wb");
	if (!f) return ErrorTypes::FileError("saveRaw: cannot open for writing: " + path);
	size_t written = 0;
	if (len > 0) written = fwrite(((CppRawBuf*)GCManager::GetHandle(handleVal).UserData)->bytes, 1, len, f);
	fclose(f);
	if ((int)written != len) return ErrorTypes::FileError("saveRaw: write error");
	return Value::null;
}
Value ShellIntrinsics::GetRawDataClassMap() {
	return _rawDataClass.Get();
}
Value ShellIntrinsics::BuildRawDataClassMap() {
	Value map = Value::make_map(24);
	map.MapSet("_handle", Value::Null);
	map.MapSet("littleEndian", Value::one);
	for (Int32 i = 0; i < (Int32)_rdKeys.Count(); i++)
		map.MapSet(_rdKeys[i], Intrinsic::GetByIndex(_rdStart + i).GetFunc());
	return map;
}
Value ShellIntrinsics::GetFileHandleClassMap() {
	return _fileHandleClass.Get();
}
Value ShellIntrinsics::BuildFileHandleClassMap() {
	Value map = Value::make_map(12);
	for (Int32 i = 0; i < (Int32)_fhKeys.Count(); i++)
		map.MapSet(_fhKeys[i], Intrinsic::GetByIndex(_fhStart + i).GetFunc());
	return map;
}
Value ShellIntrinsics::GetFileModuleMap() {
	return _fileModule.Get();
}
Value ShellIntrinsics::BuildFileModuleMap() {
	Value map = Value::make_map(20);
	for (Int32 i = 0; i < (Int32)_fmKeys.Count(); i++)
		map.MapSet(_fmKeys[i], Intrinsic::GetByIndex(_fmStart + i).GetFunc());
	return map;
}
IntrinsicResult ShellIntrinsics::NullPathError() {
	return IntrinsicResult(ErrorTypes::TypeError("string", Value::Null));
}
String ShellIntrinsics::OptionalString(Value path) {
	if (path.IsNull()) return "";
	return path.ToString(nullptr);
}
void ShellIntrinsics::InitFileIntrinsics() {
	Intrinsic f;

	_rdKeys =  List<String>::New();
	_rdStart = Intrinsic::Count();
	_fhKeys =  List<String>::New();
	_fmKeys =  List<String>::New();

	// ── RawData methods ───────────────────────────────────────────────────

	f = Intrinsic::Create("");
	f.SetNote("Return the size of the buffer, in bytes.");
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(Value::zero);
		return IntrinsicResult(Value((Double)len));
	});
	_rdKeys.Add("len");

	// resize(bytes) — allocate / reallocate buffer; copies existing data
	f = Intrinsic::Create("");
	f.SetNote("Change the size of the buffer, in bytes, keeping existing data.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("bytes", Value(32.0));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ResizeRawData(ctx.GetArg(0), ctx.GetArg(1)));
	});
	_rdKeys.Add("resize");

	// len = n -- the same operation as resize, spelled as an assignment.
	// resize stays: this class predates property setters and there is public
	// code that calls it, so these two are deliberately the same thing twice.
	f = Intrinsic::Create("");
	f.SetNote("Set the size of the buffer, in bytes, keeping existing data.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(ResizeRawData(ctx.GetArg(0), ctx.GetArg(1)));
	});
	_rdKeys.Add("len=");

	// Typed getter/setter factory lambdas.
	// byte / setByte
	f = Intrinsic::Create("");
	f.SetNote("Return the unsigned 8-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off >= len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		return IntrinsicResult(Value((Double)RawGetByte(hv, off)));
	});
	_rdKeys.Add("byte");

	f = Intrinsic::Create("");
	f.SetNote("Store value as an unsigned 8-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off >= len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		RawSetByte(hv, off, (Int32)ctx.GetArg(2).DoubleValue());
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setByte");

	// sbyte / setSbyte
	f = Intrinsic::Create("");
	f.SetNote("Return the signed 8-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off >= len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		return IntrinsicResult(Value((Double)RawGetSByte(hv, off)));
	});
	_rdKeys.Add("sbyte");

	f = Intrinsic::Create("");
	f.SetNote("Store value as a signed 8-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off >= len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		RawSetSByte(hv, off, (Int32)ctx.GetArg(2).DoubleValue());
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setSbyte");

	// ushort / setUshort / short / setShort
	f = Intrinsic::Create("");
	f.SetNote("Return the unsigned 16-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 2 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value((Double)RawGetU16(hv, off, le)));
	});
	_rdKeys.Add("ushort");

	f = Intrinsic::Create("");
	f.SetNote("Store value as an unsigned 16-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 2 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetU16(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setUshort");

	f = Intrinsic::Create("");
	f.SetNote("Return the signed 16-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 2 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value((Double)RawGetI16(hv, off, le)));
	});
	_rdKeys.Add("short");

	f = Intrinsic::Create("");
	f.SetNote("Store value as a signed 16-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 2 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetI16(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setShort");

	// uint / setUint / int / setInt
	f = Intrinsic::Create("");
	f.SetNote("Return the unsigned 32-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value(RawGetU32(hv, off, le)));
	});
	_rdKeys.Add("uint");

	f = Intrinsic::Create("");
	f.SetNote("Store value as an unsigned 32-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetU32(hv, off, ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setUint");

	f = Intrinsic::Create("");
	f.SetNote("Return the signed 32-bit integer at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value((Double)RawGetI32(hv, off, le)));
	});
	_rdKeys.Add("int");

	f = Intrinsic::Create("");
	f.SetNote("Store value as a signed 32-bit integer at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetI32(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setInt");

	// float / setFloat / double / setDouble
	f = Intrinsic::Create("");
	f.SetNote("Return the 32-bit floating-point number at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value(RawGetF32(hv, off, le)));
	});
	_rdKeys.Add("float");

	f = Intrinsic::Create("");
	f.SetNote("Store value as a 32-bit floating-point number at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 4 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetF32(hv, off, ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setFloat");

	f = Intrinsic::Create("");
	f.SetNote("Return the 64-bit floating-point number at the given byte offset.");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 8 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		return IntrinsicResult(Value(RawGetF64(hv, off, le)));
	});
	_rdKeys.Add("double");

	f = Intrinsic::Create("");
	f.SetNote("Store value as a 64-bit floating-point number at the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off + 8 > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Value leVal = Value::Null;
		self.TryGet(Value::make_string("littleEndian"), &leVal);
		Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
		RawSetF64(hv, off, ctx.GetArg(2).DoubleValue(), le);
		return IntrinsicResult::Null;
	});
	_rdKeys.Add("setDouble");

	// utf8 / setUtf8
	f = Intrinsic::Create("");
	f.SetNote("Decode UTF-8 text starting at the given offset, reading the given number of bytes (or to the end, if -1).");
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("bytes", Value(-1.0));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Int32 byteCount = (Int32)ctx.GetArg(2).DoubleValue();
		return IntrinsicResult(Value::make_string(RawGetUTF8(hv, off, byteCount)));
	});
	_rdKeys.Add("utf8");

	f = Intrinsic::Create("");
	f.SetNote("Store a string as UTF-8 at the given offset, returning the number of bytes written.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("offset", Value::zero);
	f.AddParam("value", Value::emptyString);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		Int32 len = GetRawBufLen(hv);
		if (len < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
		if (off < 0) off += len;
		if (off < 0 || off > len) return IntrinsicResult(ErrorTypes::FileError("index out of bounds"));
		Int32 written = RawSetUTF8(hv, off, ctx.GetArg(2).ToString(nullptr));
		return IntrinsicResult(Value((Double)written));
	});
	_rdKeys.Add("setUtf8");

	// copyFrom(src, srcOffset, destOffset, bytes) -- copy bytes from another
	// RawData (or this one) into this one.  bytes = -1 means as many as
	// there are; a larger count than there is room for is clamped.
	f = Intrinsic::Create("");
	f.SetNote("Copy bytes from another RawData (src) into this one, returning the number of bytes copied.  With bytes=-1, copy to the end of src, or as many as fit.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("src", Value::Null);
	f.AddParam("srcOffset", Value::zero);
	f.AddParam("destOffset", Value::zero);
	f.AddParam("bytes", Value(-1.0));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		// A RawData with no buffer yet (a bare `new RawData`) has no _handle;
		// like `len`, treat it as holding 0 bytes, on either side of the copy.
		Int32 destLen = GetRawBufLen(hv);
		if (destLen < 0 && hv.IsNull()) destLen = 0;
		if (destLen < 0) return IntrinsicResult(ErrorTypes::FileError("RawData has no buffer"));
		Value src = ctx.GetArg(1);
		Value srcHv = Value::Null;
		src.TryGet(Value::make_string("_handle"), &srcHv);
		Int32 srcLen = GetRawBufLen(srcHv);
		if (srcLen < 0 && srcHv.IsNull() && IsRawData(src)) srcLen = 0;
		if (srcLen < 0) return IntrinsicResult(ErrorTypes::TypeError("RawData", src));
		Int32 srcOff = (Int32)ctx.GetArg(2).DoubleValue();
		if (srcOff < 0) srcOff += srcLen;
		if (srcOff < 0 || srcOff > srcLen) return IntrinsicResult(ErrorTypes::FileError("srcOffset out of bounds"));
		Int32 destOff = (Int32)ctx.GetArg(3).DoubleValue();
		if (destOff < 0) destOff += destLen;
		if (destOff < 0 || destOff > destLen) return IntrinsicResult(ErrorTypes::FileError("destOffset out of bounds"));
		Int32 count = (Int32)ctx.GetArg(4).DoubleValue();
		if (count < -1) return IntrinsicResult(ErrorTypes::FileError("invalid byte count"));
		if (count < 0 || count > srcLen - srcOff) count = srcLen - srcOff;
		if (count > destLen - destOff) count = destLen - destOff;
		RawCopy(srcHv, srcOff, hv, destOff, count);
		return IntrinsicResult(Value((Double)count));
	});
	_rdKeys.Add("copyFrom");

	// ── FileHandle methods ─────────────────────────────────────────────────
	_fhStart = Intrinsic::Count();

	f = Intrinsic::Create("");
	f.SetNote("Close the file.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		CloseFileHandle(hv);
		self.MapSet("_handle", Value::Null);
		return IntrinsicResult::Null;
	});
	_fhKeys.Add("close");

	f = Intrinsic::Create("");
	f.SetNote("Return 1 if the file is still open, else 0.");
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		return IntrinsicResult(Value(IsFileHandleOpen(hv) ? 1.0 : 0.0));
	});
	_fhKeys.Add("isOpen");

	f = Intrinsic::Create("");
	f.SetNote("Write a string to the file.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("data", Value::emptyString);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		Int32 n = WriteToFile(hv, ctx.GetArg(1).ToString(nullptr));
		return IntrinsicResult(Value((Double)n));
	});
	_fhKeys.Add("write");

	f = Intrinsic::Create("");
	f.SetNote("Write a string to the file, followed by a line break.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("data", Value::emptyString);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		Int32 n = WriteToFile(hv, ctx.GetArg(1).ToString(nullptr) + "\n");
		return IntrinsicResult(Value((Double)n));
	});
	_fhKeys.Add("writeLine");

	f = Intrinsic::Create("");
	f.SetNote("Read up to codePointCount characters as a string, or the rest of the file if -1.  Returns null if the file is write-only.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("codePointCount", Value(-1.0));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		if (!IsFileReadable(hv)) return IntrinsicResult::Null;
		Value count = ctx.GetArg(1);
		if (count.IsNull()) count = Value(-1.0);
		return IntrinsicResult(Value::make_string(ReadFromFile(hv, (Int32)count.DoubleValue())));
	});
	_fhKeys.Add("read");

	f = Intrinsic::Create("");
	f.SetNote("Read the next line of the file, without its line break.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		return IntrinsicResult(ReadLineFromFile(hv));
	});
	_fhKeys.Add("readLine");

	f = Intrinsic::Create("");
	f.SetNote("Return the current read/write position, in bytes from the start of the file.");
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		return IntrinsicResult(Value((Double)GetFilePosition(hv)));
	});
	_fhKeys.Add("position");

	f = Intrinsic::Create("");
	f.SetNote("Move the read/write position to the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("pos", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		SeekFilePosition(hv, (Int32)ctx.GetArg(1).DoubleValue());
		return IntrinsicResult::Null;
	});
	_fhKeys.Add("seek");

	// position = n -- the same seek, spelled as an assignment.  seek stays,
	// for the same reason resize does.
	f = Intrinsic::Create("");
	f.SetNote("Move the read/write position to the given byte offset.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("self", Value::Null);
	f.AddParam("value", Value::zero);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		SeekFilePosition(hv, (Int32)ctx.GetArg(1).DoubleValue());
		return IntrinsicResult::Null;
	});
	_fhKeys.Add("position=");

	f = Intrinsic::Create("");
	f.SetNote("Return 1 if the read position is at the end of the file, else 0.");
	f.AddParam("self", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value self = ctx.GetArg(0);
		Value hv = Value::Null;
		self.TryGet(Value::make_string("_handle"), &hv);
		if (!IsFileHandleOpen(hv)) return IntrinsicResult(ErrorTypes::FileError("file is not open"));
		return IntrinsicResult(Value(IsFileAtEnd(hv) ? 1.0 : 0.0));
	});
	_fhKeys.Add("atEnd");

	// ── file module functions ───────────────────────────────────────────────
	_fmStart = Intrinsic::Count();

	f = Intrinsic::Create("");
	f.SetNote("Return the current working directory.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(Value::make_string(FsCurrentDir()));
	});
	_fmKeys.Add("curdir");

	f = Intrinsic::Create("");
	f.SetNote("Change the current working directory.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		String path = ctx.GetArg(0).ToString(nullptr);
		if (!FsSetDir(path)) return IntrinsicResult(ErrorTypes::FileError("setdir: could not change directory to: " + path));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("setdir");

	// curdir = path -- the same change of directory, spelled as an
	// assignment.  Like setdir, it reports failure as an error value, which
	// from a setter halts at the assignment that caused it.
	f = Intrinsic::Create("");
	f.SetNote("Change the current working directory.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("value", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		String path = ctx.GetArg(0).ToString(nullptr);
		if (!FsSetDir(path)) return IntrinsicResult(ErrorTypes::FileError("curdir: could not change directory to: " + path));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("curdir=");

	f = Intrinsic::Create("");
	f.SetNote("Return a list of the names of the files and directories within the given directory (by default, the current one).");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(FsChildren(OptionalString(ctx.GetArg(0))));
	});
	_fmKeys.Add("children");

	f = Intrinsic::Create("");
	f.SetNote("Return just the file name from path (the part after the last slash).");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		return IntrinsicResult(Value::make_string(FsBasename(ctx.GetArg(0).ToString(nullptr))));
	});
	_fmKeys.Add("name");

	f = Intrinsic::Create("");
	f.SetNote("Return the directory part of path.");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		return IntrinsicResult(Value::make_string(FsDirname(ctx.GetArg(0).ToString(nullptr))));
	});
	_fmKeys.Add("parent");

	f = Intrinsic::Create("");
	f.SetNote("Join a directory path and a file name into one path.");
	f.AddParam("parentPath", Value::Null);
	f.AddParam("childName", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
		return IntrinsicResult(Value::make_string(FsChild(ctx.GetArg(0).ToString(nullptr), ctx.GetArg(1).ToString(nullptr))));
	});
	_fmKeys.Add("child");

	f = Intrinsic::Create("");
	f.SetNote("Return 1 if a file or directory exists at path, else 0.");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return IntrinsicResult(Value::zero);
		return IntrinsicResult(Value(FsExists(ctx.GetArg(0).ToString(nullptr)) ? 1.0 : 0.0));
	});
	_fmKeys.Add("exists");

	f = Intrinsic::Create("");
	f.SetNote("Return a map with path, isDirectory, size, and date for the given file, or null if it does not exist.");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value info = FsInfo(OptionalString(ctx.GetArg(0)));
		return IntrinsicResult(info.IsNull() ? Value::Null : info);
	});
	_fmKeys.Add("info");

	f = Intrinsic::Create("");
	f.SetNote("Create a new directory.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		String path = ctx.GetArg(0).ToString(nullptr);
		if (!FsMakeDir(path)) return IntrinsicResult(ErrorTypes::FileError("makedir: could not create directory: " + path));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("makedir");

	f = Intrinsic::Create("");
	f.SetNote("Move or rename a file.  If newPath is a directory, move it into there.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("oldPath", Value::Null);
	f.AddParam("newPath", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
		String oldPath = ctx.GetArg(0).ToString(nullptr);
		String newPath = ctx.GetArg(1).ToString(nullptr);
		if (!FsMove(oldPath, newPath)) return IntrinsicResult(ErrorTypes::FileError("move: could not move " + oldPath + " to " + newPath));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("move");

	f = Intrinsic::Create("");
	f.SetNote("Copy a file.  If newPath is a directory, copy it into there.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("oldPath", Value::Null);
	f.AddParam("newPath", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
		String oldPath = ctx.GetArg(0).ToString(nullptr);
		String newPath = ctx.GetArg(1).ToString(nullptr);
		if (!FsCopy(oldPath, newPath)) return IntrinsicResult(ErrorTypes::FileError("copy: could not copy " + oldPath + " to " + newPath));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("copy");

	f = Intrinsic::Create("");
	f.SetNote("Delete a file, or an empty directory.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		String path = ctx.GetArg(0).ToString(nullptr);
		if (!FsDelete(path)) return IntrinsicResult(ErrorTypes::FileError("delete: could not delete: " + path));
		return IntrinsicResult::Null;
	});
	_fmKeys.Add("delete");

	f = Intrinsic::Create("");
	f.SetNote("Return the contents of a text file as a list of strings, one per line.");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		Value v = FsReadLines(ctx.GetArg(0).ToString(nullptr));
		return IntrinsicResult(v);
	});
	_fmKeys.Add("readLines");

	f = Intrinsic::Create("");
	f.SetNote("Write a list of strings to a text file, one per line, replacing any previous contents.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.AddParam("lines", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		if (ctx.GetArg(1).IsNull()) return IntrinsicResult(ErrorTypes::TypeError("list", Value::Null));
		Value v = FsWriteLines(ctx.GetArg(0).ToString(nullptr), ctx.GetArg(1));
		return IntrinsicResult(v);
	});
	_fmKeys.Add("writeLines");

	f = Intrinsic::Create("");
	f.SetNote("Return the contents of a file as a RawData object.");
	f.AddParam("path", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		return IntrinsicResult(FsLoadRaw(ctx.GetArg(0).ToString(nullptr)));
	});
	_fmKeys.Add("loadRaw");

	f = Intrinsic::Create("");
	f.SetNote("Write a RawData object to a file.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.AddParam("data", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		Value r = FsSaveRaw(ctx.GetArg(0).ToString(nullptr), ctx.GetArg(1));
		return IntrinsicResult(r);
	});
	_fmKeys.Add("saveRaw");

	// open(path, mode) — return a FileHandle instance or an error
	f = Intrinsic::Create("");
	f.SetNote("Open a file in the given mode (r, r+, w, w+, a, or a+), returning a FileHandle.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("path", Value::Null);
	f.AddParam("mode", Value::make_string("r+"));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (ctx.GetArg(0).IsNull()) return NullPathError();
		String path = ctx.GetArg(0).ToString(nullptr);
		String mode = OptionalString(ctx.GetArg(1));
		if (mode == "") mode = "r+";
		if (!IsValidFileMode(mode)) return IntrinsicResult(ErrorTypes::FileError("open: invalid file mode: " + mode));
		Value hv = MakeFileHandle(path, mode);
		if (hv.IsNull()) return IntrinsicResult(ErrorTypes::FileError("open: could not open: " + path));
		Value instance = Value::make_map(4);
		instance.MapSet(Value::magicIsA, GetFileHandleClassMap());
		instance.MapSet("_handle", hv);
		return IntrinsicResult(instance);
	});
	_fmKeys.Add("open");

	// ── Global intrinsics ─────────────────────────────────────────────────

	f = Intrinsic::Create("file");
	f.SetNote("Return the file module: functions for working with files and directories.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetFileModuleMap());
	});

	f = Intrinsic::Create("FileHandle");
	f.SetNote("Return the FileHandle class, the type of open files returned by file.open.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetFileHandleClassMap());
	});

	f = Intrinsic::Create("RawData");
	f.SetNote("Return the RawData class, a buffer of binary data.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetRawDataClassMap());
	});
}
void ShellIntrinsics::AssertRawMode() {
	Keyboard::EnterRawMode();
}
Boolean ShellIntrinsics::KeyAvailableImpl() {
	AssertRawMode();
	return Keyboard::KeyAvailable();
}
Int32 ShellIntrinsics::KeyGetImpl(Boolean raw) {
	AssertRawMode();
	Int32 code;
	code = raw ? Keyboard::ReadKey() : Keyboard::ReadKeyTranslated();
	return code;
}
Value ShellIntrinsics::GetKeyModuleMap() {
	return _keyModule.Get();
}
Value ShellIntrinsics::BuildKeyModuleMap() {
	Value map = Value::make_map(8);
	for (Int32 i = 0; i < (Int32)_keyKeys.Count(); i++)
		map.MapSet(_keyKeys[i], Intrinsic::GetByIndex(_keyStart + i).GetFunc());
	map.MapSet("raw", Value::zero);
	return map;
}
void ShellIntrinsics::InitKeyIntrinsics() {
	Intrinsic f;
	_keyKeys =  List<String>::New();
	_keyStart = Intrinsic::Count();

	// available — true if a keystroke is waiting.
	f = Intrinsic::Create("");
	f.SetNote("Return 1 if a keystroke is waiting to be read, else 0.  Does not wait.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(Value::Truth(KeyAvailableImpl()));
	});
	_keyKeys.Add("available");

	// get — block for the next keystroke, return it as a one-char string.
	f = Intrinsic::Create("");
	f.SetNote("Wait for the next keystroke, and return it as a one-character string.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value modMap = GetKeyModuleMap();
		Value rawVal = Value::Null;
		modMap.TryGet(Value::make_string("raw"), &rawVal);
		Int32 code = KeyGetImpl(rawVal.BoolValue());
		// As with `input`, a Ctrl-C handled by the host stops the program.
		if (IOHelper::InterruptRequested()) {
			ctx.vm.Stop();
			return IntrinsicResult(Value::emptyString);
		}
		if (code <= 0) return IntrinsicResult(Value::emptyString);
		return IntrinsicResult(Value::string_from_code_point(code));
	});
	_keyKeys.Add("get");

	// global `key` intrinsic — return the module map.
	f = Intrinsic::Create("key");
	f.SetNote("Return the key module, for single-keystroke keyboard input.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetKeyModuleMap());
	});
}
Double ShellIntrinsics::_dateTimeEpoch = 0;
Double ShellIntrinsics::DateTimeEpoch() {
	if (_dateTimeEpoch == 0) {
		tm baseDate;
		memset(&baseDate, 0, sizeof(tm));
		baseDate.tm_year = 2000 - 1900;	// (because tm_year is years since 1900!)
		baseDate.tm_mon = 0;
		baseDate.tm_mday = 1;
		baseDate.tm_isdst = -1;	// (let mktime decide whether DST is in effect)
		_dateTimeEpoch = (double)mktime(&baseDate);
	}
	return _dateTimeEpoch;
}
Double ShellIntrinsics::NowSeconds() {
	time_t t;
	time(&t);
	return (double)t;
}
void ShellIntrinsics::InitDateIntrinsics() {
	Intrinsic f;

	// _dateVal(dateStr) — convert to a numeric MiniScript date value (seconds
	// since 2000-01-01 00:00:00 local time).  `dateStr` may be null (meaning
	// now), a number (returned unchanged, already a date value), or a string
	// (parsed via DateTimeUtils.ParseDate).
	f = Intrinsic::Create("_dateVal");
	f.SetNote("Convert a date string (or null for now) to a date value: seconds since 2000-01-01 local time.");
	f.AddParam("dateStr");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value date = ctx.GetArg(0);
		Double t;
		if (date.IsNull()) {
			t = NowSeconds();
		} else if (date.IsNumber()) {
			return IntrinsicResult(date);
		} else {
			if (!DateTimeUtils::TryParseDate(date.ToString(nullptr), &t)) {
				return IntrinsicResult(ErrorTypes::FormatError(StringUtils::Format("'{0}' is not a valid date", date.ToString(nullptr))));
			}
		}
		return IntrinsicResult(Value(t - DateTimeEpoch()));
	});

	// _dateStr(date, format) — format a date as a string.  `date` may be null
	// (meaning now), a number (a date value: seconds since 2000-01-01 local),
	// or a string (parsed as a date).  `format` is a .NET-style format string.
	f = Intrinsic::Create("_dateStr");
	f.SetNote("Format a date value (or date string, or null for now) as a string, using the given format.");
	f.AddParam("date");
	f.AddParam("format", Value::make_string("yyyy-MM-dd HH:mm:ss"));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value date = ctx.GetArg(0);
		Value format = ctx.GetArg(1);
		String formatStr;
		if (format.IsNull()) formatStr = "yyyy-MM-dd HH:mm:ss";
		else formatStr = format.ToString(nullptr);
		Double d;
		if (date.IsNull()) {
			d = NowSeconds();
		} else if (date.IsNumber()) {
			d = date.DoubleValue() + DateTimeEpoch();
		} else {
			if (!DateTimeUtils::TryParseDate(date.ToString(nullptr), &d)) {
				return IntrinsicResult(ErrorTypes::FormatError(StringUtils::Format("'{0}' is not a valid date", date.ToString(nullptr))));
			}
		}
		String formatted;
		if (!DateTimeUtils::TryFormatDate(d, formatStr, &formatted)) {
			return IntrinsicResult(ErrorTypes::FormatError(StringUtils::Format("'{0}' is not a valid date format", formatStr)));
		}
		return IntrinsicResult(Value::make_string(formatted));
	});
}
void ShellIntrinsics::Init() {
	GCManager::RegisterMarkCallback(ShellIntrinsics::MarkRoots, nullptr);
	CoreIntrinsics::RegisterInvalidateCallback(ShellIntrinsics::InvalidateCaches);
	_env = PerProgram::New(ShellIntrinsics::BuildEnvMap, "env");
	_fileModule = PerProgram::New(ShellIntrinsics::BuildFileModuleMap, "file");
	_fileHandleClass = PerProgram::New(ShellIntrinsics::BuildFileHandleClassMap, "FileHandle");
	_rawDataClass = PerProgram::New(ShellIntrinsics::BuildRawDataClassMap, "RawData");
	_keyModule = PerProgram::New(ShellIntrinsics::BuildKeyModuleMap, "key");
	InitFileIntrinsics();
	InitKeyIntrinsics();

	Intrinsic f;

	// exit(resultCode=0) — stop the VM and signal its host to exit.
	// The request is recorded on the VM, not in a static here: `exit` in a
	// child interpreter is that child's business, and must not shut down a
	// host that is merely running it.  See VM.ExitRequested.
	f = Intrinsic::Create("exit");
	f.SetNote("Stop the program, returning resultCode as the process exit status.");
	f.set_AffectsState(Boolean(true));
	f.AddParam("resultCode", Value::Null);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value resultCode = ctx.GetArg(0);
		Int32 code = 0;
		if (!resultCode.IsNull()) code = (Int32)resultCode.DoubleValue();
		ctx.vm.RequestExit(code);
		return IntrinsicResult::Null;
	});

	// shellArgs — return the command-line arguments following the script path.
	f = Intrinsic::Create("shellArgs");
	f.SetNote("Return a list of the command-line arguments, starting with the script path.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetShellArgs());
	});

	// env — return a map of all environment variables.
	// Mutations to this map are synced to the real process environment inside `exec`.
	f = Intrinsic::Create("env");
	f.SetNote("Return a map of environment variables; changes to it are passed on to commands run with exec.");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult(GetEnvMap());
	});

	// exec(cmd, timeout=30) — run a shell command, returning a map with:
	//   "output"  — stdout captured as a string
	//   "errors"  — stderr captured as a string
	//   "status"  — exit code as a number
	// If the command runs longer than `timeout` seconds, it is killed, and the
	// result has status 124 (as in MS1), whatever stdout and stderr were
	// collected before the timeout (C++ only; always "" in C#), and "Timed out"
	// appended to errors on its own line.
	// Uses the partialResult mechanism so the VM is not blocked while waiting.
	f = Intrinsic::Create("exec");
	f.SetNote("Run a shell command, returning a map with its output, errors, and status.  It is stopped after timeout seconds.");
	f.AddParam("cmd", Value::emptyString);
	f.AddParam("timeout", Value(30));
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Double now = ctx.vm.ElapsedTime();
		if (!partialResult.done) {
			return FinishExec(partialResult.result, now);
		}
		Value cmdArg = ctx.GetArg(0);
		String cmd = cmdArg.ToString(nullptr);
		Double timeout = ctx.GetArg(1).DoubleValue();
		Value envMap = _env.Peek(ctx);
		if (!envMap.IsNull()) {
			SyncEnvMap(envMap);
		}
		Value handle = BeginExec(cmd, now + timeout);
		if (handle.IsNull()) {
			return IntrinsicResult(ErrorTypes::RuntimeError(StringUtils::Format("exec: failed to start command: {0}", cmd)));
		}
		return FinishExec(handle, now);
	});

	InitDateIntrinsics();

	// import(libname) — load and run a MiniScript module, then store its locals
	// under the library name in the caller's scope.  Uses the partialResult
	// mechanism and ManuallyPushCall so the module runs inside the current VM.
	// Search path comes from the MS_IMPORT_PATH env var (see SplitImportPath);
	// defaults to kDefaultImportPath.
	f = Intrinsic::Create("import");
	f.SetNote("Load and run the named library module, storing its contents in a variable of the same name.");
	f.AddParam("libname", Value::emptyString);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (!partialResult.done) {
			// Phase 2: the module finished running.  Store its locals map
			// under the library name in the caller's scope, and also return
			// it as the result value (for the `foo = import("foo")` form).
			String lib = partialResult.result.AsCString();
			Value importedValues = ctx.vm.ManualCallResult;
			ctx.vm.SetVar(lib, importedValues);
			return IntrinsicResult(importedValues, Boolean(true));
		}
		// Phase 1: find, parse, compile, and push the module.
		Value libnameArg = ctx.GetArg(0);
		String libname = libnameArg.ToString(nullptr);
		if (libname.Length() == 0) {
			return IntrinsicResult(ErrorTypes::FileError("import: no library name given"));
		}
		// Determine the search path.
		Value pathVal;
		String searchPath;
		if (!GetEnvMap().TryGet(Value::make_string("MS_IMPORT_PATH"), &pathVal) || pathVal.IsNull()) {
			searchPath = kDefaultImportPath;	// (shouldn't happen; GetEnvMap seeds it)
		} else {
			searchPath = pathVal.AsCString();
		}
		List<String> libDirs = SplitImportPath(searchPath);
		// Find the module: its source file, its compiled form (.msc), or
		// both, in the first directory on the path that has either.
		String source = "";
		String sourceName = "";	// where it was found, *before* variable expansion
		String bytecodePath = "";
		Boolean hasSource = Boolean(false);
		Boolean found = Boolean(false);
		for (Int32 i = 0; i < libDirs.Count(); i++) {
			String dir = libDirs[i];
			if (dir.Length() == 0) dir = ".";
			else if (!dir.EndsWith("/") && !dir.EndsWith("\\")) dir += "/";
			String path = ExpandVariables(dir) + libname + ".ms";
			hasSource = IOHelper::FileExists(path);
			bytecodePath = CompiledScripts::BytecodePath(path);
			if (!hasSource && !IOHelper::FileExists(bytecodePath)) continue;
			if (hasSource) source = TryReadSource(path);
			sourceName = dir + libname + ".ms";
			found = Boolean(true);
			break;
		}
		if (!found) {
			return IntrinsicResult(ErrorTypes::FileError(StringUtils::Format("import: library not found: {0}", libname)));
		}
		// Use the compiled form if it can be used (see CompiledScripts);
		// otherwise parse and compile the module to its @main FuncDef.
		FuncDef moduleMain = nullptr;
		Value compileErr = Value::Null;
		List<FuncDef> loaded = CompiledScripts::TryLoad(bytecodePath, Boolean(true), sourceName, hasSource, source);
		if (!IsNull(loaded)) {
			moduleMain = loaded[0];
		} else if (hasSource) {
			moduleMain = Interpreter::CompileToFunc(source, sourceName, &compileErr);
		} else {
			return IntrinsicResult(ErrorTypes::FileError(StringUtils::Format("import: could not load {0}", bytecodePath)));
		}
		if (IsNull(moduleMain)) {
			// Return the error as our result: as a bare statement (the usual
			// form) the discarded value halts the program via ERRCHK, while
			// `x = import("foo")` lets the caller inspect it instead.  The
			// inner error knows where in the module it happened; our own
			// location (added by DescribeError) is the import site.
			if (!compileErr.IsNull()) {
				String where = ErrorTypes::ErrorLocation(compileErr);
				if (where == "") where = sourceName;
				return IntrinsicResult(ErrorTypes::CompilerError(StringUtils::Format(
					"in {0}: {1}", where, compileErr.Message()), compileErr));
			}
			return IntrinsicResult(Value::Null);   // empty module
		}
		// Push the module call; we will be re-invoked when it finishes.
		// moduleMain is the module's @main; nested functions are reachable
		// from its constant pool.
		ctx.vm.ManuallyPushCall(ctx.baseIndex, moduleMain);
		return IntrinsicResult(Value::make_string(libname), Boolean(false));
	});
}

} // end of namespace MiniScript
