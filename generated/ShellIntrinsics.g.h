// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: ShellIntrinsics.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// ShellIntrinsics.cs - Intrinsics specific to the command-line shell environment.
// These are not part of the core MiniScript language; they are registered by the
// host app (App.cs) at startup via ShellIntrinsics.Init().

#include "value.h"
#include "GCManager.g.h"
#include <cstdio>

namespace MiniScript {

// DECLARATIONS

// State of one `exec` subprocess job, stored in ShellIntrinsics._execJobs.
struct ExecJob {
	public: Boolean InUse; // true from BeginExec until FinishExec returns the result
	public: Double EndTime; // VM elapsed time at which the job times out
	public: String Output; // captured stdout (C++ only; accumulated as it is read)
	public: String Errors; // captured stderr (C++ only; accumulated as it is read)
	#ifdef _WIN32
	public: void* ProcHandle;	// HANDLE of the child process
	public: void* OutPipe;		// HANDLE: read end of child's stdout (null once closed)
	public: void* ErrPipe;		// HANDLE: read end of child's stderr (null once closed)
	#else
	public: int Pid;			// child process ID
	public: int OutFd;			// read end of child's stdout pipe (-1 once closed)
	public: int ErrFd;			// read end of child's stderr pipe (-1 once closed)
	#endif
}; // end of struct ExecJob

class ShellIntrinsics {
	private: static List<String> _shellArgStrings;
	private: static Value _shellArgs;
	private: static PerProgram _env;
	private: static const String kDefaultImportPath;
	private: static List<ExecJob> _execJobs;
	private: static PerProgram _fileModule;
	private: static PerProgram _fileHandleClass;
	private: static PerProgram _rawDataClass;
	private: static Int32 _rdStart;
	private: static List<String> _rdKeys;
	private: static List<String> _fhKeys;
	private: static List<String> _fmKeys;
	private: static PerProgram _keyModule;
	private: static Int32 _keyStart;
	private: static List<String> _keyKeys;
	// `env`: each program's own map of environment variables (see PerProgram.cs).

	// Default import search path, used when MS_IMPORT_PATH is not already set in
	// the environment.  Variables are expanded at import time, not here.

	// exec state: one slot per job, indexed by the job handle.  A slot is freed
	// once FinishExec returns the job's result, and is then reused.

	// ── File module static fields ─────────────────────────────────────────────
	// Each program gets its own copy of these maps (see PerProgram.cs), so one
	// script's changes to `file`, `FileHandle` or `RawData` are not seen by others.

	// ── Key module static fields ──────────────────────────────────────────────

	// Platform-specific wrapper types for FileHandle and RawData.

	// Remember the shell arguments: everything in args from startIdx on.
	// Call this from App.MainProgram after parsing command-line options.
	// We keep the plain strings, because the Value list built from them is a
	// GC object that gets swept whenever the intrinsic caches are invalidated;
	// GetShellArgs rebuilds it on demand (as GetEnvMap does for `env`).
	public: static void SetShellArgs(List<String> args, Int32 startIdx);

	// Build and cache the shell-argument list.
	private: static Value GetShellArgs();

	// The running program's environment-variable map, built on first use.
	private: static Value GetEnvMap();

	// Build a fresh environment-variable map: a snapshot of the process
	// environment, as it is when a program first uses `env`.  The program's
	// changes to it reach the real environment only when it calls `exec`
	// (see SyncEnvMap).
	// C# reads System.Environment; C++ reads the POSIX environ array.
	private: static Value BuildEnvMap();

	// GC root callback — keep our cached Values alive.  (The module and env
	// maps are PerProgram values, kept alive by each program's namespace.)
	public: static void MarkRoots(object userData);

	// Drop cached values so they are rebuilt on next use.
	public: static void InvalidateCaches();

	// Push all entries in a program's env map to the real process environment.
	// Only called when the program has built one (i.e., has accessed `env`).
	private: static void SyncEnvMap(Value envMap);

	// Store a newly started job in a free slot of _execJobs (adding a slot if
	// none is free), and return its index, which serves as the job handle.
	private: static Int32 StoreExecJob(ExecJob job);

	// Launch a shell subprocess, capturing its stdout and stderr, and return a
	// job-index handle (as a double Value), or null if it could not be started.
	// The job times out when the VM's elapsed time reaches endTime.
	private: static Value BeginExec(String cmd, Double endTime);

	// Poll the job identified by `handle`, at VM elapsed time `now`.  Reads any
	// available output without blocking.  Returns done=true with the result map
	// when the subprocess has exited or timed out (freeing the job's slot), or
	// done=false with the same handle so the VM will call us again.
	private: static IntrinsicResult FinishExec(Value handle, Double now);

	// Split a string on a single-character (string) delimiter, returning all parts
	// (empty parts are skipped).
	private: static List<String> SplitOn(String s, String delim);

	// Split MS_IMPORT_PATH into its entries (empty entries are skipped).  Both
	// ';' and ':' separate entries on all platforms, except that a ':' forming a
	// Windows drive letter (the second character of an entry, as in "C:\lib") is
	// part of the path rather than a separator.
	private: static List<String> SplitImportPath(String s);

	// Expand shell variable references ($VAR, ${VAR}) in a path string,
	// looking up values in the cached env map.
	private: static String ExpandVariables(String path);

	// Try to read a source file. Returns the file contents if the file exists,
	// or null (empty string in C++) if it does not.  Used by the import intrinsic.
	private: static String TryReadSource(String path);

	// ── GCHandle finalizers ───────────────────────────────────────────────────

	private: static void FileHandleFinalizer(object userData);

	private: static void RawBufFinalizer(object userData);

	// ── CS-only buffer-access helpers ────────────────────────────────────────

	// ── RawData buffer helpers ────────────────────────────────────────────────

	// Allocate a GCHandle wrapping a zero-filled buffer of `size` bytes.
	private: static Value AllocRawBuf(Int32 size);

	// Return the byte length of the buffer in `handleVal`, or -1 if invalid.
	private: static Int32 GetRawBufLen(Value handleVal);

	// Return true if `v` is a RawData object: a map with the RawData class in
	// its __isa chain.  (Used to tell a bare `new RawData`, which has no buffer
	// yet, from some other map that merely lacks a _handle.)
	private: static Boolean IsRawData(Value v);

	// Copy `count` bytes from offset `srcOff` of the buffer in `srcHandle` to
	// offset `destOff` of the buffer in `destHandle`.  The caller has already
	// checked that both ranges lie within their buffers.  The two may be the
	// same buffer, with the ranges overlapping in any way: the result is as if
	// the source bytes were first copied somewhere else.
	private: static void RawCopy(Value srcHandle, Int32 srcOff, Value destHandle, Int32 destOff, Int32 count);

	// Allocate new buffer of `newSize` bytes, copy old data, update self._handle.
	private: static void ResizeRawBuf(Value self, Int32 newSize);

	// Resize a RawData to the size given by a script (via `resize` or `len=`),
	// returning null, or an error value if that is not a valid size.
	private: static Value ResizeRawData(Value self, Value newSize);

	// Create a new RawData instance map backed by `handleVal`.
	private: static Value NewRawDataInstance(Value handleVal);

	// ── RawData typed accessors ───────────────────────────────────────────────
	// Each getter returns -1 (or 0.0) on invalid handle/offset.
	// Each setter silently no-ops on invalid inputs.

	private: static Int32 RawGetByte(Value h, Int32 off);
	private: static void RawSetByte(Value h, Int32 off, Int32 val);
	private: static Int32 RawGetSByte(Value h, Int32 off);
	private: static void RawSetSByte(Value h, Int32 off, Int32 val);
	private: static Int32 RawGetU16(Value h, Int32 off, Boolean le);
	private: static void RawSetU16(Value h, Int32 off, Int32 val, Boolean le);
	private: static Int32 RawGetI16(Value h, Int32 off, Boolean le);
	private: static void RawSetI16(Value h, Int32 off, Int32 val, Boolean le);
	private: static Double RawGetU32(Value h, Int32 off, Boolean le);
	private: static void RawSetU32(Value h, Int32 off, Double dval, Boolean le);
	private: static Int32 RawGetI32(Value h, Int32 off, Boolean le);
	private: static void RawSetI32(Value h, Int32 off, Int32 val, Boolean le);
	private: static Double RawGetF32(Value h, Int32 off, Boolean le);
	private: static void RawSetF32(Value h, Int32 off, Double dval, Boolean le);
	private: static Double RawGetF64(Value h, Int32 off, Boolean le);
	private: static void RawSetF64(Value h, Int32 off, Double dval, Boolean le);
	private: static String RawGetUTF8(Value h, Int32 off, Int32 byteCount);
	private: static Int32 RawSetUTF8(Value h, Int32 off, String val);

	// ── FileHandle helpers ────────────────────────────────────────────────────

	// Return true if `mode` is one that MakeFileHandle supports.
	private: static Boolean IsValidFileMode(String mode);

	// Open a file and return a GCHandle value wrapping the native file handle.
	// Returns Value.Null on failure.  The mode must be a valid one.  Note that
	// "r+" (like its synonym "rw+") creates the file if needed, unlike in C.
	private: static Value MakeFileHandle(String path, String mode);

	// Close the file and mark the handle as closed (set Stream/f to null).
	private: static void CloseFileHandle(Value handleVal);

	private: static Boolean IsFileHandleOpen(Value handleVal);

	// Return true if the file is open in a mode that allows reading.
	private: static Boolean IsFileReadable(Value handleVal);

	private: static Int32 WriteToFile(Value handleVal, String data);

	// Read up to `charCount` characters (Unicode code points), or all remaining
	// if < 0.  Returns string; invalid UTF-8 becomes U+FFFD.
	// Strategy: first read charCount bytes, which is exactly right for ASCII.
	// Count the characters begun in that (every byte that is not a UTF-8
	// continuation byte), then read one byte per still-missing character, and
	// repeat.  Each round can't overshoot, since every character is at least
	// one byte.  Finally, if the last character was cut off, read just its
	// remaining continuation bytes.
	private: static String ReadFromFile(Value handleVal, Int32 charCount);

	// Read the next line, stripped of its line break (LF, CR, or CRLF, as in
	// FsReadLines).  Returns Value.Null at EOF, or if the file is not readable.
	private: static Value ReadLineFromFile(Value handleVal);

	private: static Int32 GetFilePosition(Value handleVal);

	private: static Boolean IsFileAtEnd(Value handleVal);

	private: static void SeekFilePosition(Value handleVal, Int32 pos);

	// ── Filesystem helpers ────────────────────────────────────────────────────

	private: static String FsCurrentDir();

	private: static Boolean FsSetDir(String path);

	private: static Value FsChildren(String path);

	private: static String FsBasename(String path);

	private: static String FsDirname(String path);

	private: static String FsChild(String parent, String child);

	private: static Boolean FsExists(String path);

	// Returns a map {path, isDirectory, size, date} or Value.Null if path not found.
	private: static Value FsInfo(String path);

	private: static Boolean FsMakeDir(String path);

	private: static Boolean FsIsDir(String path);

	// Return true if both paths lead to the same existing file or directory.
	// (C++ on Windows compares only the paths, so it misses some cases such as
	// hard links; but there, the system refuses to copy a file onto itself, so
	// that is an error rather than a loss of data.)
	private: static Boolean FsSameFile(String pathA, String pathB);

	// Find where a move or copy of oldPath to newPath should actually go: if
	// newPath is an existing directory, that is inside it, under the original name.
	private: static String FsDestPath(String oldPath, String newPath);

	private: static Boolean FsMove(String oldPath, String newPath);

	private: static Boolean FsCopy(String oldPath, String newPath);

	private: static Boolean FsDelete(String path);

	private: static Value FsReadLines(String path);

	// Write each item of a list (or a single non-list value) as a line of text,
	// converting to strings as needed.  Returns null on success, else an error.
	private: static Value FsWriteLines(String path, Value lines);

	private: static Value FsLoadRaw(String path);

	private: static Value FsSaveRaw(String path, Value rawDataMap);

	// ── File module lazy map builders ────────────────────────────────────────
	// These are called on first access, after Intrinsic.RegisterAll() has
	// assigned real function indices to all intrinsics.

	private: static Value GetRawDataClassMap();

	private: static Value BuildRawDataClassMap();

	private: static Value GetFileHandleClassMap();

	private: static Value BuildFileHandleClassMap();

	private: static Value GetFileModuleMap();

	private: static Value BuildFileModuleMap();

	// The result of a file function given null for a path it can't do without.
	private: static IntrinsicResult NullPathError();

	// Convert an optional argument to a string, where null means it was omitted ("").
	private: static String OptionalString(Value path);

	// ── File module init ──────────────────────────────────────────────────────

	// Register file/FileHandle/RawData intrinsics with internal names.
	// Maps are built lazily via Get*Map() on first access after RegisterAll().
	private: static void InitFileIntrinsics();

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
	private: static void AssertRawMode();

	// Return true if a keystroke is waiting, without blocking.
	private: static Boolean KeyAvailableImpl();

	// Block until a keystroke is available, then return its code. With raw=false,
	// editing keys are translated to portable UnifiedKey codes; with raw=true,
	// the platform-native byte/code is returned. Returns 0 for a consumed but
	// unrecognized sequence and -1 on end-of-input. The key is never echoed.
	private: static Int32 KeyGetImpl(Boolean raw);

	private: static Value GetKeyModuleMap();

	private: static Value BuildKeyModuleMap();

	private: static void InitKeyIntrinsics();
	private: static Double _dateTimeEpoch;

	// ── Date/time helpers ─────────────────────────────────────────────────────

	// Offset (in Unix-epoch seconds) of MiniScript's date-value epoch, which is
	// 2000-01-01 00:00:00 local time.  A MiniScript numeric date value plus this
	// offset gives seconds since the Unix epoch (the form FormatDate expects).
	private: static Double DateTimeEpoch();

	// Current time as seconds since the Unix epoch.
	private: static Double NowSeconds();

	// Register the date/time intrinsics (_dateVal and _dateStr, used by
	// lib/dateTime.ms).  Called by Init; public so that a host that does not
	// want the rest of the shell intrinsics can register just these.
	public: static void InitDateIntrinsics();

	// Register all shell intrinsics.  Must be called before any Interpreter is Reset.
	public: static void Init();
}; // end of struct ShellIntrinsics

// INLINE METHODS

} // end of namespace MiniScript
