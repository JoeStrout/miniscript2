// ShellIntrinsics.cs - Intrinsics specific to the command-line shell environment.
// These are not part of the core MiniScript language; they are registered by the
// host app (App.cs) at startup via ShellIntrinsics.Init().

using System;
using System.Collections.Generic;
// H: #include "value.h"
// H: #include "GCManager.g.h"
// H: #include <cstdio>
// CPP: #include "Intrinsic.g.h"
// CPP: #include "IntrinsicAPI.g.h"
// CPP: #include "VM.g.h"
// CPP: #include "Interpreter.g.h"
// CPP: #include "Parser.g.h"
// CPP: #include "CodeGenerator.g.h"
// CPP: #include "CodeEmitter.g.h"
// CPP: #include "AST.g.h"
// CPP: #include "FuncDef.g.h"
// CPP: #include "value_list.h"
// CPP: #include "value_map.h"
// CPP: #include "value_string.h"
// CPP: #include "StringUtils.g.h"
// CPP: #include "CS_value_util.h"
// CPP: #include "CoreIntrinsics.g.h"
// CPP: #include "PerProgram.g.h"
// CPP: #include "DateTimeUtils.g.h"
// CPP: #include "keyboard.h"
// CPP: #include "IOHelper.g.h"
// CPP: #include "CompiledScripts.g.h"
// CPP: #include "unicodeUtil.h"
// CPP: #include <cstdlib>
// CPP: #include <cstring>
// CPP: #include <cstdio>

/*** BEGIN CPP_ONLY ***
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
*** END CPP_ONLY ***/

namespace MiniScript {

// State of one `exec` subprocess job, stored in ShellIntrinsics._execJobs.
public struct ExecJob {
	public Boolean InUse;		// true from BeginExec until FinishExec returns the result
	public Double EndTime;		// VM elapsed time at which the job times out
	public String Output;		// captured stdout (C++ only; accumulated as it is read)
	public String Errors;		// captured stderr (C++ only; accumulated as it is read)
	//*** BEGIN CS_ONLY ***
	public System.Diagnostics.Process Proc;
	public System.Threading.Tasks.Task<String> OutTask;	// reads stdout to end
	public System.Threading.Tasks.Task<String> ErrTask;	// reads stderr to end
	//*** END CS_ONLY ***
	/*** BEGIN H_ONLY ***
	#ifdef _WIN32
	public: void* ProcHandle;	// HANDLE of the child process
	public: void* OutPipe;		// HANDLE: read end of child's stdout (null once closed)
	public: void* ErrPipe;		// HANDLE: read end of child's stderr (null once closed)
	#else
	public: int Pid;			// child process ID
	public: int OutFd;			// read end of child's stdout pipe (-1 once closed)
	public: int ErrFd;			// read end of child's stderr pipe (-1 once closed)
	#endif
	*** END H_ONLY ***/
}

public static class ShellIntrinsics {
	private static List<String> _shellArgStrings = null;
	private static Value _shellArgs = Value.Null;
	// `env`: each program's own map of environment variables (see PerProgram.cs).
	private static PerProgram _env = null;

	// Default import search path, used when MS_IMPORT_PATH is not already set in
	// the environment.  Variables are expanded at import time, not here.
	private const String kDefaultImportPath = "$MS_SCRIPT_DIR:$MS_SCRIPT_DIR/lib:$MS_EXE_DIR/lib";

	// exec state: one slot per job, indexed by the job handle.  A slot is freed
	// once FinishExec returns the job's result, and is then reused.
	private static List<ExecJob> _execJobs = null;

	// ── File module static fields ─────────────────────────────────────────────
	// Each program gets its own copy of these maps (see PerProgram.cs), so one
	// script's changes to `file`, `FileHandle` or `RawData` are not seen by others.
	private static PerProgram _fileModule = null;
	private static PerProgram _fileHandleClass = null;
	private static PerProgram _rawDataClass = null;
	private static Int32 _rdStart = -1, _fhStart = -1, _fmStart = -1;
	private static List<String> _rdKeys = null;
	private static List<String> _fhKeys = null;
	private static List<String> _fmKeys = null;

	// ── Key module static fields ──────────────────────────────────────────────
	private static PerProgram _keyModule = null;
	private static Int32 _keyStart = -1;
	private static List<String> _keyKeys = null;

	// Platform-specific wrapper types for FileHandle and RawData.
	//*** BEGIN CS_ONLY ***
	private class CsFileHandle {
		public System.IO.FileStream Stream;
		public Boolean Appending;	// true if every write goes to the end of the file
	}
	private class CsRawBuf {
		public byte[] Bytes;
		public Int32 Length { get { return Bytes != null ? Bytes.Length : 0; } }
	}
	//*** END CS_ONLY ***
	/*** BEGIN CPP_ONLY ***
	struct CppFileHandle {
		FILE* f;
		bool readable;		// false if opened in a write-only mode
		bool appending;		// true if every write goes to the end of the file
	};
	struct CppRawBuf    { uint8_t* bytes; int length; };
	*** END CPP_ONLY ***/

	// Remember the shell arguments: everything in args from startIdx on.
	// Call this from App.MainProgram after parsing command-line options.
	// We keep the plain strings, because the Value list built from them is a
	// GC object that gets swept whenever the intrinsic caches are invalidated;
	// GetShellArgs rebuilds it on demand (as GetEnvMap does for `env`).
	public static void SetShellArgs(List<String> args, Int32 startIdx) {
		_shellArgStrings = new List<String>();
		for (Int32 i = startIdx; i < args.Count; i++) {
			_shellArgStrings.Add(args[i]);
		}
		_shellArgs = Value.Null;
	}

	// Build and cache the shell-argument list.
	private static Value GetShellArgs() {
		if (!_shellArgs.IsNull()) return _shellArgs;
		Int32 count = (_shellArgStrings == null ? 0 : _shellArgStrings.Count);
		_shellArgs = Value.make_list(count);
		for (Int32 i = 0; i < count; i++) {
			_shellArgs.Push(Value.make_string(_shellArgStrings[i]));
		}
		_shellArgs.Freeze();
		return _shellArgs;
	}

	// The running program's environment-variable map, built on first use.
	private static Value GetEnvMap() {
		return _env.Get();
	}

	// Build a fresh environment-variable map: a snapshot of the process
	// environment, as it is when a program first uses `env`.  The program's
	// changes to it reach the real environment only when it calls `exec`
	// (see SyncEnvMap).
	// C# reads System.Environment; C++ reads the POSIX environ array.
	private static Value BuildEnvMap() {
		Value envMap = Value.make_map(64);
		//*** BEGIN CS_ONLY ***
		System.Collections.IDictionary envVars = System.Environment.GetEnvironmentVariables();
		foreach (System.Collections.DictionaryEntry entry in envVars) {
			String k = entry.Key as String;
			String v = entry.Value as String;
			if (k != null && v != null) {
				envMap.MapSet(k, v);
			}
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		for (char **current = environ; *current; current++) {
			char* eqPos = strchr(*current, '=');
			if (!eqPos) continue;
			String varName(*current, (size_t)(eqPos - *current));
			String valueStr(eqPos + 1);
			envMap.MapSet(Value::make_string(varName), Value::make_string(valueStr));
		}
		*** END CPP_ONLY ***/
		// Seed the default import search path, unless the user already set
		// MS_IMPORT_PATH in the environment.  Seeding it into the map (rather
		// than defaulting at import time) lets scripts read and extend it, e.g.
		// env.MS_IMPORT_PATH = env.MS_IMPORT_PATH + ":" + myDir.
		Value importPathKey = Value.make_string("MS_IMPORT_PATH");
		Value existing;
		if (!envMap.TryGet(importPathKey, out existing) || existing.IsNull()) {
			envMap.MapSet(importPathKey, Value.make_string(kDefaultImportPath));
		}
		return envMap;
	}

	// GC root callback — keep our cached Values alive.  (The module and env
	// maps are PerProgram values, kept alive by each program's namespace.)
	public static void MarkRoots(object userData) {
		GCManager.Mark(_shellArgs);
	}

	// Drop cached values so they are rebuilt on next use.
	public static void InvalidateCaches() {
		_shellArgs = Value.Null;
	}

	// Push all entries in a program's env map to the real process environment.
	// Only called when the program has built one (i.e., has accessed `env`).
	private static void SyncEnvMap(Value envMap) {
		MapIterator iter = envMap.Iterator();
		// CPP: Value iterKey, iterVal;
		while (Value.map_iterator_next(ref iter)) { // CPP: while (map_iterator_next(&iter, &iterKey, &iterVal)) {
			String key = iter.Key.AsCString(); // CPP: String key = iterKey.AsCString();
			String val = iter.Val.AsCString(); // CPP: String val = iterVal.AsCString();
			//*** BEGIN CS_ONLY ***
			System.Environment.SetEnvironmentVariable(key, val);
			//*** END CS_ONLY ***
			/*** BEGIN CPP_ONLY ***
			#ifdef _WIN32
				_putenv_s(key.c_str(), val.c_str());
			#else
				setenv(key.c_str(), val.c_str(), 1);
			#endif
			*** END CPP_ONLY ***/
		}
	}

	// Store a newly started job in a free slot of _execJobs (adding a slot if
	// none is free), and return its index, which serves as the job handle.
	private static Int32 StoreExecJob(ExecJob job) {
		if (_execJobs == null) _execJobs = new List<ExecJob>();
		for (Int32 i = 0; i < _execJobs.Count; i++) {
			if (!_execJobs[i].InUse) {
				_execJobs[i] = job;
				return i;
			}
		}
		_execJobs.Add(job);
		return _execJobs.Count - 1;
	}

	// Launch a shell subprocess, capturing its stdout and stderr, and return a
	// job-index handle (as a double Value), or null if it could not be started.
	// The job times out when the VM's elapsed time reaches endTime.
	private static Value BeginExec(String cmd, Double endTime) {
		ExecJob job;
		job.InUse = true;
		job.EndTime = endTime;
		job.Output = "";
		job.Errors = "";
		//*** BEGIN CS_ONLY ***
		System.Diagnostics.ProcessStartInfo psi;
		Boolean isWindows = System.Runtime.InteropServices.RuntimeInformation.IsOSPlatform(
			System.Runtime.InteropServices.OSPlatform.Windows);
		if (isWindows) {
			psi = new System.Diagnostics.ProcessStartInfo("cmd.exe", "/c " + cmd);
		} else {
			// Pass -c and cmd as separate arguments, so cmd reaches the shell intact.
			psi = new System.Diagnostics.ProcessStartInfo("/bin/sh");
			psi.ArgumentList.Add("-c");
			psi.ArgumentList.Add(cmd);
		}
		psi.RedirectStandardOutput = true;
		psi.RedirectStandardError = true;
		psi.UseShellExecute = false;
		psi.CreateNoWindow = true;
		try { job.Proc = System.Diagnostics.Process.Start(psi); }
		catch (Exception) { return Value.Null; }
		if (job.Proc == null) return Value.Null;
		// Read stdout and stderr asynchronously to prevent pipe-buffer deadlock.
		job.OutTask = job.Proc.StandardOutput.ReadToEndAsync();
		job.ErrTask = job.Proc.StandardError.ReadToEndAsync();
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
		return new Value(StoreExecJob(job));
	}

	// Poll the job identified by `handle`, at VM elapsed time `now`.  Reads any
	// available output without blocking.  Returns done=true with the result map
	// when the subprocess has exited or timed out (freeing the job's slot), or
	// done=false with the same handle so the VM will call us again.
	private static IntrinsicResult FinishExec(Value handle, Double now) {
		Int32 idx = (Int32)handle.DoubleValue();
		String output = "";
		String errors = "";
		Int32 status = 0;
		Boolean timedOut = false;
		//*** BEGIN CS_ONLY ***
		ExecJob job = _execJobs[idx];
		if (job.OutTask.IsCompleted && job.ErrTask.IsCompleted) {
			job.Proc.WaitForExit();
			output = job.OutTask.Result;
			errors = job.ErrTask.Result;
			status = job.Proc.ExitCode;
		} else if (now < job.EndTime) {
			return new IntrinsicResult(handle, false);
		} else {
			try { job.Proc.Kill(true); } catch (Exception) { }
			timedOut = true;
		}
		job.Proc.Dispose();
		job.Proc = null;
		job.OutTask = null;
		job.ErrTask = null;
		job.InUse = false;		// free the slot for reuse
		_execJobs[idx] = job;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
		if (timedOut) {
			// As in MS1, report "Timed out" and the status used by `timeout`.  Unlike
			// MS1, keep whatever stdout and stderr were collected before the timeout,
			// appending "Timed out" on its own line (C++ only; C# reads the streams
			// to end in one go, so it has nothing to keep).
			if (errors.Length > 0 && !errors.EndsWith("\n")) errors = errors + "\n";
			errors = errors + "Timed out";
			status = 124;
		}
		// Trim one trailing \n or \r\n from output and errors (matching MS1 behavior).
		if (output.EndsWith("\r\n")) output = output.Substring(0, output.Length - 2);
		else if (output.EndsWith("\n")) output = output.Substring(0, output.Length - 1);
		if (errors.EndsWith("\r\n")) errors = errors.Substring(0, errors.Length - 2);
		else if (errors.EndsWith("\n")) errors = errors.Substring(0, errors.Length - 1);
		Value result = Value.make_map(3);
		result.MapSet("output", output);
		result.MapSet("errors", errors);
		result.MapSet("status", new Value(status));
		return new IntrinsicResult(result, true);
	}

	// Split a string on a single-character (string) delimiter, returning all parts
	// (empty parts are skipped).
	private static List<String> SplitOn(String s, String delim) {
		List<String> result = new List<String>();
		String remaining = s;
		while (remaining.Length > 0) {
			Int32 pos = remaining.IndexOf(delim);
			if (pos < 0) {
				result.Add(remaining);
				remaining = "";
			} else {
				if (pos > 0) result.Add(remaining.Substring(0, pos));
				remaining = remaining.Substring(pos + delim.Length);
			}
		}
		return result;
	}

	// Split MS_IMPORT_PATH into its entries (empty entries are skipped).  Both
	// ';' and ':' separate entries on all platforms, except that a ':' forming a
	// Windows drive letter (the second character of an entry, as in "C:\lib") is
	// part of the path rather than a separator.
	private static List<String> SplitImportPath(String s) {
		List<String> result = new List<String>();
		Int32 entryStart = 0;
		Int32 i = 0;
		while (i <= s.Length) {
			Boolean atEnd = (i == s.Length);
			Boolean isSep = false;
			if (!atEnd) {
				Char c = s[i];
				if (c == ';') {
					isSep = true;
				} else if (c == ':') {
					// A drive letter is a single letter at the start of the entry,
					// followed by ':' and then a path separator.
					Char d = s[entryStart];
					Boolean isLetter = (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z');
					Boolean driveLetter = (i == entryStart + 1) && isLetter
						&& (i + 1 < s.Length) && (s[i + 1] == '/' || s[i + 1] == '\\');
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

	// Expand shell variable references ($VAR, ${VAR}) in a path string,
	// looking up values in the cached env map.
	private static String ExpandVariables(String path) {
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
			if (envMap.TryGet(Value.make_string(varName), out varVal)) repl = varVal.AsCString();
			path = path.Substring(0, p0) + repl + path.Substring(p1 + 1);
			p0 = path.IndexOf("${");
		}
		// Handle $VAR form (name = alphanumerics + underscore)
		p0 = path.IndexOf("$");
		while (p0 >= 0 && p0 < path.Length - 1) {
			Int32 p1 = p0 + 1;
			while (p1 < path.Length) {
				Int32 code = (Int32)path[p1]; // CPP: Int32 code = (Int32)(unsigned char)path.AtB(p1);
				if (!((code >= (Int32)'A' && code <= (Int32)'Z') || (code >= (Int32)'a' && code <= (Int32)'z')
						|| (code >= (Int32)'0' && code <= (Int32)'9') || code == (Int32)'_')) break;
				p1++;
			}
			if (p1 > p0 + 1) {
				varName = path.Substring(p0 + 1, p1 - p0 - 1);
				String repl = "";
				if (envMap.TryGet(Value.make_string(varName), out varVal)) repl = varVal.AsCString();
				path = path.Substring(0, p0) + repl + path.Substring(p1);
				p0 = path.IndexOf("$");
			} else {
				break;  // lone $ with no valid name; stop
			}
		}
		return path;
	}

	// Try to read a source file. Returns the file contents if the file exists,
	// or null (empty string in C++) if it does not.  Used by the import intrinsic.
	private static String TryReadSource(String path) {
		//*** BEGIN CS_ONLY ***
		if (!System.IO.File.Exists(path)) return null;
		return System.IO.File.ReadAllText(path);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		FILE* handle = fopen(path.c_str(), "r");
		if (!handle) return String("");
		std::string result;
		char buf[4096];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), handle)) > 0) result.append(buf, n);
		fclose(handle);
		return String(result.data(), result.size());
		*** END CPP_ONLY ***/
	}

	// ── GCHandle finalizers ───────────────────────────────────────────────────

	private static void FileHandleFinalizer(object userData) {
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = userData as CsFileHandle;
		if (h != null && h.Stream != null) {
			try { h.Stream.Close(); } catch (Exception) {}
			h.Stream = null;
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)userData;
		if (h) { if (h->f) fclose(h->f); delete h; }
		*** END CPP_ONLY ***/
	}

	private static void RawBufFinalizer(object userData) {
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)userData;
		if (b) { free(b->bytes); delete b; }
		*** END CPP_ONLY ***/
		// C#: byte[] is managed; nothing explicit needed.
	}

	// ── CS-only buffer-access helpers ────────────────────────────────────────
	//*** BEGIN CS_ONLY ***
	private static CsFileHandle GetCsFileHandle(Value handleVal) {
		if (!handleVal.IsHandle()) return null;
		GCHandle slot = GCManager.GetHandle(handleVal);
		return slot.UserData as CsFileHandle;
	}
	private static CsRawBuf GetCsRawBuf(Value handleVal) {
		if (!handleVal.IsHandle()) return null;
		GCHandle slot = GCManager.GetHandle(handleVal);
		return slot.UserData as CsRawBuf;
	}
	//*** END CS_ONLY ***

	// ── RawData buffer helpers ────────────────────────────────────────────────

	// Allocate a GCHandle wrapping a zero-filled buffer of `size` bytes.
	private static Value AllocRawBuf(Int32 size) {
		//*** BEGIN CS_ONLY ***
		CsRawBuf buf = new CsRawBuf();
		buf.Bytes = size > 0 ? new byte[size] : null;
		return GCManager.NewHandle(buf, RawBufFinalizer, size);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* buf = new CppRawBuf();
		buf->bytes = size > 0 ? (uint8_t*)calloc(size, 1) : nullptr;
		buf->length = size;
		return GCManager::NewHandle(buf, RawBufFinalizer, size);
		*** END CPP_ONLY ***/
	}

	// Return the byte length of the buffer in `handleVal`, or -1 if invalid.
	private static Int32 GetRawBufLen(Value handleVal) {
		if (!handleVal.IsHandle()) return -1;
		//*** BEGIN CS_ONLY ***
		CsRawBuf buf = GetCsRawBuf(handleVal);
		return buf != null ? buf.Length : -1;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		// Check the finalizer, so that some other kind of handle (such as a
		// FileHandle's) is never mistaken for a RawData buffer.
		if (GCManager::GetHandle(handleVal).Callback != RawBufFinalizer) return -1;
		CppRawBuf* buf = (CppRawBuf*)GCManager::GetHandle(handleVal).UserData;
		return buf ? buf->length : -1;
		*** END CPP_ONLY ***/
	}

	// Return true if `v` is a RawData object: a map with the RawData class in
	// its __isa chain.  (Used to tell a bare `new RawData`, which has no buffer
	// yet, from some other map that merely lacks a _handle.)
	private static Boolean IsRawData(Value v) {
		Value rawDataClass = GetRawDataClassMap();
		Value cur = v;
		for (Int32 depth = 0; depth < 256; depth++) {
			Value next = Value.Null;
			if (!cur.TryGet(Value.magicIsA, out next)) return false;
			if (next.RefEquals(rawDataClass)) return true;
			cur = next;
		}
		return false;
	}

	// Copy `count` bytes from offset `srcOff` of the buffer in `srcHandle` to
	// offset `destOff` of the buffer in `destHandle`.  The caller has already
	// checked that both ranges lie within their buffers.  The two may be the
	// same buffer, with the ranges overlapping in any way: the result is as if
	// the source bytes were first copied somewhere else.
	private static void RawCopy(Value srcHandle, Int32 srcOff, Value destHandle, Int32 destOff, Int32 count) {
		if (count <= 0) return;
		//*** BEGIN CS_ONLY ***
		CsRawBuf sb = GetCsRawBuf(srcHandle);
		CsRawBuf db = GetCsRawBuf(destHandle);
		if (sb == null || sb.Bytes == null || db == null || db.Bytes == null) return;
		System.Array.Copy(sb.Bytes, srcOff, db.Bytes, destOff, count);	// handles overlap
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* sb = (CppRawBuf*)GCManager::GetHandle(srcHandle).UserData;
		CppRawBuf* db = (CppRawBuf*)GCManager::GetHandle(destHandle).UserData;
		if (!sb || !sb->bytes || !db || !db->bytes) return;
		memmove(db->bytes + destOff, sb->bytes + srcOff, count);	// handles overlap
		*** END CPP_ONLY ***/
	}

	// Allocate new buffer of `newSize` bytes, copy old data, update self._handle.
	private static void ResizeRawBuf(Value self, Int32 newSize) {
		Value oldHandle = Value.Null;
		self.TryGet(Value.make_string("_handle"), out oldHandle);
		Value newHandle = AllocRawBuf(newSize);
		if (newHandle.IsNull()) return;
		// Copy up to min(old, new) bytes from old buffer to new one.
		if (!oldHandle.IsNull() && oldHandle.IsHandle()) {
			Int32 oldLen = GetRawBufLen(oldHandle);
			if (oldLen > 0 && newSize > 0) {
				Int32 copyLen = oldLen < newSize ? oldLen : newSize;
				//*** BEGIN CS_ONLY ***
				CsRawBuf ob = GetCsRawBuf(oldHandle);
				CsRawBuf nb = GetCsRawBuf(newHandle);
				if (ob != null && ob.Bytes != null && nb != null && nb.Bytes != null)
					System.Array.Copy(ob.Bytes, nb.Bytes, copyLen);
				//*** END CS_ONLY ***
				/*** BEGIN CPP_ONLY ***
				CppRawBuf* ob = (CppRawBuf*)GCManager::GetHandle(oldHandle).UserData;
				CppRawBuf* nb = (CppRawBuf*)GCManager::GetHandle(newHandle).UserData;
				if (ob && ob->bytes && nb && nb->bytes) memcpy(nb->bytes, ob->bytes, copyLen);
				*** END CPP_ONLY ***/
			}
		}
		self.MapSet("_handle", newHandle);
	}

	// Resize a RawData to the size given by a script (via `resize` or `len=`),
	// returning null, or an error value if that is not a valid size.
	private static Value ResizeRawData(Value self, Value newSize) {
		if (!newSize.IsNumber()) return ErrorTypes.TypeError("number", newSize);
		Double size = newSize.DoubleValue();
		if (!(size >= 0)) return ErrorTypes.RuntimeError("size must be >= 0");	// (catches NaN too)
		if (size > 2147483647.0) return ErrorTypes.RuntimeError("size is too large");
		ResizeRawBuf(self, (Int32)size);
		return Value.Null;
	}

	// Create a new RawData instance map backed by `handleVal`.
	private static Value NewRawDataInstance(Value handleVal) {
		Value instance = Value.make_map(4);
		instance.MapSet(Value.magicIsA, GetRawDataClassMap());
		instance.MapSet("_handle", handleVal);
		instance.MapSet("littleEndian", Value.one);
		return instance;
	}

	// ── RawData typed accessors ───────────────────────────────────────────────
	// Each getter returns -1 (or 0.0) on invalid handle/offset.
	// Each setter silently no-ops on invalid inputs.

	private static Int32 RawGetByte(Value h, Int32 off) {
		if (!h.IsHandle()) return -1;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		return (b != null && b.Bytes != null) ? (Int32)(Byte)b.Bytes[off] : -1;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		return (b && b->bytes) ? (Int32)(Byte)b->bytes[off] : -1;
		*** END CPP_ONLY ***/
	}
	private static void RawSetByte(Value h, Int32 off, Int32 val) {
		if (!h.IsHandle()) return;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b != null && b.Bytes != null) b.Bytes[off] = (byte)val;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (b && b->bytes) b->bytes[off] = (uint8_t)val;
		*** END CPP_ONLY ***/
	}
	private static Int32 RawGetSByte(Value h, Int32 off) {
		if (!h.IsHandle()) return -1;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		return (b != null && b.Bytes != null) ? (Int32)(SByte)b.Bytes[off] : -1;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		return (b && b->bytes) ? (Int32)(int8_t)b->bytes[off] : -1;
		*** END CPP_ONLY ***/
	}
	private static void RawSetSByte(Value h, Int32 off, Int32 val) {
		if (!h.IsHandle()) return;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b != null && b.Bytes != null) b.Bytes[off] = (byte)(SByte)val;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (b && b->bytes) b->bytes[off] = (uint8_t)(int8_t)val;
		*** END CPP_ONLY ***/
	}
	private static Int32 RawGetU16(Value h, Int32 off, Boolean le) {
		if (!h.IsHandle()) return -1;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return -1;
		UInt16 v = le ? (UInt16)((UInt16)b.Bytes[off] | ((UInt16)b.Bytes[off+1] << 8))
		              : (UInt16)(((UInt16)b.Bytes[off] << 8) | (UInt16)b.Bytes[off+1]);
		return (Int32)v;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes) return -1;
		UInt16 v = le ? ((UInt16)b->bytes[off] | ((UInt16)b->bytes[off+1] << 8))
		              : (((UInt16)b->bytes[off] << 8) | (UInt16)b->bytes[off+1]);
		return (Int32)v;
		*** END CPP_ONLY ***/
	}
	private static void RawSetU16(Value h, Int32 off, Int32 val, Boolean le) {
		if (!h.IsHandle()) return;
		UInt16 v = (UInt16)val;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return;
		if (le) { b.Bytes[off] = (byte)(v & 0xFF); b.Bytes[off+1] = (byte)(v >> 8); }
		else    { b.Bytes[off] = (byte)(v >> 8);   b.Bytes[off+1] = (byte)(v & 0xFF); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes) return;
		if (le) { b->bytes[off] = (uint8_t)(v & 0xFF); b->bytes[off+1] = (uint8_t)(v >> 8); }
		else    { b->bytes[off] = (uint8_t)(v >> 8);   b->bytes[off+1] = (uint8_t)(v & 0xFF); }
		*** END CPP_ONLY ***/
	}
	private static Int32 RawGetI16(Value h, Int32 off, Boolean le) {
		return (Int32)(Int16)RawGetU16(h, off, le);
	}
	private static void RawSetI16(Value h, Int32 off, Int32 val, Boolean le) {
		RawSetU16(h, off, (Int32)(UInt16)(Int16)val, le);
	}
	private static Double RawGetU32(Value h, Int32 off, Boolean le) {
		if (!h.IsHandle()) return 0.0;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return 0.0;
		UInt32 v = le
			? ((UInt32)b.Bytes[off] | ((UInt32)b.Bytes[off+1]<<8) | ((UInt32)b.Bytes[off+2]<<16) | ((UInt32)b.Bytes[off+3]<<24))
			: (((UInt32)b.Bytes[off]<<24) | ((UInt32)b.Bytes[off+1]<<16) | ((UInt32)b.Bytes[off+2]<<8) | (UInt32)b.Bytes[off+3]);
		return (Double)v;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes) return 0.0;
		UInt32 v = le
			? ((UInt32)b->bytes[off] | ((UInt32)b->bytes[off+1]<<8) | ((UInt32)b->bytes[off+2]<<16) | ((UInt32)b->bytes[off+3]<<24))
			: (((UInt32)b->bytes[off]<<24) | ((UInt32)b->bytes[off+1]<<16) | ((UInt32)b->bytes[off+2]<<8) | (UInt32)b->bytes[off+3]);
		return (Double)v;
		*** END CPP_ONLY ***/
	}
	private static void RawSetU32(Value h, Int32 off, Double dval, Boolean le) {
		if (!h.IsHandle()) return;
		UInt32 v = (UInt32)dval;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return;
		if (le) {
			b.Bytes[off]=(byte)(v&0xFF);
			b.Bytes[off+1]=(byte)((v>>8)&0xFF);
			b.Bytes[off+2]=(byte)((v>>16)&0xFF);
			b.Bytes[off+3]=(byte)(v>>24);
		} else {
			b.Bytes[off]=(byte)(v>>24);
			b.Bytes[off+1]=(byte)((v>>16)&0xFF);
			b.Bytes[off+2]=(byte)((v>>8)&0xFF);
			b.Bytes[off+3]=(byte)(v&0xFF);
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes) return;
		if (le) {
			b->bytes[off]=(uint8_t)(v&0xFF); b->bytes[off+1]=(uint8_t)((v>>8)&0xFF);
			b->bytes[off+2]=(uint8_t)((v>>16)&0xFF); b->bytes[off+3]=(uint8_t)(v>>24);
		} else {
			b->bytes[off]=(uint8_t)(v>>24); b->bytes[off+1]=(uint8_t)((v>>16)&0xFF);
			b->bytes[off+2]=(uint8_t)((v>>8)&0xFF); b->bytes[off+3]=(uint8_t)(v&0xFF);
		}
		*** END CPP_ONLY ***/
	}
	private static Int32 RawGetI32(Value h, Int32 off, Boolean le) {
		return (Int32)(UInt32)RawGetU32(h, off, le);
	}
	private static void RawSetI32(Value h, Int32 off, Int32 val, Boolean le) {
		RawSetU32(h, off, (Double)(UInt32)val, le);
	}
	private static Double RawGetF32(Value h, Int32 off, Boolean le) {
		//*** BEGIN CS_ONLY ***
		Int32 bits = RawGetI32(h, off, le);
		return (Double)BitConverter.Int32BitsToSingle(bits);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		UInt32 bits = (UInt32)RawGetU32(h, off, le);
		Single fval;
		memcpy(&fval, &bits, sizeof(Single));
		return (Double)fval;
		*** END CPP_ONLY ***/
	}
	private static void RawSetF32(Value h, Int32 off, Double dval, Boolean le) {
		//*** BEGIN CS_ONLY ***
		Int32 bits = BitConverter.SingleToInt32Bits((Single)dval);
		RawSetI32(h, off, bits, le);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		Single fval = (Single)dval;
		UInt32 bits;
		memcpy(&bits, &fval, sizeof(Single));
		RawSetU32(h, off, (Double)bits, le);
		*** END CPP_ONLY ***/
	}
	private static Double RawGetF64(Value h, Int32 off, Boolean le) {
		if (!h.IsHandle()) return 0.0;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return 0.0;
		Int64 bits = le
			? ((Int64)b.Bytes[off] | ((Int64)b.Bytes[off+1]<<8) | ((Int64)b.Bytes[off+2]<<16) | ((Int64)b.Bytes[off+3]<<24)
			   | ((Int64)b.Bytes[off+4]<<32) | ((Int64)b.Bytes[off+5]<<40) | ((Int64)b.Bytes[off+6]<<48) | ((Int64)b.Bytes[off+7]<<56))
			: (((Int64)b.Bytes[off]<<56) | ((Int64)b.Bytes[off+1]<<48) | ((Int64)b.Bytes[off+2]<<40) | ((Int64)b.Bytes[off+3]<<32)
			   | ((Int64)b.Bytes[off+4]<<24) | ((Int64)b.Bytes[off+5]<<16) | ((Int64)b.Bytes[off+6]<<8) | (Int64)b.Bytes[off+7]);
		return BitConverter.Int64BitsToDouble(bits);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}
	private static void RawSetF64(Value h, Int32 off, Double dval, Boolean le) {
		if (!h.IsHandle()) return;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return;
		Int64 bits = BitConverter.DoubleToInt64Bits(dval);
		if (le) {
			for (Int32 i = 0; i < 8; i++) b.Bytes[off+i] = (byte)(bits >> (i*8));
		} else {
			for (Int32 i = 0; i < 8; i++) b.Bytes[off+i] = (byte)(bits >> (56 - i*8));
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes) return;
		UInt64 bits;
		memcpy(&bits, &dval, sizeof(Double));
		if (le) {
			for (int i = 0; i < 8; i++) b->bytes[off+i] = (uint8_t)(bits >> (i*8));
		} else {
			for (int i = 0; i < 8; i++) b->bytes[off+i] = (uint8_t)(bits >> (56 - i*8));
		}
		*** END CPP_ONLY ***/
	}
	private static String RawGetUTF8(Value h, Int32 off, Int32 byteCount) {
		if (!h.IsHandle()) return "";
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null) return "";
		if (off < 0) return "";
		if (byteCount < 0) byteCount = b.Length - off;
		if (off + byteCount > b.Length) byteCount = b.Length - off;
		// Trim at null terminator.
		for (Int32 i = 0; i < byteCount; i++) {
			if (b.Bytes[off + i] == 0) { byteCount = i; break; }
		}
		return System.Text.Encoding.UTF8.GetString(b.Bytes, off, byteCount);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes || off < 0) return String("");
		if (byteCount < 0) byteCount = b->length - off;
		if (off + byteCount > b->length) byteCount = b->length - off;
		Int32 actual = 0;
		while (actual < byteCount && b->bytes[off + actual] != 0) actual++;
		return String((const char*)(b->bytes + off), actual);
		*** END CPP_ONLY ***/
	}
	private static Int32 RawSetUTF8(Value h, Int32 off, String val) {
		if (!h.IsHandle()) return 0;
		//*** BEGIN CS_ONLY ***
		CsRawBuf b = GetCsRawBuf(h);
		if (b == null || b.Bytes == null || off < 0) return 0;
		byte[] encoded = System.Text.Encoding.UTF8.GetBytes(val);
		Int32 copyLen = encoded.Length < b.Length - off ? encoded.Length : b.Length - off;
		if (copyLen < 0) copyLen = 0;
		System.Array.Copy(encoded, 0, b.Bytes, off, copyLen);
		return copyLen;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppRawBuf* b = (CppRawBuf*)GCManager::GetHandle(h).UserData;
		if (!b || !b->bytes || off < 0) return 0;
		Int32 copyLen = (Int32)val.LengthB();	// byte count, to match C# UTF-8 encoding
		if (off + copyLen > b->length) copyLen = b->length - off;
		if (copyLen < 0) copyLen = 0;
		if (copyLen > 0) memcpy(b->bytes + off, val.c_str(), copyLen);
		return copyLen;
		*** END CPP_ONLY ***/
	}

	// ── FileHandle helpers ────────────────────────────────────────────────────

	// Return true if `mode` is one that MakeFileHandle supports.
	private static Boolean IsValidFileMode(String mode) {
		return mode == "r" || mode == "r+" || mode == "rw+"
			|| mode == "w" || mode == "w+" || mode == "a" || mode == "a+";
	}

	// Open a file and return a GCHandle value wrapping the native file handle.
	// Returns Value.Null on failure.  The mode must be a valid one.  Note that
	// "r+" (like its synonym "rw+") creates the file if needed, unlike in C.
	private static Value MakeFileHandle(String path, String mode) {
		//*** BEGIN CS_ONLY ***
		System.IO.FileMode fileMode = System.IO.FileMode.OpenOrCreate;
		if (mode == "r") fileMode = System.IO.FileMode.Open;
		else if (mode == "w" || mode == "w+") fileMode = System.IO.FileMode.Create;
		System.IO.FileAccess access = System.IO.FileAccess.ReadWrite;
		if (mode == "r") access = System.IO.FileAccess.Read;
		else if (mode == "w" || mode == "a") access = System.IO.FileAccess.Write;
		CsFileHandle wrapper = new CsFileHandle();
		wrapper.Appending = (mode == "a" || mode == "a+");
		try {
			wrapper.Stream = new System.IO.FileStream(path, fileMode, access);
			if (wrapper.Appending && wrapper.Stream.CanSeek) wrapper.Stream.Seek(0, System.IO.SeekOrigin.End);
		} catch (Exception) { return Value.Null; }
		return GCManager.NewHandle(wrapper, FileHandleFinalizer);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	// Close the file and mark the handle as closed (set Stream/f to null).
	private static void CloseFileHandle(Value handleVal) {
		if (!handleVal.IsHandle()) return;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		if (h != null && h.Stream != null) {
			try { h.Stream.Close(); } catch (Exception) {}
			h.Stream = null;
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
		if (h && h->f) { fclose(h->f); h->f = nullptr; }
		*** END CPP_ONLY ***/
	}

	private static Boolean IsFileHandleOpen(Value handleVal) {
		if (!handleVal.IsHandle()) return false;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		return h != null && h.Stream != null;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
		return h != nullptr && h->f != nullptr;
		*** END CPP_ONLY ***/
	}

	// Return true if the file is open in a mode that allows reading.
	private static Boolean IsFileReadable(Value handleVal) {
		if (!IsFileHandleOpen(handleVal)) return false;
		//*** BEGIN CS_ONLY ***
		return GetCsFileHandle(handleVal).Stream.CanRead;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return ((CppFileHandle*)GCManager::GetHandle(handleVal).UserData)->readable;
		*** END CPP_ONLY ***/
	}

	private static Int32 WriteToFile(Value handleVal, String data) {
		if (!handleVal.IsHandle()) return 0;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		if (h == null || h.Stream == null || !h.Stream.CanWrite) return 0;
		if (h.Appending && h.Stream.CanSeek) h.Stream.Seek(0, System.IO.SeekOrigin.End);
		byte[] bytes = System.Text.Encoding.UTF8.GetBytes(data);
		h.Stream.Write(bytes, 0, bytes.Length);
		return bytes.Length;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
		if (!h || !h->f) return 0;
		// C requires a seek when switching from reading to writing.  In "a+" mode
		// writes always go to the end, so go there explicitly.
		if (h->appending && h->readable) fseek(h->f, 0, SEEK_END);
		return (Int32)fwrite(data.c_str(), 1, data.LengthB(), h->f);	// byte count, to match C# UTF-8 encoding
		*** END CPP_ONLY ***/
	}

	//*** BEGIN CS_ONLY ***
	// Expected length of a UTF-8 sequence, given its first byte.  Continuation
	// bytes and invalid lead bytes count as 1 (each decodes to one U+FFFD).
	// (C++ uses UTF8SequenceLength in unicodeUtil.h.)
	private static Int32 Utf8SeqLen(Int32 b) {
		if (b < 0xC0) return 1;
		if (b < 0xE0) return 2;
		if (b < 0xF0) return 3;
		if (b < 0xF8) return 4;
		return 1;
	}
	//*** END CS_ONLY ***

	// Read up to `charCount` characters (Unicode code points), or all remaining
	// if < 0.  Returns string; invalid UTF-8 becomes U+FFFD.
	//
	// Strategy: first read charCount bytes, which is exactly right for ASCII.
	// Count the characters begun in that (every byte that is not a UTF-8
	// continuation byte), then read one byte per still-missing character, and
	// repeat.  Each round can't overshoot, since every character is at least
	// one byte.  Finally, if the last character was cut off, read just its
	// remaining continuation bytes.
	private static String ReadFromFile(Value handleVal, Int32 charCount) {
		if (!handleVal.IsHandle()) return "";
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		if (h == null || h.Stream == null) return "";
		if (charCount == 0) return "";
		if (charCount < 0) {
			// Read all remaining bytes.
			Int64 remaining = h.Stream.Length - h.Stream.Position;
			if (remaining <= 0) return "";
			byte[] all = new byte[remaining];
			h.Stream.Read(all, 0, (Int32)remaining);
			return System.Text.Encoding.UTF8.GetString(all);
		}
		Int64 avail = h.Stream.Length - h.Stream.Position;
		if (avail <= 0) return "";
		// Room for the first round plus a cut-off character's last 3 bytes.
		byte[] buf = new byte[(avail < charCount ? (Int32)avail : charCount) + 3];
		Int32 len = 0, chars = 0;
		while (chars < charCount) {
			Int32 want = charCount - chars;
			if (len + want + 3 > buf.Length) {
				Array.Resize(ref buf, Math.Max(buf.Length * 2, len + want + 3));
			}
			Int32 n = h.Stream.Read(buf, len, want);
			if (n <= 0) break;
			for (Int32 i = len; i < len + n; i++) {
				if ((buf[i] & 0xC0) != 0x80) chars++;
			}
			len += n;
		}
		if (len > 0) {
			Int32 lead = len - 1;
			while (lead > 0 && (buf[lead] & 0xC0) == 0x80) lead--;
			for (Int32 missing = Utf8SeqLen(buf[lead]) - (len - lead); missing > 0; missing--) {
				Int32 b = h.Stream.ReadByte();
				if (b < 0) break;
				if ((b & 0xC0) != 0x80) {	// not part of this character; put it back
					h.Stream.Seek(-1, System.IO.SeekOrigin.Current);
					break;
				}
				buf[len++] = (byte)b;
			}
		}
		return System.Text.Encoding.UTF8.GetString(buf, 0, len);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	// Read the next line, stripped of its line break (LF, CR, or CRLF, as in
	// FsReadLines).  Returns Value.Null at EOF, or if the file is not readable.
	private static Value ReadLineFromFile(Value handleVal) {
		if (!IsFileReadable(handleVal)) return Value.Null;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		var lineBytes = new System.Collections.Generic.List<byte>();
		Int32 b;
		Boolean anyRead = false;
		while ((b = h.Stream.ReadByte()) != -1) {
			anyRead = true;
			if (b == '\n') break;
			if (b == '\r') {
				// Swallow the rest of a CRLF; put back anything else.
				Int32 next = h.Stream.ReadByte();
				if (next != -1 && next != '\n') h.Stream.Seek(-1, System.IO.SeekOrigin.Current);
				break;
			}
			lineBytes.Add((byte)b);
		}
		if (!anyRead) return Value.Null;
		return Value.make_string(System.Text.Encoding.UTF8.GetString(lineBytes.ToArray()));
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static Int32 GetFilePosition(Value handleVal) {
		if (!handleVal.IsHandle()) return -1;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		return (h != null && h.Stream != null) ? (Int32)h.Stream.Position : -1;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
		return (h && h->f) ? (Int32)ftell(h->f) : -1;
		*** END CPP_ONLY ***/
	}

	private static Boolean IsFileAtEnd(Value handleVal) {
		if (!handleVal.IsHandle()) return true;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		return h == null || h.Stream == null || h.Stream.Position >= h.Stream.Length;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static void SeekFilePosition(Value handleVal, Int32 pos) {
		if (!handleVal.IsHandle()) return;
		//*** BEGIN CS_ONLY ***
		CsFileHandle h = GetCsFileHandle(handleVal);
		if (h != null && h.Stream != null && h.Stream.CanSeek) h.Stream.Seek(pos, System.IO.SeekOrigin.Begin);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		CppFileHandle* h = (CppFileHandle*)GCManager::GetHandle(handleVal).UserData;
		if (h && h->f) fseek(h->f, pos, SEEK_SET);
		*** END CPP_ONLY ***/
	}

	// ── Filesystem helpers ────────────────────────────────────────────────────

	private static String FsCurrentDir() {
		//*** BEGIN CS_ONLY ***
		return System.IO.Directory.GetCurrentDirectory();
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		char buf[4096];
		return getcwd(buf, sizeof(buf)) ? String(buf) : String(".");
		*** END CPP_ONLY ***/
	}

	private static Boolean FsSetDir(String path) {
		//*** BEGIN CS_ONLY ***
		try { System.IO.Directory.SetCurrentDirectory(path); return true; }
		catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return chdir(path.c_str()) == 0;
		*** END CPP_ONLY ***/
	}

	private static Value FsChildren(String path) {
		if (path.Length == 0) path = FsCurrentDir(); // CPP: if (path.LengthB() == 0) path = FsCurrentDir();
		//*** BEGIN CS_ONLY ***
		try {
			String[] entries = System.IO.Directory.GetFileSystemEntries(path);
			Value result = Value.make_list(entries.Length);
			foreach (String entry in entries)
				result.Push(Value.make_string(System.IO.Path.GetFileName(entry)));
			return result;
		} catch (Exception ex) { return ErrorTypes.FileError("children: " + ex.Message); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static String FsBasename(String path) {
		//*** BEGIN CS_ONLY ***
		return System.IO.Path.GetFileName(path);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static String FsDirname(String path) {
		//*** BEGIN CS_ONLY ***
		String d = System.IO.Path.GetDirectoryName(path);
		return d != null ? d : "";
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static String FsChild(String parent, String child) {
		if (parent == "") return child;
		if (parent.EndsWith("/") || parent.EndsWith("\\")) return parent + child;
		//*** BEGIN CS_ONLY ***
		return parent + System.IO.Path.DirectorySeparatorChar + child;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return parent + PATHSEP + child;
		*** END CPP_ONLY ***/
	}

	private static Boolean FsExists(String path) {
		//*** BEGIN CS_ONLY ***
		return System.IO.File.Exists(path) || System.IO.Directory.Exists(path);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
			DWORD attr = GetFileAttributes(path.c_str());
			return attr != INVALID_FILE_ATTRIBUTES;
		#else
			return access(path.c_str(), F_OK) == 0;
		#endif
		*** END CPP_ONLY ***/
	}

	// Returns a map {path, isDirectory, size, date} or Value.Null if path not found.
	private static Value FsInfo(String path) {
		if (path.Length == 0) path = FsCurrentDir(); // CPP: if (path.LengthB() == 0) path = FsCurrentDir();
		//*** BEGIN CS_ONLY ***
		try {
			bool isDir = System.IO.Directory.Exists(path);
			if (!isDir && !System.IO.File.Exists(path)) return Value.Null;
			String fullPath = System.IO.Path.GetFullPath(path);
			System.IO.FileSystemInfo info = isDir
				? (System.IO.FileSystemInfo)new System.IO.DirectoryInfo(path)
				: new System.IO.FileInfo(path);
			DateTime mtime = info.LastWriteTime;
			Int64 size = isDir ? 0 : ((System.IO.FileInfo)info).Length;
			String dateStr = mtime.ToString("yyyy-MM-dd HH:mm:ss");
			Value result = Value.make_map(4);
			result.MapSet("path", fullPath);
			result.MapSet("isDirectory", Value.Truth(isDir));
			result.MapSet("size", new Value((Double)size));
			result.MapSet("date", dateStr);
			return result;
		} catch (Exception) { return Value.Null; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static Boolean FsMakeDir(String path) {
		//*** BEGIN CS_ONLY ***
		try { System.IO.Directory.CreateDirectory(path); return true; }
		catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
			return CreateDirectory(path.c_str(), nullptr) != 0;
		#else
			return mkdir(path.c_str(), 0755) == 0;
		#endif
		*** END CPP_ONLY ***/
	}

	private static Boolean FsIsDir(String path) {
		//*** BEGIN CS_ONLY ***
		return System.IO.Directory.Exists(path);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
			DWORD attr = GetFileAttributes(path.c_str());
			return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
		#else
			struct stat stats;
			return stat(path.c_str(), &stats) == 0 && S_ISDIR(stats.st_mode);
		#endif
		*** END CPP_ONLY ***/
	}

	//*** BEGIN CS_ONLY ***
	// Return true if two paths lead to the same existing file, even by way of
	// hard links or linked directories.  .NET has no direct way to ask this, so
	// see whether locking one file prevents opening the other.
	private static Boolean CsSharesLock(String pathA, String pathB) {
		if (new System.IO.FileInfo(pathA).Length != new System.IO.FileInfo(pathB).Length) return false;
		Boolean blocked = false;
		using (new System.IO.FileStream(pathA, System.IO.FileMode.Open, System.IO.FileAccess.Read, System.IO.FileShare.None)) {
			try { using (System.IO.File.OpenRead(pathB)) {} }
			catch (System.IO.IOException) { blocked = true; }
		}
		if (!blocked) return false;
		// Be sure it was our lock that prevented it, and not someone else's.
		// (If we still can't open it, this throws, and our caller handles that.)
		using (System.IO.File.OpenRead(pathB)) {}
		return true;
	}
	//*** END CS_ONLY ***

	// Return true if both paths lead to the same existing file or directory.
	// (C++ on Windows compares only the paths, so it misses some cases such as
	// hard links; but there, the system refuses to copy a file onto itself, so
	// that is an error rather than a loss of data.)
	private static Boolean FsSameFile(String pathA, String pathB) {
		if (!FsExists(pathA) || !FsExists(pathB)) return false;
		//*** BEGIN CS_ONLY ***
		try {
			System.IO.FileSystemInfo a = new System.IO.FileInfo(pathA);
			System.IO.FileSystemInfo b = new System.IO.FileInfo(pathB);
			a = a.ResolveLinkTarget(true) ?? a;
			b = b.ResolveLinkTarget(true) ?? b;
			String fullA = System.IO.Path.TrimEndingDirectorySeparator(a.FullName);
			String fullB = System.IO.Path.TrimEndingDirectorySeparator(b.FullName);
			if (fullA == fullB) return true;
			if (System.IO.File.Exists(fullA) && System.IO.File.Exists(fullB)) return CsSharesLock(fullA, fullB);
			if (!fullA.Equals(fullB, StringComparison.OrdinalIgnoreCase)) return false;
			// They differ only by case.  Both exist; so if the directory does not
			// list both, then this disk ignores case, and they are the same.
			String dir = System.IO.Path.GetDirectoryName(fullA);
			if (dir == null || dir != System.IO.Path.GetDirectoryName(fullB)) return false;
			String[] entries = System.IO.Directory.GetFileSystemEntries(dir);
			return Array.IndexOf(entries, fullA) < 0 || Array.IndexOf(entries, fullB) < 0;
		} catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	// Find where a move or copy of oldPath to newPath should actually go: if
	// newPath is an existing directory, that is inside it, under the original name.
	private static String FsDestPath(String oldPath, String newPath) {
		if (!FsIsDir(newPath) || FsSameFile(oldPath, newPath)) return newPath;
		// Drop any trailing separators, which would make the name empty.
		String source = oldPath;
		while (source.EndsWith("/") || source.EndsWith("\\")) source = source.Substring(0, source.Length - 1);
		return FsChild(newPath, FsBasename(source));
	}

	private static Boolean FsMove(String oldPath, String newPath) {
		newPath = FsDestPath(oldPath, newPath);
		//*** BEGIN CS_ONLY ***
		try {
			// Moving something to exactly where it is does nothing.  (But don't use
			// FsSameFile here: replacing a link's target with the link is a real move.)
			if (FsExists(oldPath) && System.IO.Path.GetFullPath(oldPath) == System.IO.Path.GetFullPath(newPath)) return true;
			if (System.IO.Directory.Exists(oldPath)) System.IO.Directory.Move(oldPath, newPath);
			else System.IO.File.Move(oldPath, newPath, true);
			return true;
		} catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return rename(oldPath.c_str(), newPath.c_str()) == 0;
		*** END CPP_ONLY ***/
	}

	private static Boolean FsCopy(String oldPath, String newPath) {
		if (FsIsDir(oldPath)) return false;		// we copy only files
		newPath = FsDestPath(oldPath, newPath);
		// Copying a file onto itself does nothing.  (Opening it for output, as
		// below, would empty it before we could read it.)
		if (FsSameFile(oldPath, newPath)) return true;
		//*** BEGIN CS_ONLY ***
		try { System.IO.File.Copy(oldPath, newPath, true); return true; }
		catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static Boolean FsDelete(String path) {
		//*** BEGIN CS_ONLY ***
		try {
			if (System.IO.Directory.Exists(path)) { System.IO.Directory.Delete(path); return true; }
			if (System.IO.File.Exists(path)) { System.IO.File.Delete(path); return true; }
			return false;
		} catch (Exception) { return false; }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
			struct _stati64 stats;
			if (_stati64(path.c_str(), &stats) == 0 && (stats.st_mode & _S_IFDIR))
				return RemoveDirectory(path.c_str()) != 0;
			return DeleteFile(path.c_str()) != 0;
		#else
			return remove(path.c_str()) == 0;
		#endif
		*** END CPP_ONLY ***/
	}

	private static Value FsReadLines(String path) {
		//*** BEGIN CS_ONLY ***
		try {
			String[] lines = System.IO.File.ReadAllLines(path, System.Text.Encoding.UTF8);
			Value result = Value.make_list(lines.Length);
			foreach (String line in lines) result.Push(Value.make_string(line));
			return result;
		} catch (Exception ex) { return ErrorTypes.FileError("readLines: " + ex.Message); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	// Write each item of a list (or a single non-list value) as a line of text,
	// converting to strings as needed.  Returns null on success, else an error.
	private static Value FsWriteLines(String path, Value lines) {
		//*** BEGIN CS_ONLY ***
		try {
			System.Collections.Generic.List<String> lineList = new System.Collections.Generic.List<String>();
			if (lines.IsList()) {
				Int32 count = lines.ListCount();
				for (Int32 i = 0; i < count; i++) lineList.Add(lines.ListGet(i).ToString(null));
			} else {
				lineList.Add(lines.ToString(null));
			}
			System.IO.File.WriteAllLines(path, lineList);	// (UTF-8, with no byte-order mark)
			return Value.Null;
		} catch (Exception ex) { return ErrorTypes.FileError("writeLines: " + ex.Message); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static Value FsLoadRaw(String path) {
		//*** BEGIN CS_ONLY ***
		try {
			byte[] data = System.IO.File.ReadAllBytes(path);
			CsRawBuf buf = new CsRawBuf();
			buf.Bytes = data;
			Value handleVal = GCManager.NewHandle(buf, RawBufFinalizer, data.Length);
			return NewRawDataInstance(handleVal);
		} catch (Exception ex) { return ErrorTypes.FileError("loadRaw: " + ex.Message); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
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
		*** END CPP_ONLY ***/
	}

	private static Value FsSaveRaw(String path, Value rawDataMap) {
		Value handleVal = Value.Null;
		rawDataMap.TryGet(Value.make_string("_handle"), out handleVal);
		// A RawData with no buffer yet (a bare `new RawData`) has no _handle;
		// like `len`, treat it as holding 0 bytes.
		Int32 len = GetRawBufLen(handleVal);
		if (len < 0 && handleVal.IsNull() && IsRawData(rawDataMap)) len = 0;
		if (len < 0) return ErrorTypes.FileError("saveRaw: data is not a RawData object");
		//*** BEGIN CS_ONLY ***
		try {
			System.IO.File.WriteAllBytes(path, len > 0 ? GetCsRawBuf(handleVal).Bytes : new byte[0]);
			return Value.Null;
		} catch (Exception ex) { return ErrorTypes.FileError("saveRaw: " + ex.Message); }
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		FILE* f = fopen(path.c_str(), "wb");
		if (!f) return ErrorTypes::FileError("saveRaw: cannot open for writing: " + path);
		size_t written = 0;
		if (len > 0) written = fwrite(((CppRawBuf*)GCManager::GetHandle(handleVal).UserData)->bytes, 1, len, f);
		fclose(f);
		if ((int)written != len) return ErrorTypes::FileError("saveRaw: write error");
		return Value::null;
		*** END CPP_ONLY ***/
	}

	// ── File module lazy map builders ────────────────────────────────────────
	// These are called on first access, after Intrinsic.RegisterAll() has
	// assigned real function indices to all intrinsics.

	private static Value GetRawDataClassMap() {
		return _rawDataClass.Get();
	}

	private static Value BuildRawDataClassMap() {
		Value map = Value.make_map(24);
		map.MapSet("_handle", Value.Null);
		map.MapSet("littleEndian", Value.one);
		for (Int32 i = 0; i < _rdKeys.Count; i++) // CPP: for (Int32 i = 0; i < (Int32)_rdKeys.Count(); i++)
			map.MapSet(_rdKeys[i], Intrinsic.GetByIndex(_rdStart + i).GetFunc());
		return map;
	}

	private static Value GetFileHandleClassMap() {
		return _fileHandleClass.Get();
	}

	private static Value BuildFileHandleClassMap() {
		Value map = Value.make_map(12);
		for (Int32 i = 0; i < _fhKeys.Count; i++) // CPP: for (Int32 i = 0; i < (Int32)_fhKeys.Count(); i++)
			map.MapSet(_fhKeys[i], Intrinsic.GetByIndex(_fhStart + i).GetFunc());
		return map;
	}

	private static Value GetFileModuleMap() {
		return _fileModule.Get();
	}

	private static Value BuildFileModuleMap() {
		Value map = Value.make_map(20);
		for (Int32 i = 0; i < _fmKeys.Count; i++) // CPP: for (Int32 i = 0; i < (Int32)_fmKeys.Count(); i++)
			map.MapSet(_fmKeys[i], Intrinsic.GetByIndex(_fmStart + i).GetFunc());
		return map;
	}

	// The result of a file function given null for a path it can't do without.
	private static IntrinsicResult NullPathError() {
		return new IntrinsicResult(ErrorTypes.TypeError("string", Value.Null));
	}

	// Convert an optional argument to a string, where null means it was omitted ("").
	private static String OptionalString(Value path) {
		if (path.IsNull()) return "";
		return path.ToString(null);
	}

	// ── File module init ──────────────────────────────────────────────────────

	// Register file/FileHandle/RawData intrinsics with internal names.
	// Maps are built lazily via Get*Map() on first access after RegisterAll().
	private static void InitFileIntrinsics() {
		Intrinsic f;

		_rdKeys = new List<String>();
		_rdStart = Intrinsic.Count();
		_fhKeys = new List<String>();
		_fmKeys = new List<String>();

		// ── RawData methods ───────────────────────────────────────────────────

		f = Intrinsic.Create("");
		f.SetNote("Return the size of the buffer, in bytes.");
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(Value.zero);
			return new IntrinsicResult(new Value((Double)len));
		};
		_rdKeys.Add("len");

		// resize(bytes) — allocate / reallocate buffer; copies existing data
		f = Intrinsic.Create("");
		f.SetNote("Change the size of the buffer, in bytes, keeping existing data.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("bytes", new Value(32.0));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ResizeRawData(ctx.GetArg(0), ctx.GetArg(1)));
		};
		_rdKeys.Add("resize");

		// len = n -- the same operation as resize, spelled as an assignment.
		// resize stays: this class predates property setters and there is public
		// code that calls it, so these two are deliberately the same thing twice.
		f = Intrinsic.Create("");
		f.SetNote("Set the size of the buffer, in bytes, keeping existing data.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(ResizeRawData(ctx.GetArg(0), ctx.GetArg(1)));
		};
		_rdKeys.Add("len=");

		// Typed getter/setter factory lambdas.
		// byte / setByte
		f = Intrinsic.Create("");
		f.SetNote("Return the unsigned 8-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off >= len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			return new IntrinsicResult(new Value((Double)RawGetByte(hv, off)));
		};
		_rdKeys.Add("byte");

		f = Intrinsic.Create("");
		f.SetNote("Store value as an unsigned 8-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off >= len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			RawSetByte(hv, off, (Int32)ctx.GetArg(2).DoubleValue());
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setByte");

		// sbyte / setSbyte
		f = Intrinsic.Create("");
		f.SetNote("Return the signed 8-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off >= len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			return new IntrinsicResult(new Value((Double)RawGetSByte(hv, off)));
		};
		_rdKeys.Add("sbyte");

		f = Intrinsic.Create("");
		f.SetNote("Store value as a signed 8-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off >= len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			RawSetSByte(hv, off, (Int32)ctx.GetArg(2).DoubleValue());
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setSbyte");

		// ushort / setUshort / short / setShort
		f = Intrinsic.Create("");
		f.SetNote("Return the unsigned 16-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 2 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value((Double)RawGetU16(hv, off, le)));
		};
		_rdKeys.Add("ushort");

		f = Intrinsic.Create("");
		f.SetNote("Store value as an unsigned 16-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 2 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetU16(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setUshort");

		f = Intrinsic.Create("");
		f.SetNote("Return the signed 16-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 2 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value((Double)RawGetI16(hv, off, le)));
		};
		_rdKeys.Add("short");

		f = Intrinsic.Create("");
		f.SetNote("Store value as a signed 16-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 2 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetI16(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setShort");

		// uint / setUint / int / setInt
		f = Intrinsic.Create("");
		f.SetNote("Return the unsigned 32-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value(RawGetU32(hv, off, le)));
		};
		_rdKeys.Add("uint");

		f = Intrinsic.Create("");
		f.SetNote("Store value as an unsigned 32-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetU32(hv, off, ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setUint");

		f = Intrinsic.Create("");
		f.SetNote("Return the signed 32-bit integer at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value((Double)RawGetI32(hv, off, le)));
		};
		_rdKeys.Add("int");

		f = Intrinsic.Create("");
		f.SetNote("Store value as a signed 32-bit integer at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetI32(hv, off, (Int32)ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setInt");

		// float / setFloat / double / setDouble
		f = Intrinsic.Create("");
		f.SetNote("Return the 32-bit floating-point number at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value(RawGetF32(hv, off, le)));
		};
		_rdKeys.Add("float");

		f = Intrinsic.Create("");
		f.SetNote("Store value as a 32-bit floating-point number at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 4 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetF32(hv, off, ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setFloat");

		f = Intrinsic.Create("");
		f.SetNote("Return the 64-bit floating-point number at the given byte offset.");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 8 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			return new IntrinsicResult(new Value(RawGetF64(hv, off, le)));
		};
		_rdKeys.Add("double");

		f = Intrinsic.Create("");
		f.SetNote("Store value as a 64-bit floating-point number at the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off + 8 > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Value leVal = Value.Null;
			self.TryGet(Value.make_string("littleEndian"), out leVal);
			Boolean le = leVal.IsNull() || leVal.DoubleValue() != 0.0;
			RawSetF64(hv, off, ctx.GetArg(2).DoubleValue(), le);
			return IntrinsicResult.Null;
		};
		_rdKeys.Add("setDouble");

		// utf8 / setUtf8
		f = Intrinsic.Create("");
		f.SetNote("Decode UTF-8 text starting at the given offset, reading the given number of bytes (or to the end, if -1).");
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("bytes", new Value(-1.0));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Int32 byteCount = (Int32)ctx.GetArg(2).DoubleValue();
			return new IntrinsicResult(Value.make_string(RawGetUTF8(hv, off, byteCount)));
		};
		_rdKeys.Add("utf8");

		f = Intrinsic.Create("");
		f.SetNote("Store a string as UTF-8 at the given offset, returning the number of bytes written.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("offset", Value.zero);
		f.AddParam("value", Value.emptyString);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			Int32 len = GetRawBufLen(hv);
			if (len < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Int32 off = (Int32)ctx.GetArg(1).DoubleValue();
			if (off < 0) off += len;
			if (off < 0 || off > len) return new IntrinsicResult(ErrorTypes.FileError("index out of bounds"));
			Int32 written = RawSetUTF8(hv, off, ctx.GetArg(2).ToString(null));
			return new IntrinsicResult(new Value((Double)written));
		};
		_rdKeys.Add("setUtf8");

		// copyFrom(src, srcOffset, destOffset, bytes) -- copy bytes from another
		// RawData (or this one) into this one.  bytes = -1 means as many as
		// there are; a larger count than there is room for is clamped.
		f = Intrinsic.Create("");
		f.SetNote("Copy bytes from another RawData (src) into this one, returning the number of bytes copied.  With bytes=-1, copy to the end of src, or as many as fit.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("src", Value.Null);
		f.AddParam("srcOffset", Value.zero);
		f.AddParam("destOffset", Value.zero);
		f.AddParam("bytes", new Value(-1.0));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			// A RawData with no buffer yet (a bare `new RawData`) has no _handle;
			// like `len`, treat it as holding 0 bytes, on either side of the copy.
			Int32 destLen = GetRawBufLen(hv);
			if (destLen < 0 && hv.IsNull()) destLen = 0;
			if (destLen < 0) return new IntrinsicResult(ErrorTypes.FileError("RawData has no buffer"));
			Value src = ctx.GetArg(1);
			Value srcHv = Value.Null;
			src.TryGet(Value.make_string("_handle"), out srcHv);
			Int32 srcLen = GetRawBufLen(srcHv);
			if (srcLen < 0 && srcHv.IsNull() && IsRawData(src)) srcLen = 0;
			if (srcLen < 0) return new IntrinsicResult(ErrorTypes.TypeError("RawData", src));
			Int32 srcOff = (Int32)ctx.GetArg(2).DoubleValue();
			if (srcOff < 0) srcOff += srcLen;
			if (srcOff < 0 || srcOff > srcLen) return new IntrinsicResult(ErrorTypes.FileError("srcOffset out of bounds"));
			Int32 destOff = (Int32)ctx.GetArg(3).DoubleValue();
			if (destOff < 0) destOff += destLen;
			if (destOff < 0 || destOff > destLen) return new IntrinsicResult(ErrorTypes.FileError("destOffset out of bounds"));
			Int32 count = (Int32)ctx.GetArg(4).DoubleValue();
			if (count < -1) return new IntrinsicResult(ErrorTypes.FileError("invalid byte count"));
			if (count < 0 || count > srcLen - srcOff) count = srcLen - srcOff;
			if (count > destLen - destOff) count = destLen - destOff;
			RawCopy(srcHv, srcOff, hv, destOff, count);
			return new IntrinsicResult(new Value((Double)count));
		};
		_rdKeys.Add("copyFrom");

		// ── FileHandle methods ─────────────────────────────────────────────────
		_fhStart = Intrinsic.Count();

		f = Intrinsic.Create("");
		f.SetNote("Close the file.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			CloseFileHandle(hv);
			self.MapSet("_handle", Value.Null);
			return IntrinsicResult.Null;
		};
		_fhKeys.Add("close");

		f = Intrinsic.Create("");
		f.SetNote("Return 1 if the file is still open, else 0.");
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			return new IntrinsicResult(new Value(IsFileHandleOpen(hv) ? 1.0 : 0.0));
		};
		_fhKeys.Add("isOpen");

		f = Intrinsic.Create("");
		f.SetNote("Write a string to the file.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("data", Value.emptyString);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			Int32 n = WriteToFile(hv, ctx.GetArg(1).ToString(null));
			return new IntrinsicResult(new Value((Double)n));
		};
		_fhKeys.Add("write");

		f = Intrinsic.Create("");
		f.SetNote("Write a string to the file, followed by a line break.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("data", Value.emptyString);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			Int32 n = WriteToFile(hv, ctx.GetArg(1).ToString(null) + "\n");
			return new IntrinsicResult(new Value((Double)n));
		};
		_fhKeys.Add("writeLine");

		f = Intrinsic.Create("");
		f.SetNote("Read up to codePointCount characters as a string, or the rest of the file if -1.  Returns null if the file is write-only.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("codePointCount", new Value(-1.0));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			if (!IsFileReadable(hv)) return IntrinsicResult.Null;
			Value count = ctx.GetArg(1);
			if (count.IsNull()) count = new Value(-1.0);
			return new IntrinsicResult(Value.make_string(ReadFromFile(hv, (Int32)count.DoubleValue())));
		};
		_fhKeys.Add("read");

		f = Intrinsic.Create("");
		f.SetNote("Read the next line of the file, without its line break.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			return new IntrinsicResult(ReadLineFromFile(hv));
		};
		_fhKeys.Add("readLine");

		f = Intrinsic.Create("");
		f.SetNote("Return the current read/write position, in bytes from the start of the file.");
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			return new IntrinsicResult(new Value((Double)GetFilePosition(hv)));
		};
		_fhKeys.Add("position");

		f = Intrinsic.Create("");
		f.SetNote("Move the read/write position to the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("pos", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			SeekFilePosition(hv, (Int32)ctx.GetArg(1).DoubleValue());
			return IntrinsicResult.Null;
		};
		_fhKeys.Add("seek");

		// position = n -- the same seek, spelled as an assignment.  seek stays,
		// for the same reason resize does.
		f = Intrinsic.Create("");
		f.SetNote("Move the read/write position to the given byte offset.");
		f.AffectsState = true;
		f.AddParam("self", Value.Null);
		f.AddParam("value", Value.zero);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			SeekFilePosition(hv, (Int32)ctx.GetArg(1).DoubleValue());
			return IntrinsicResult.Null;
		};
		_fhKeys.Add("position=");

		f = Intrinsic.Create("");
		f.SetNote("Return 1 if the read position is at the end of the file, else 0.");
		f.AddParam("self", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value self = ctx.GetArg(0);
			Value hv = Value.Null;
			self.TryGet(Value.make_string("_handle"), out hv);
			if (!IsFileHandleOpen(hv)) return new IntrinsicResult(ErrorTypes.FileError("file is not open"));
			return new IntrinsicResult(new Value(IsFileAtEnd(hv) ? 1.0 : 0.0));
		};
		_fhKeys.Add("atEnd");

		// ── file module functions ───────────────────────────────────────────────
		_fmStart = Intrinsic.Count();

		f = Intrinsic.Create("");
		f.SetNote("Return the current working directory.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(Value.make_string(FsCurrentDir()));
		};
		_fmKeys.Add("curdir");

		f = Intrinsic.Create("");
		f.SetNote("Change the current working directory.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			String path = ctx.GetArg(0).ToString(null);
			if (!FsSetDir(path)) return new IntrinsicResult(ErrorTypes.FileError("setdir: could not change directory to: " + path));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("setdir");

		// curdir = path -- the same change of directory, spelled as an
		// assignment.  Like setdir, it reports failure as an error value, which
		// from a setter halts at the assignment that caused it.
		f = Intrinsic.Create("");
		f.SetNote("Change the current working directory.");
		f.AffectsState = true;
		f.AddParam("value", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			String path = ctx.GetArg(0).ToString(null);
			if (!FsSetDir(path)) return new IntrinsicResult(ErrorTypes.FileError("curdir: could not change directory to: " + path));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("curdir=");

		f = Intrinsic.Create("");
		f.SetNote("Return a list of the names of the files and directories within the given directory (by default, the current one).");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(FsChildren(OptionalString(ctx.GetArg(0))));
		};
		_fmKeys.Add("children");

		f = Intrinsic.Create("");
		f.SetNote("Return just the file name from path (the part after the last slash).");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			return new IntrinsicResult(Value.make_string(FsBasename(ctx.GetArg(0).ToString(null))));
		};
		_fmKeys.Add("name");

		f = Intrinsic.Create("");
		f.SetNote("Return the directory part of path.");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			return new IntrinsicResult(Value.make_string(FsDirname(ctx.GetArg(0).ToString(null))));
		};
		_fmKeys.Add("parent");

		f = Intrinsic.Create("");
		f.SetNote("Join a directory path and a file name into one path.");
		f.AddParam("parentPath", Value.Null);
		f.AddParam("childName", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
			return new IntrinsicResult(Value.make_string(FsChild(ctx.GetArg(0).ToString(null), ctx.GetArg(1).ToString(null))));
		};
		_fmKeys.Add("child");

		f = Intrinsic.Create("");
		f.SetNote("Return 1 if a file or directory exists at path, else 0.");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return new IntrinsicResult(Value.zero);
			return new IntrinsicResult(new Value(FsExists(ctx.GetArg(0).ToString(null)) ? 1.0 : 0.0));
		};
		_fmKeys.Add("exists");

		f = Intrinsic.Create("");
		f.SetNote("Return a map with path, isDirectory, size, and date for the given file, or null if it does not exist.");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value info = FsInfo(OptionalString(ctx.GetArg(0)));
			return new IntrinsicResult(info.IsNull() ? Value.Null : info);
		};
		_fmKeys.Add("info");

		f = Intrinsic.Create("");
		f.SetNote("Create a new directory.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			String path = ctx.GetArg(0).ToString(null);
			if (!FsMakeDir(path)) return new IntrinsicResult(ErrorTypes.FileError("makedir: could not create directory: " + path));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("makedir");

		f = Intrinsic.Create("");
		f.SetNote("Move or rename a file.  If newPath is a directory, move it into there.");
		f.AffectsState = true;
		f.AddParam("oldPath", Value.Null);
		f.AddParam("newPath", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
			String oldPath = ctx.GetArg(0).ToString(null);
			String newPath = ctx.GetArg(1).ToString(null);
			if (!FsMove(oldPath, newPath)) return new IntrinsicResult(ErrorTypes.FileError("move: could not move " + oldPath + " to " + newPath));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("move");

		f = Intrinsic.Create("");
		f.SetNote("Copy a file.  If newPath is a directory, copy it into there.");
		f.AffectsState = true;
		f.AddParam("oldPath", Value.Null);
		f.AddParam("newPath", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull() || ctx.GetArg(1).IsNull()) return NullPathError();
			String oldPath = ctx.GetArg(0).ToString(null);
			String newPath = ctx.GetArg(1).ToString(null);
			if (!FsCopy(oldPath, newPath)) return new IntrinsicResult(ErrorTypes.FileError("copy: could not copy " + oldPath + " to " + newPath));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("copy");

		f = Intrinsic.Create("");
		f.SetNote("Delete a file, or an empty directory.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			String path = ctx.GetArg(0).ToString(null);
			if (!FsDelete(path)) return new IntrinsicResult(ErrorTypes.FileError("delete: could not delete: " + path));
			return IntrinsicResult.Null;
		};
		_fmKeys.Add("delete");

		f = Intrinsic.Create("");
		f.SetNote("Return the contents of a text file as a list of strings, one per line.");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			Value v = FsReadLines(ctx.GetArg(0).ToString(null));
			return new IntrinsicResult(v);
		};
		_fmKeys.Add("readLines");

		f = Intrinsic.Create("");
		f.SetNote("Write a list of strings to a text file, one per line, replacing any previous contents.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.AddParam("lines", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			if (ctx.GetArg(1).IsNull()) return new IntrinsicResult(ErrorTypes.TypeError("list", Value.Null));
			Value v = FsWriteLines(ctx.GetArg(0).ToString(null), ctx.GetArg(1));
			return new IntrinsicResult(v);
		};
		_fmKeys.Add("writeLines");

		f = Intrinsic.Create("");
		f.SetNote("Return the contents of a file as a RawData object.");
		f.AddParam("path", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			return new IntrinsicResult(FsLoadRaw(ctx.GetArg(0).ToString(null)));
		};
		_fmKeys.Add("loadRaw");

		f = Intrinsic.Create("");
		f.SetNote("Write a RawData object to a file.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.AddParam("data", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			Value r = FsSaveRaw(ctx.GetArg(0).ToString(null), ctx.GetArg(1));
			return new IntrinsicResult(r);
		};
		_fmKeys.Add("saveRaw");

		// open(path, mode) — return a FileHandle instance or an error
		f = Intrinsic.Create("");
		f.SetNote("Open a file in the given mode (r, r+, w, w+, a, or a+), returning a FileHandle.");
		f.AffectsState = true;
		f.AddParam("path", Value.Null);
		f.AddParam("mode", Value.make_string("r+"));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (ctx.GetArg(0).IsNull()) return NullPathError();
			String path = ctx.GetArg(0).ToString(null);
			String mode = OptionalString(ctx.GetArg(1));
			if (mode == "") mode = "r+";
			if (!IsValidFileMode(mode)) return new IntrinsicResult(ErrorTypes.FileError("open: invalid file mode: " + mode));
			Value hv = MakeFileHandle(path, mode);
			if (hv.IsNull()) return new IntrinsicResult(ErrorTypes.FileError("open: could not open: " + path));
			Value instance = Value.make_map(4);
			instance.MapSet(Value.magicIsA, GetFileHandleClassMap());
			instance.MapSet("_handle", hv);
			return new IntrinsicResult(instance);
		};
		_fmKeys.Add("open");

		// ── Global intrinsics ─────────────────────────────────────────────────

		f = Intrinsic.Create("file");
		f.SetNote("Return the file module: functions for working with files and directories.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetFileModuleMap());
		};

		f = Intrinsic.Create("FileHandle");
		f.SetNote("Return the FileHandle class, the type of open files returned by file.open.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetFileHandleClassMap());
		};

		f = Intrinsic.Create("RawData");
		f.SetNote("Return the RawData class, a buffer of binary data.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetRawDataClassMap());
		};
	}

	// ── Key module ────────────────────────────────────────────────────────────
	// `key` exposes single-keystroke console input:
	//   key.available   — true if a keystroke is waiting (non-blocking)
	//   key.get         — read the next keystroke, blocking until one arrives;
	//                     returns a one-character string (special keys come back
	//                     as char(code), using the cross-platform UnifiedKey codes)
	//   key.raw         — flag (default 0): when false, multi-byte editing keys are
	//                     translated to portable codes; when true, raw platform
	//                     bytes are returned and the script decodes them itself
	// Keys read via key.get are never echoed automatically (the terminal's echo
	// is off while the module is active); a script prints what it wants itself.

	// Assert that the terminal is in per-key (raw/cbreak) mode. Called at the
	// start of every key operation, so after an `input` or `exec` has dropped
	// the terminal back to cooked mode it is re-entered here (last-writer-wins).
	// On C++ this is an idempotent cbreak switch; on C# the .NET console needs
	// no special setup.
	private static void AssertRawMode() {
		/*** BEGIN CPP_ONLY ***
		Keyboard::EnterRawMode();
		*** END CPP_ONLY ***/
	}

	// Return true if a keystroke is waiting, without blocking.
	private static Boolean KeyAvailableImpl() {
		AssertRawMode();
		//*** BEGIN CS_ONLY ***
		try { return Console.KeyAvailable; }
		catch (Exception) { return false; }  // input not from an interactive console
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		return Keyboard::KeyAvailable();
		*** END CPP_ONLY ***/
	}

	// Block until a keystroke is available, then return its code. With raw=false,
	// editing keys are translated to portable UnifiedKey codes; with raw=true,
	// the platform-native byte/code is returned. Returns 0 for a consumed but
	// unrecognized sequence and -1 on end-of-input. The key is never echoed.
	private static Int32 KeyGetImpl(Boolean raw) {
		AssertRawMode();
		Int32 code;
		//*** BEGIN CS_ONLY ***
		ConsoleKeyInfo info = Console.ReadKey(true);  // intercept: never auto-echo
		code = (Int32)info.KeyChar;
		if (!raw) {
			switch (info.Key) {
				case ConsoleKey.LeftArrow:  code = 17;
				break;
				case ConsoleKey.RightArrow: code = 18;
				break;
				case ConsoleKey.UpArrow:    code = 19;
				break;
				case ConsoleKey.DownArrow:  code = 20;
				break;
				case ConsoleKey.Home:       code = 1;
				break;
				case ConsoleKey.End:        code = 5;
				break;
				case ConsoleKey.PageUp:     code = 21;
				break;
				case ConsoleKey.PageDown:   code = 22;
				break;
				case ConsoleKey.Backspace:  code = 8;
				break;
				case ConsoleKey.Delete:     code = 127;
				break;
				case ConsoleKey.Enter:      code = 10;
				break;
				default: break;
			}
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		code = raw ? Keyboard::ReadKey() : Keyboard::ReadKeyTranslated();
		*** END CPP_ONLY ***/
		return code;
	}

	private static Value GetKeyModuleMap() {
		return _keyModule.Get();
	}

	private static Value BuildKeyModuleMap() {
		Value map = Value.make_map(8);
		for (Int32 i = 0; i < _keyKeys.Count; i++) // CPP: for (Int32 i = 0; i < (Int32)_keyKeys.Count(); i++)
			map.MapSet(_keyKeys[i], Intrinsic.GetByIndex(_keyStart + i).GetFunc());
		map.MapSet("raw", Value.zero);
		return map;
	}

	private static void InitKeyIntrinsics() {
		Intrinsic f;
		_keyKeys = new List<String>();
		_keyStart = Intrinsic.Count();

		// available — true if a keystroke is waiting.
		f = Intrinsic.Create("");
		f.SetNote("Return 1 if a keystroke is waiting to be read, else 0.  Does not wait.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(Value.Truth(KeyAvailableImpl()));
		};
		_keyKeys.Add("available");

		// get — block for the next keystroke, return it as a one-char string.
		f = Intrinsic.Create("");
		f.SetNote("Wait for the next keystroke, and return it as a one-character string.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value modMap = GetKeyModuleMap();
			Value rawVal = Value.Null;
			modMap.TryGet(Value.make_string("raw"), out rawVal);
			Int32 code = KeyGetImpl(rawVal.BoolValue());
			// As with `input`, a Ctrl-C handled by the host stops the program.
			if (IOHelper.InterruptRequested()) {
				ctx.vm.Stop();
				return new IntrinsicResult(Value.emptyString);
			}
			if (code <= 0) return new IntrinsicResult(Value.emptyString);
			return new IntrinsicResult(Value.string_from_code_point(code));
		};
		_keyKeys.Add("get");

		// global `key` intrinsic — return the module map.
		f = Intrinsic.Create("key");
		f.SetNote("Return the key module, for single-keystroke keyboard input.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetKeyModuleMap());
		};
	}

	// ── Date/time helpers ─────────────────────────────────────────────────────

	// Offset (in Unix-epoch seconds) of MiniScript's date-value epoch, which is
	// 2000-01-01 00:00:00 local time.  A MiniScript numeric date value plus this
	// offset gives seconds since the Unix epoch (the form FormatDate expects).
	private static Double _dateTimeEpoch = 0;
	private static Double DateTimeEpoch() {
		if (_dateTimeEpoch == 0) {
			//*** BEGIN CS_ONLY ***
			DateTime baseDate = new DateTime(2000, 1, 1, 0, 0, 0, DateTimeKind.Local);
			_dateTimeEpoch = (baseDate.ToUniversalTime() - DateTime.UnixEpoch).TotalSeconds;
			//*** END CS_ONLY ***
			/*** BEGIN CPP_ONLY ***
			tm baseDate;
			memset(&baseDate, 0, sizeof(tm));
			baseDate.tm_year = 2000 - 1900;	// (because tm_year is years since 1900!)
			baseDate.tm_mon = 0;
			baseDate.tm_mday = 1;
			baseDate.tm_isdst = -1;	// (let mktime decide whether DST is in effect)
			_dateTimeEpoch = (double)mktime(&baseDate);
			*** END CPP_ONLY ***/
		}
		return _dateTimeEpoch;
	}

	// Current time as seconds since the Unix epoch.
	private static Double NowSeconds() {
		//*** BEGIN CS_ONLY ***
		return (DateTime.UtcNow - DateTime.UnixEpoch).TotalSeconds;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		time_t t;
		time(&t);
		return (double)t;
		*** END CPP_ONLY ***/
	}

	// Register the date/time intrinsics (_dateVal and _dateStr, used by
	// lib/dateTime.ms).  Called by Init; public so that a host that does not
	// want the rest of the shell intrinsics can register just these.
	public static void InitDateIntrinsics() {
		Intrinsic f;

		// _dateVal(dateStr) — convert to a numeric MiniScript date value (seconds
		// since 2000-01-01 00:00:00 local time).  `dateStr` may be null (meaning
		// now), a number (returned unchanged, already a date value), or a string
		// (parsed via DateTimeUtils.ParseDate).
		f = Intrinsic.Create("_dateVal");
		f.SetNote("Convert a date string (or null for now) to a date value: seconds since 2000-01-01 local time.");
		f.AddParam("dateStr");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value date = ctx.GetArg(0);
			Double t;
			if (date.IsNull()) {
				t = NowSeconds();
			} else if (date.IsNumber()) {
				return new IntrinsicResult(date);
			} else {
				if (!DateTimeUtils.TryParseDate(date.ToString(null), out t)) {
					return new IntrinsicResult(ErrorTypes.FormatError(StringUtils.Format("'{0}' is not a valid date", date.ToString(null))));
				}
			}
			return new IntrinsicResult(new Value(t - DateTimeEpoch()));
		};

		// _dateStr(date, format) — format a date as a string.  `date` may be null
		// (meaning now), a number (a date value: seconds since 2000-01-01 local),
		// or a string (parsed as a date).  `format` is a .NET-style format string.
		f = Intrinsic.Create("_dateStr");
		f.SetNote("Format a date value (or date string, or null for now) as a string, using the given format.");
		f.AddParam("date");
		f.AddParam("format", Value.make_string("yyyy-MM-dd HH:mm:ss"));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value date = ctx.GetArg(0);
			Value format = ctx.GetArg(1);
			String formatStr;
			if (format.IsNull()) formatStr = "yyyy-MM-dd HH:mm:ss";
			else formatStr = format.ToString(null);
			Double d;
			if (date.IsNull()) {
				d = NowSeconds();
			} else if (date.IsNumber()) {
				d = date.DoubleValue() + DateTimeEpoch();
			} else {
				if (!DateTimeUtils.TryParseDate(date.ToString(null), out d)) {
					return new IntrinsicResult(ErrorTypes.FormatError(StringUtils.Format("'{0}' is not a valid date", date.ToString(null))));
				}
			}
			String formatted;
			if (!DateTimeUtils.TryFormatDate(d, formatStr, out formatted)) {
				return new IntrinsicResult(ErrorTypes.FormatError(StringUtils.Format("'{0}' is not a valid date format", formatStr)));
			}
			return new IntrinsicResult(Value.make_string(formatted));
		};
	}

	// Register all shell intrinsics.  Must be called before any Interpreter is Reset.
	public static void Init() {
		GCManager.RegisterMarkCallback(MarkRoots, null); // CPP: GCManager::RegisterMarkCallback(ShellIntrinsics::MarkRoots, nullptr);
		CoreIntrinsics.RegisterInvalidateCallback(InvalidateCaches); // CPP: CoreIntrinsics::RegisterInvalidateCallback(ShellIntrinsics::InvalidateCaches);
		_env = new PerProgram(BuildEnvMap, "env"); // CPP: _env = PerProgram::New(ShellIntrinsics::BuildEnvMap, "env");
		_fileModule = new PerProgram(BuildFileModuleMap, "file"); // CPP: _fileModule = PerProgram::New(ShellIntrinsics::BuildFileModuleMap, "file");
		_fileHandleClass = new PerProgram(BuildFileHandleClassMap, "FileHandle"); // CPP: _fileHandleClass = PerProgram::New(ShellIntrinsics::BuildFileHandleClassMap, "FileHandle");
		_rawDataClass = new PerProgram(BuildRawDataClassMap, "RawData"); // CPP: _rawDataClass = PerProgram::New(ShellIntrinsics::BuildRawDataClassMap, "RawData");
		_keyModule = new PerProgram(BuildKeyModuleMap, "key"); // CPP: _keyModule = PerProgram::New(ShellIntrinsics::BuildKeyModuleMap, "key");
		InitFileIntrinsics();
		InitKeyIntrinsics();

		Intrinsic f;

		// exit(resultCode=0) — stop the VM and signal its host to exit.
		// The request is recorded on the VM, not in a static here: `exit` in a
		// child interpreter is that child's business, and must not shut down a
		// host that is merely running it.  See VM.ExitRequested.
		f = Intrinsic.Create("exit");
		f.SetNote("Stop the program, returning resultCode as the process exit status.");
		f.AffectsState = true;
		f.AddParam("resultCode", Value.Null);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Value resultCode = ctx.GetArg(0);
			Int32 code = 0;
			if (!resultCode.IsNull()) code = (Int32)resultCode.DoubleValue();
			ctx.vm.RequestExit(code);
			return IntrinsicResult.Null;
		};

		// shellArgs — return the command-line arguments following the script path.
		f = Intrinsic.Create("shellArgs");
		f.SetNote("Return a list of the command-line arguments, starting with the script path.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetShellArgs());
		};

		// env — return a map of all environment variables.
		// Mutations to this map are synced to the real process environment inside `exec`.
		f = Intrinsic.Create("env");
		f.SetNote("Return a map of environment variables; changes to it are passed on to commands run with exec.");
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			return new IntrinsicResult(GetEnvMap());
		};

		// exec(cmd, timeout=30) — run a shell command, returning a map with:
		//   "output"  — stdout captured as a string
		//   "errors"  — stderr captured as a string
		//   "status"  — exit code as a number
		// If the command runs longer than `timeout` seconds, it is killed, and the
		// result has status 124 (as in MS1), whatever stdout and stderr were
		// collected before the timeout (C++ only; always "" in C#), and "Timed out"
		// appended to errors on its own line.
		// Uses the partialResult mechanism so the VM is not blocked while waiting.
		f = Intrinsic.Create("exec");
		f.SetNote("Run a shell command, returning a map with its output, errors, and status.  It is stopped after timeout seconds.");
		f.AddParam("cmd", Value.emptyString);
		f.AddParam("timeout", new Value(30));
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			Double now = ctx.vm.ElapsedTime();
			if (!partialResult.done) {
				return FinishExec(partialResult.result, now);
			}
			Value cmdArg = ctx.GetArg(0);
			String cmd = cmdArg.ToString(null);
			Double timeout = ctx.GetArg(1).DoubleValue();
			Value envMap = _env.Peek(ctx);
			if (!envMap.IsNull()) {
				SyncEnvMap(envMap);
			}
			Value handle = BeginExec(cmd, now + timeout);
			if (handle.IsNull()) {
				return new IntrinsicResult(ErrorTypes.RuntimeError(StringUtils.Format("exec: failed to start command: {0}", cmd)));
			}
			return FinishExec(handle, now);
		};

		InitDateIntrinsics();

		// import(libname) — load and run a MiniScript module, then store its locals
		// under the library name in the caller's scope.  Uses the partialResult
		// mechanism and ManuallyPushCall so the module runs inside the current VM.
		// Search path comes from the MS_IMPORT_PATH env var (see SplitImportPath);
		// defaults to kDefaultImportPath.
		f = Intrinsic.Create("import");
		f.SetNote("Load and run the named library module, storing its contents in a variable of the same name.");
		f.AddParam("libname", Value.emptyString);
		f.Code = (Context ctx, IntrinsicResult partialResult) => {
			if (!partialResult.done) {
				// Phase 2: the module finished running.  Store its locals map
				// under the library name in the caller's scope, and also return
				// it as the result value (for the `foo = import("foo")` form).
				String lib = partialResult.result.AsCString();
				Value importedValues = ctx.vm.ManualCallResult;
				ctx.vm.SetVar(lib, importedValues);
				return new IntrinsicResult(importedValues, true);
			}
			// Phase 1: find, parse, compile, and push the module.
			Value libnameArg = ctx.GetArg(0);
			String libname = libnameArg.ToString(null);
			if (libname.Length == 0) {
				return new IntrinsicResult(ErrorTypes.FileError("import: no library name given"));
			}
			// Determine the search path.
			Value pathVal;
			String searchPath;
			if (!GetEnvMap().TryGet(Value.make_string("MS_IMPORT_PATH"), out pathVal) || pathVal.IsNull()) {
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
			Boolean hasSource = false;
			Boolean found = false;
			for (Int32 i = 0; i < libDirs.Count; i++) {
				String dir = libDirs[i];
				if (dir.Length == 0) dir = ".";
				else if (!dir.EndsWith("/") && !dir.EndsWith("\\")) dir += "/";
				String path = ExpandVariables(dir) + libname + ".ms";
				hasSource = IOHelper.FileExists(path);
				bytecodePath = CompiledScripts.BytecodePath(path);
				if (!hasSource && !IOHelper.FileExists(bytecodePath)) continue;
				if (hasSource) source = TryReadSource(path);
				sourceName = dir + libname + ".ms";
				found = true;
				break;
			}
			if (!found) {
				return new IntrinsicResult(ErrorTypes.FileError(StringUtils.Format("import: library not found: {0}", libname)));
			}
			// Use the compiled form if it can be used (see CompiledScripts);
			// otherwise parse and compile the module to its @main FuncDef.
			FuncDef moduleMain = null;
			Value compileErr = Value.Null;
			List<FuncDef> loaded = CompiledScripts.TryLoad(bytecodePath, true, sourceName, hasSource, source);
			if (loaded != null) {
				moduleMain = loaded[0];
			} else if (hasSource) {
				moduleMain = Interpreter.CompileToFunc(source, sourceName, out compileErr);
			} else {
				return new IntrinsicResult(ErrorTypes.FileError(StringUtils.Format("import: could not load {0}", bytecodePath)));
			}
			if (moduleMain == null) {
				// Return the error as our result: as a bare statement (the usual
				// form) the discarded value halts the program via ERRCHK, while
				// `x = import("foo")` lets the caller inspect it instead.  The
				// inner error knows where in the module it happened; our own
				// location (added by DescribeError) is the import site.
				if (!compileErr.IsNull()) {
					String where = ErrorTypes.ErrorLocation(compileErr);
					if (where == "") where = sourceName;
					return new IntrinsicResult(ErrorTypes.CompilerError(StringUtils.Format(
						"in {0}: {1}", where, compileErr.Message()), compileErr));
				}
				return new IntrinsicResult(Value.Null);   // empty module
			}
			// Push the module call; we will be re-invoked when it finishes.
			// moduleMain is the module's @main; nested functions are reachable
			// from its constant pool.
			ctx.vm.ManuallyPushCall(ctx.baseIndex, moduleMain);
			return new IntrinsicResult(Value.make_string(libname), false);
		};
	}
}

}
