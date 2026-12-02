// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompiledScripts.cs

#pragma once
#include "core_includes.h"
#include "forward_decs.g.h"
// CompiledScripts.cs
// How the command-line host uses .msc (compiled MiniScript) files: finding
// one beside a script, deciding whether it can be used, and writing them
// (for the --compile option).  The file format itself is in BytecodeFile.

#include "value.h"
#include "FuncDef.g.h"

namespace MiniScript {

// DECLARATIONS

// CompiledScripts: the policy for .msc files in this host.
// A script foo.ms may have a compiled form, foo.msc, beside it (made by
// `miniscript --compile foo.ms`).  When we run or import foo, we use foo.msc
// if it can be used: it was made by this exact version of MiniScript, and
// (if foo.ms is there) from foo.ms as it is now.  Otherwise we compile foo.ms
// as usual.  We never write .msc files except when asked to.
// A .msc that is there but can't be used, for any reason, is renamed to
// .msc-obsolete, with a warning.  Code we are ignoring should not stay where
// it might be packaged up and shipped (to fail there, or worse, to run stale
// code where the source is gone); and a file of that name that isn't ours at
// all would be overwritten by the next --compile anyway.
class CompiledScripts {

	// The compiled-file path for a source path: "foo.ms" -> "foo.msc".  A path
	// not ending in .ms (such as a shebang script, "foo") gets .msc added.
	public: static String BytecodePath(String sourcePath);

	// The source path for a compiled-file path: "foo.msc" -> "foo.ms".
	public: static String SourcePath(String bytecodePath);

	// Load the compiled file at bytecodePath, as a program (asImport false) or
	// a module to import (asImport true), if it is there and can be used.
	// fileName is what stack traces and error messages call the script, as if
	// it had been compiled from source.  If hasSource, source is the script's
	// source text, and the file is used only if it was compiled from that.
	// Returns the functions ([0] being @main; nothing roots them), or null if
	// there is no file or it can't be used.  In the latter case the file is
	// renamed (see above) and a warning printed.
	public: static List<FuncDef> TryLoad(String bytecodePath, Boolean asImport, String fileName, Boolean hasSource, String source);

	// Set aside a compiled file we can't use, by renaming it, and say so.
	private: static void Discard(String bytecodePath, String problem);

	// Compile the script at sourcePath, both as a program and as a module, into
	// a .msc file beside it (see BytecodePath).  Reports any problem (via
	// IOHelper.PrintErr) and returns false; or returns true on success.
	public: static Boolean CompileFile(String sourcePath);
}; // end of struct CompiledScripts

// INLINE METHODS

} // end of namespace MiniScript
