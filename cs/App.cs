using System;
using System.Collections.Generic;
using System.Linq;	// only for ToList!
using System.Threading;
using MiniScript;

/*** BEGIN CPP_ONLY ***
#include "CodeEmitter.g.h"
#include "ErrorTypes.g.h"
#include "UnitTests.g.h"
#include "VM.g.h"
#include "value_string.h"
#include "dispatch_macros.h"
#include "VMVis.g.h"
#include "Assembler.g.h"
#include "Disassembler.g.h"
#include "Parser.g.h"
#include "CodeGenerator.g.h"
#include "StringUtils.g.h"
#include "IOHelper.g.h"
#include "Interpreter.g.h"
#include "Intrinsic.g.h" // ToDo: remove this once we've refactored set_FunctionIndexOffset away
#include "CoreIntrinsics.g.h"
#include "ShellIntrinsics.g.h"
#include "CompiledScripts.g.h"
#include "CompiledProgram.g.h"
#include "BytecodeFile.g.h"
#include "keyboard.h"
#include <thread>
#include <chrono>
#if USE_EDITLINE
#include "editline/editline.h"

// Editline key binding for Tab: insert 4 spaces.  (Its default, filename
// completion, is never appropriate in our REPL -- and makes a mess of pasted
// code indented with tabs.)
static el_status_t InsertTabSpaces() {
	return el_insert_string("    ");
}
#endif
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>	// for _NSGetExecutablePath
#include <stdlib.h>			// for realpath
#endif
#ifdef _WIN32
#include <windows.h>
#include <stdlib.h>
// POSIX setenv stub.  Uses _putenv_s (not SetEnvironmentVariableA) so that the
// CRT's environ array is updated too; ShellIntrinsics builds `env` from environ.
// Contract: we always ignore the return value and always want to overwrite a previous value
// ^^^^^^^^^ if either of these things change in the below code, this will need rewritten
void setenv(const char *name, const char *value, int overwrite) { _putenv_s(name, value); }
#endif
using namespace MiniScript;
*** END CPP_ONLY ***/

namespace MiniScript {

public struct App {
	public static bool debugMode = false;
	public static bool visMode = false;
	public static bool quietMode = false;
	public static bool testMode = false;
	public static bool interactiveMode = false;
	public static bool compileMode = false;

	// Length of one run slice (and so one GC tick), in seconds.  This matches
	// Mini Micro's 60 Hz frame, so the GC tuning reads the same in both hosts.
	public static double sliceSeconds = 1.0 / 60.0;

	public static void MainProgram(List<String> args) {
		// CPP: value_init_constants();
		CoreIntrinsics.hostVersion = "2.0.0";
		CoreIntrinsics.hostName = "Command-Line";
		/*** BEGIN CPP_ONLY ***
		#if _WIN32 || _WIN64
			CoreIntrinsics::hostName = "Command-Line (Windows)";
		#elif defined(__APPLE__) || defined(__FreeBSD__)
			CoreIntrinsics::hostName = "Command-Line (Unix)";
		#else
			CoreIntrinsics::hostName = "Command-Line (Linux)";
		#endif
		*** END CPP_ONLY ***/
		CoreIntrinsics.hostInfo = "https://miniscript.org/cmdline/";
		
		GCManager.Init();
		ErrorTypes.Init();
		ShellIntrinsics.Init();

		// Parse command-line options.  Option parsing stops at the first
		// non-option argument (the script path), so anything after that is
		// passed through to the script rather than interpreted by us.
		String progName = GetPathFilename(args[0]);
		Int32 fileArgIndex = -1;
		String inlineCode = null;
		Int32 argIdx = 1;
		while (argIdx < args.Count) {
			String arg = args[argIdx];
			if (arg == "--") {
				// Explicit end of options; whatever follows is the script.
				argIdx++;
				break;
			}
			// A bare "-", or anything not starting with "-", ends option parsing.
			if (arg.Length < 2 || arg[0] != '-') break;

			if (arg[1] == '-') {
				// Long option.
				if (arg == "--help") { PrintUsage(progName); return; }
				else if (arg == "--version") { PrintVersion(); return; }
				else if (arg == "--debug") debugMode = true;
				else if (arg == "--test") testMode = true;
				else if (arg == "--vis") visMode = true;
				else if (arg == "--quiet") quietMode = true;
				else if (arg == "--interactive") interactiveMode = true;
				else if (arg == "--compile") compileMode = true;
				else { UsageError(progName, StringUtils.Format("unknown option: {0}", arg)); return; }
				argIdx++;
			} else {
				// Short option, possibly a cluster like -dq.
				bool consumedNext = false;
				Int32 j = 1;
				while (j < arg.Length) {
					String ch = arg.Substring(j, 1);
					if (ch == "h" || ch == "?") { PrintUsage(progName); return; }
					else if (ch == "v") { PrintVersion(); return; }
					else if (ch == "d") debugMode = true;
					else if (ch == "q") quietMode = true;
					else if (ch == "i") interactiveMode = true;
					else if (ch == "c") {
						// The rest of this argument is the code; if there is no
						// rest, the code is the next argument.
						if (j + 1 < arg.Length) {
							inlineCode = arg.Substring(j + 1);
						} else if (argIdx + 1 < args.Count) {
							inlineCode = args[argIdx + 1];
							consumedNext = true;
						} else {
							UsageError(progName, "option -c requires an argument");
							return;
						}
						break;
					} else {
						UsageError(progName, StringUtils.Format("unknown option: -{0}", ch));
						return;
					}
					j++;
				}
				argIdx++;
				if (consumedNext) argIdx++;
				// -c consumes the rest of the command line: everything after the
				// code is an argument for the code, even if it looks like an
				// option.  (Same as python -c.)
				if (inlineCode != null) break;
			}
		}

		// With --compile, whatever remains is the scripts to compile.
		if (compileMode) {
			if (inlineCode != null || argIdx >= args.Count) {
				UsageError(progName, "--compile requires one or more script files");
				return;
			}
			Boolean allOK = true;
			for (Int32 i = argIdx; i < args.Count; i++) {
				if (!CompiledScripts.CompileFile(args[i])) allOK = false;
			}
			if (!allOK) DoExit(1);
			return;
		}

		// Whatever remains is the script path (unless we have inline code)
		// followed by the script's own arguments.  shellArgs[0] is the script
		// path (as in MS1), or "-c" for inline code (as in Python's sys.argv),
		// so the script's own arguments always start at shellArgs[1].
		if (inlineCode == null && argIdx < args.Count) fileArgIndex = argIdx;
		List<String> shellArgStrings = new List<String>();
		if (inlineCode != null) shellArgStrings.Add("-c");
		for (Int32 i = argIdx; i < args.Count; i++) shellArgStrings.Add(args[i]);
		ShellIntrinsics.SetShellArgs(shellArgStrings, 0);

		// The startup banner is for interactive use only: it appears when we're
		// about to enter the REPL, and not when running a script or -c code.
		// (With -i, it appears later, after the script and before the REPL.)
		bool enteringREPL = (inlineCode == null && fileArgIndex == -1 && !testMode);
		if (enteringREPL && !quietMode) PrintBanner();

		if (testMode) {
			IOHelper.Print("Running unit tests...");
			if (!UnitTests.RunAll()) return;
			IOHelper.Print("Unit tests complete.");

			IOHelper.Print("Running integration tests...");
			if (!RunIntegrationTests("tests/testSuite.txt")) {
				IOHelper.Print("Some integration tests failed.");
//				return;
			}
			IOHelper.Print("Integration tests complete.");
		}
		
		// Set MS_SCRIPT_DIR and MS_EXE_DIR so import can find library files.
		//*** BEGIN CS_ONLY ***
		// (AppContext.BaseDirectory is the app's own folder, even when launched
		// via `dotnet run` or `dotnet foo.dll`, where MainModule is dotnet itself.)
		String exeDir = System.AppContext.BaseDirectory;
		if (String.IsNullOrEmpty(exeDir)) exeDir = ".";
		else exeDir = System.IO.Path.TrimEndingDirectorySeparator(exeDir);
		System.Environment.SetEnvironmentVariable("MS_EXE_DIR", exeDir);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		{
			char exePath[1024] = {0};
			#ifdef _WIN32
				GetModuleFileNameA(nullptr, exePath, sizeof(exePath));
			#elif defined(__APPLE__)
				// _NSGetExecutablePath does not resolve symlinks (unlike
				// /proc/self/exe on Linux), so follow up with realpath.
				char rawPath[1024] = {0};
				uint32_t size = sizeof(rawPath);
				if (_NSGetExecutablePath(rawPath, &size) != 0 || !realpath(rawPath, exePath)) {
					exePath[0] = '.'; exePath[1] = '\0';
				}
			#else
				ssize_t len = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
				if (len < 0) { exePath[0] = '.'; exePath[1] = '\0'; }
			#endif
			String exePathStr(exePath);
			Int32 sep = exePathStr.LastIndexOf('/');
			Int32 sep2 = exePathStr.LastIndexOf('\\');
			if (sep2 > sep) sep = sep2;
			String exeDir = (sep >= 0) ? exePathStr.Substring(0, sep) : String(".");
			setenv("MS_EXE_DIR", exeDir.c_str(), 1);
		}
		*** END CPP_ONLY ***/

		// Default MS_SCRIPT_DIR to the current directory; overridden below for script files.
		//*** BEGIN CS_ONLY ***
		System.Environment.SetEnvironmentVariable("MS_SCRIPT_DIR",
			System.IO.Directory.GetCurrentDirectory());
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		setenv("MS_SCRIPT_DIR", ".", 1);
		*** END CPP_ONLY ***/

		// Handle inline code (-c), file argument, or REPL.  With -i, the
		// interpreter that ran the script (or -c code) is kept and handed to the
		// REPL, so the script's globals are still there to inspect.
		Interpreter interp = null;
		if (inlineCode != null) {
			if (debugMode) IOHelper.Print(StringUtils.Format("Compiling: {0}", inlineCode));
			interp = CreateInterpreter();
			interp.Reset(inlineCode);
			RunInterpreter(interp);
		} else if (fileArgIndex != -1) {
			String filePath = args[fileArgIndex];
			//*** BEGIN CS_ONLY ***
			System.Environment.SetEnvironmentVariable("MS_SCRIPT_DIR",
				System.IO.Path.GetDirectoryName(System.IO.Path.GetFullPath(filePath)));
			//*** END CS_ONLY ***
			/*** BEGIN CPP_ONLY ***
			{
				String fp(filePath.c_str());
				Int32 sep = fp.LastIndexOf('/');
				Int32 sep2 = fp.LastIndexOf('\\');
				if (sep2 > sep) sep = sep2;
				String scriptDir = (sep >= 0) ? fp.Substring(0, sep) : String(".");
				setenv("MS_SCRIPT_DIR", scriptDir.c_str(), 1);
			}
			*** END CPP_ONLY ***/
			interp = CreateInterpreter();
			if (!filePath.EndsWith(".msa")) {
				// Source file (.ms or any other extension, including none, as is
				// usual for a shebang script), or its compiled form (.msc).  We
				// use the compiled form if it is there and can be used (see
				// CompiledScripts); otherwise read, join, and compile the source.
				String sourcePath = filePath;
				String bytecodePath = CompiledScripts.BytecodePath(filePath);
				if (filePath.EndsWith(".msc")) {
					bytecodePath = filePath;
					sourcePath = CompiledScripts.SourcePath(filePath);
				}
				Boolean hasSource = IOHelper.FileExists(sourcePath);
				Boolean hadBytecode = IOHelper.FileExists(bytecodePath);
				String source = "";
				Int32 lineCount = 0;
				if (hasSource) {
					if (debugMode) IOHelper.Print(StringUtils.Format("Reading source file: {0}", sourcePath));
					List<String> lines = IOHelper.ReadFile(sourcePath);
					lineCount = lines.Count;
					source = String.Join("\n", lines);
				}
				interp.SourceFile = GetPathFilename(sourcePath);
				List<FuncDef> loaded = CompiledScripts.TryLoad(bytecodePath, false, interp.SourceFile, hasSource, source);
				if (loaded != null) {
					if (debugMode) IOHelper.Print(StringUtils.Format("Loaded compiled file: {0}", bytecodePath));
					interp.Reset(new CompiledProgram(loaded));
					RunInterpreter(interp);
				} else if (hasSource && lineCount > 0) {
					if (debugMode) IOHelper.Print(StringUtils.Format("Parsing {0} lines...", lineCount));
					interp.Reset(source);
					RunInterpreter(interp);
				} else if (hasSource) {
					IOHelper.Print("No lines read from file.");
				} else if (hadBytecode) {
					IOHelper.PrintErr(StringUtils.Format("Error: could not run {0}", bytecodePath));
				} else {
					IOHelper.Print(StringUtils.Format("Error: could not open file {0}", filePath));
				}
			} else {
				// Assembly file (.msa)
				List<FuncDef> functions = AssembleFile(filePath);
				if (functions != null) {
					interp.Reset(functions);
					RunInterpreter(interp);
				}
			}
		}

		if (interp != null) {
			// We ran a script or -c code; continue into the REPL only with -i.
			// There, `exit` ends just the script (as in Python), so clear the
			// request before the REPL starts polling for one of its own.
			if (interactiveMode) {
				if (interp.vm != null) interp.vm.ClearExitRequest();
				IOHelper.Print("");	// separate the script's output from the REPL
				if (!quietMode) PrintBanner();
				RunREPL(interp);
			} else if (interp.ExitRequested()) {
				DoExit(interp.ExitCode());
			}
		} else if (!testMode) {
			// No file or inline code: enter REPL mode
			RunREPL(null);
		}
	}

	// Print the startup banner shown on entering the REPL.
	private static void PrintBanner() {
		/*** BEGIN CPP_ONLY ***
		#if VM_USE_COMPUTED_GOTO
		#define VARIANT "(goto)"
		#else
		#define VARIANT "(switch)"
		#endif
		*** END CPP_ONLY ***/
		IOHelper.Print("MiniScript 2.0", TextStyle.Strong);
		IOHelper.Print(
			"Build: C# version", // CPP: "Build: C++ " VARIANT " version, built " __DATE__ " " __TIME__,
			TextStyle.Subdued
		);
		IOHelper.Print("Enter !help for REPL help.", TextStyle.Subdued);
	}

	// Print usage/help text to standard output.
	private static void PrintUsage(String progName) {
		IOHelper.Print(StringUtils.Format("Usage: {0} [options] [script.ms [args...]]", progName));
		IOHelper.Print("");
		IOHelper.Print("With no script and no -c, starts an interactive REPL.");
		IOHelper.Print("");
		IOHelper.Print("Options:");
		IOHelper.Print("  -c CODE        run CODE directly instead of a script file");
		IOHelper.Print("  -d, --debug    print diagnostic detail while compiling and running");
		IOHelper.Print("  -i, --interactive");
		IOHelper.Print("                 enter the REPL after running the script or -c code");
		IOHelper.Print("  -q, --quiet    suppress the startup banner in the REPL");
		IOHelper.Print("      --compile FILE...");
		IOHelper.Print("                 compile each script FILE.ms to FILE.msc, and exit");
		IOHelper.Print("      --vis      run with VM visualization");
		IOHelper.Print("      --test     run the unit and integration test suites");
		IOHelper.Print("  -h, --help     show this help and exit");
		IOHelper.Print("  -v, --version  show version information and exit");
		IOHelper.Print("");
		IOHelper.Print("Options must precede the script path (or the -c code); everything after");
		IOHelper.Print("that is passed along as arguments, and is available via shellArgs.  Use");
		IOHelper.Print("-- to end options, for a script whose name begins with a dash.");
		IOHelper.Print(StringUtils.Format("See {0} for more.", CoreIntrinsics.hostInfo));
	}

	// Print version information to standard output.
	private static void PrintVersion() {
		IOHelper.Print(StringUtils.Format("MiniScript {0}", CoreIntrinsics.hostVersion));
		IOHelper.Print(
			"Build: C# version", // CPP: "Build: C++ " VARIANT " version, built " __DATE__ " " __TIME__,
			TextStyle.Subdued
		);
		IOHelper.SetStyle(TextStyle.Normal);
	}

	// Report a command-line usage error on stderr and exit with status 2.
	private static void UsageError(String progName, String message) {
		IOHelper.PrintErr(StringUtils.Format("{0}: {1}", progName, message));
		IOHelper.PrintErr(StringUtils.Format("Try '{0} --help' for more information.", progName));
		System.Environment.Exit(2); // CPP: exit(2);
	}

	// Exit the process with the code the `exit` intrinsic recorded on the VM.
	private static void DoExit(Int32 exitCode) {
		System.Environment.Exit(exitCode); // CPP: exit(exitCode);
	}

	// Return just the filename portion of a path (e.g. "/foo/bar.ms" -> "bar.ms").
	private static String GetPathFilename(String filePath) {
		//*** BEGIN CS_ONLY ***
		return System.IO.Path.GetFileName(filePath);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		int pos = filePath.LastIndexOf('/');
		int pos2 = filePath.LastIndexOf('\\');
		if (pos2 >= 0 && (pos < 0 || pos2 > pos)) pos = pos2;
		return (pos >= 0) ? filePath.Substring(pos + 1) : filePath;
		*** END CPP_ONLY ***/
	}

	// Create an Interpreter with standard output wiring
	private static Interpreter CreateInterpreter() {
		Interpreter interp = new Interpreter();
		interp.standardOutput = (String s, bool addLineBreak) => { if (addLineBreak) IOHelper.Print(s); else IOHelper.PrintNoCR(s); }; // CPP:
		// CPP: interp.set_standardOutput([](String s, Boolean addLineBreak) { if (addLineBreak) IOHelper::Print(s); else IOHelper::PrintNoCR(s); });
		interp.errorOutput = (String s, bool eol) => { IOHelper.Print(s); }; // CPP:
		// CPP: interp.set_errorOutput([](String s, Boolean) { IOHelper::Print(s); });
		return interp;
	}

	// Assemble an assembly file (.msa) to a list of functions
	private static List<FuncDef> AssembleFile(String filePath) {
		if (debugMode) IOHelper.Print(StringUtils.Format("Reading assembly file: {0}", filePath));

		List<String> lines = IOHelper.ReadFile(filePath);
		if (lines.Count == 0) {
			IOHelper.Print("No lines read from file.");
			return null;
		}

		if (debugMode) IOHelper.Print(StringUtils.Format("Assembling {0} lines...", lines.Count));
		Assembler assembler = new Assembler();

		// Assemble the code
		assembler.Assemble(lines);

		// Check for assembly errors
		if (assembler.HasError) {
			IOHelper.Print("Assembly failed with errors.");
			return null;
		}

		if (debugMode) IOHelper.Print("Assembly complete.");

		return assembler.Functions;
	}

	// Run integration tests from a test suite file
	public static bool RunIntegrationTests(String filePath) {
		List<String> lines = IOHelper.ReadFile(filePath);
		if (lines.Count == 0) {
			IOHelper.Print(StringUtils.Format("Could not read test file: {0}", filePath));
			return false;
		}

		Int32 testCount = 0;
		Int32 passCount = 0;
		Int32 failCount = 0;

		// Parse and run tests
		List<String> inputLines = new List<String>();
		List<String> expectedLines = new List<String>();
		bool inExpected = false;
		Int32 testStartLine = 0;

		for (Int32 i = 0; i < lines.Count; i++) {
			String line = lines[i];

			// Lines starting with ==== are comments/separators
			if (line.StartsWith("====")) {
				// If we have a pending test, run it
				if (inputLines.Count > 0) {
					testCount++;
					bool passed = RunSingleTest(inputLines, expectedLines, testStartLine);
					if (passed) {
						passCount++;
					} else {
						failCount++;
					}
				}
				// Reset for next test
				inputLines = new List<String>();
				expectedLines = new List<String>();
				inExpected = false;
				testStartLine = i + 2;  // Next line after this comment
				continue;
			}

			// Lines starting with ---- separate input from expected output
			if (line.StartsWith("----")) {
				inExpected = true;
				continue;
			}

			// Accumulate lines
			if (inExpected) {
				expectedLines.Add(line);
			} else {
				inputLines.Add(line);
			}
		}

		// Handle final test if file doesn't end with ====
		if (inputLines.Count > 0) {
			testCount++;
			bool passed = RunSingleTest(inputLines, expectedLines, testStartLine);
			if (passed) {
				passCount++;
			} else {
				failCount++;
			}
		}

		// Report results
		IOHelper.Print(StringUtils.Format("Integration tests: {0} passed, {1} failed, {2} total",
			passCount, failCount, testCount));

		return failCount == 0;
	}

	// Run a single integration test
	private static bool RunSingleTest(List<String> inputLines, List<String> expectedLines, Int32 lineNum) {
		// Join input lines into source code
		String source = String.Join("\n", inputLines);

		// Skip empty tests
		if (String.IsNullOrEmpty(source.Trim())) return true;

		// Set up print output capture
		List<String> printOutput = new List<String>();
		// CPP: static List<String> gPrintOutput;
		// CPP: gPrintOutput = printOutput;  // Use global reference

		// Compile and run via Interpreter
		Interpreter interp = new Interpreter();
		interp.standardOutput = (String s, bool addLineBreak) => { printOutput.Add(s); }; // CPP:
		// CPP: interp.set_standardOutput([](String s, Boolean) { gPrintOutput.Add(s); });
		interp.errorOutput = (String s, bool eol) => { printOutput.Add(s); }; // CPP:
		// CPP: interp.set_errorOutput([](String s, Boolean) { gPrintOutput.Add(s); });
		interp.Reset(source);
		interp.RunUntilDone(60, false);	// run to completion, through any waits

		// Get expected output (join lines, trim trailing empty lines)
		String expected = String.Join("\n", expectedLines).Trim();

		// Get actual output from print statements
		String actual = String.Join("\n", printOutput).Trim();

		if (actual != expected) {
			IOHelper.Print(StringUtils.Format("FAIL (line {0}): {1}", lineNum, source));
			IOHelper.Print(StringUtils.Format("Expected:\n{0}", expected));
			IOHelper.Print(StringUtils.Format("Actual:  \n{0}", actual));
			return false;
		}

		// Run it again, after a round trip through the bytecode file format
		// (see BytecodeFile): code loaded from a .msc must behave exactly as if
		// compiled from source.  It's compiled under another file name, which
		// loading changes back to the name the test ran under (none).
		Value buildErr;
		List<Byte> bytes = BytecodeFile.Build(source, "elsewhere.ms", out buildErr);
		if (bytes == null) return true;		// a compile error, already checked above
		String problem;
		CompiledProgram loaded = BytecodeFile.Load(bytes, false, "", true, source, out problem);
		if (loaded == null) {
			IOHelper.Print(StringUtils.Format("FAIL (line {0}, bytecode load): {1}", lineNum, problem));
			return false;
		}
		printOutput = new List<String>();
		// CPP: gPrintOutput = printOutput;
		Interpreter interp2 = new Interpreter();
		interp2.standardOutput = (String s, bool addLineBreak) => { printOutput.Add(s); }; // CPP:
		// CPP: interp2.set_standardOutput([](String s, Boolean) { gPrintOutput.Add(s); });
		interp2.errorOutput = (String s, bool eol) => { printOutput.Add(s); }; // CPP:
		// CPP: interp2.set_errorOutput([](String s, Boolean) { gPrintOutput.Add(s); });
		interp2.Reset(loaded);
		interp2.RunUntilDone(60, false);
		interp2.Reset();
		loaded.Release();
		actual = String.Join("\n", printOutput).Trim();
		if (actual != expected) {
			IOHelper.Print(StringUtils.Format("FAIL (line {0}, from bytecode): {1}", lineNum, source));
			IOHelper.Print(StringUtils.Format("Expected:\n{0}", expected));
			IOHelper.Print(StringUtils.Format("Actual:  \n{0}", actual));
			return false;
		}

		return true;
	}

	// Run an Interpreter that has already been compiled or loaded with functions.
	private static void RunInterpreter(Interpreter interp) {
		interp.Compile();
		VM vm = interp.vm;
		if (vm == null) return;		// compilation error (already reported)

		// Debug: disassemble and print
		if (debugMode) {
			List<FuncDef> functions = vm.GetFunctions();
			IOHelper.Print("Disassembly:\n");
			List<String> disassembly = Disassembler.Disassemble(functions, true);
			for (Int32 i = 0; i < disassembly.Count; i++) {
				IOHelper.Print(disassembly[i]);
			}

			IOHelper.Print(StringUtils.Format("Found {0} functions:", functions.Count));
			for (Int32 i = 0; i < functions.Count; i++) {
				FuncDef func = functions[i];
				IOHelper.Print(StringUtils.Format("  {0}: {1} instructions, {2} constants, MaxRegs={3}",
					func.Name, func.Code.Count, func.Constants.Count, func.MaxRegs));
			}

			IOHelper.Print("");
			IOHelper.Print("Executing @main with VM...");
		}

		Value result = Value.Null;

		if (visMode) {
			VMVis vis = new VMVis(vm);
			vis.ClearScreen();
			while (vm.IsRunning) {
				vis.UpdateDisplay();
				String cmd;
				if (!IOHelper.TryInput("Command: ", out cmd)) return;  // EOF: nothing more to drive us
				if (String.IsNullOrEmpty(cmd)) cmd = "step";
				if (cmd[0] == 'q') return;
				if (cmd[0] == 's') {
					vm.yielding = false;
					result = vm.Run(1);
					continue;
				} else {
					IOHelper.Print("Available commands:");
					IOHelper.Print("q[uit] -- Quit to shell");
					IOHelper.Print("s[tep] -- single-step VM");
//					IOHelper.Print("gcmark -- run GC mark and show reachable objects (C++ only)");
//					IOHelper.Print("interndump -- dump interned strings table (C++ only)");
				}
				IOHelper.Input("\n(Press Return.)");
				vis.ClearScreen();
			}
		} else {
			vm.DebugMode = debugMode;
			// Run in frame-sized slices; each RunUntilDone call is also a GC
			// tick.  RunUntilDone clears vm.yielding on each call, returns early
			// when the script yields (so we can sleep a moment), and reports any
			// runtime error through interp.errorOutput.
			while (vm.IsRunning) {
				interp.RunUntilDone(sliceSeconds);
				if (vm.IsRunning && vm.yielding) {
					Thread.Sleep(1);	// CPP: std::this_thread::sleep_for(std::chrono::milliseconds(1));
				}
			}
			result = vm.GetStackValue(0);	// @main's r0
		}

		if (vm.Error.IsNull()) {
			// Diagnostic trailer: like the banner, this is not program output,
			// so it appears only under --debug.
			if (debugMode) {
				IOHelper.Print("\nVM execution complete. Result in r0:");
				IOHelper.Print(StringUtils.Format("\x1b[1;93m{0}\x1b[0m", result)); // (bold bright yellow)
			}
		} else if (visMode) {
			vm.ReportRuntimeError();	// (otherwise, RunUntilDone already reported it)
		}
	}

	// Get one line of REPL input.  Builds the history-aware prompt, handles !
	// metacommands, and sets `line` to the line to hand to the interpreter.
	// Returns false on EOF.  (We can't signal EOF with a null line, because on
	// the C++ side an empty line -- which is perfectly valid -- is also null.)
	private static Boolean GetREPLInput(Interpreter interp, out String line) {
		line = null;
		String input;
		while (true) {
			// Build prompt: " _in[N]: " for a fresh line, or a matching-width
			// continuation prompt whose spaces align with the _in prompt.
			Int32 idx = CoreIntrinsics.replInList.ListCount();
			String prompt;
			if (interp.NeedMoreInput()) {
				// Width of " _in[N]: " = 8 + digits(N).  Use (3+digits(N)) spaces before "...:".
				String idxStr = StringUtils.Format("{0}", idx);
				String padding = StringUtils.Spaces(idxStr.Length + 3);
				prompt = padding + "...:   ";
			} else {
				prompt = StringUtils.Format(" _in[{0}]: ", idx);
				IOHelper.Print("");  // blank line before the input prompt
			}

			// Read one raw line.  Ctrl-C here abandons any partial (multi-line)
			// input and prompts again.  (TryInput reports it as EOF, leaving the
			// cursor after the terminal's "^C" echo; editline returns an empty
			// line, having already moved to a new line.)
			//*** BEGIN CS_ONLY ***
			if (!IOHelper.TryInput(prompt, out input, TextStyle.Subdued, TextStyle.Normal)) {
				if (!IOHelper.InterruptRequested()) return false;
				IOHelper.Print("");
				CancelREPLInput(interp);
				continue;
			}
			//*** END CS_ONLY ***
			/*** BEGIN CPP_ONLY ***
			// A script may have left the terminal in raw mode (via the `key` module).
			Keyboard::EnterCookedMode();
			#if USE_EDITLINE
			String styledPrompt = IOHelper::GetStyleTermCode(TextStyle::Subdued) + prompt +
			  IOHelper::GetStyleTermCode(TextStyle::Normal);
			char* rawLine = readline(styledPrompt.c_str());
			IOHelper::NoteStyleSet(TextStyle::Normal);
			if (!rawLine) return false;
			input = rawLine;
			if (rawLine[0] != '\0') add_history(rawLine);
			free(rawLine);
			if (IOHelper::InterruptRequested()) {
				CancelREPLInput(interp);
				continue;
			}
			#else
			if (!IOHelper::TryInput(prompt, &input, TextStyle::Subdued, TextStyle::Normal)) {
				if (!IOHelper::InterruptRequested()) return false;
				IOHelper::Print("");
				CancelREPLInput(interp);
				continue;
			}
			#endif
			*** END CPP_ONLY ***/

			// Handle ! metacommands (only valid on the first line of an interaction).
			if (!interp.NeedMoreInput() && input.Length > 0 && input[0] == '!') {
				String meta = input.Substring(1).Trim();
				// !help — show available metacommands
				if (meta == "help" || meta == "") {
					IOHelper.Print("REPL metacommands (prefix with !):", TextStyle.Subdued);
					IOHelper.Print("  !help           show this help", TextStyle.Subdued);
					IOHelper.Print("  !?              show recent history", TextStyle.Subdued);
					IOHelper.Print("  !? [N]          show last N history entries", TextStyle.Subdued);
					IOHelper.Print("  !? [word]       show history entries containing word", TextStyle.Subdued);
					IOHelper.Print("  !? [N] [word]   show last N entries containing word", TextStyle.Subdued);
					IOHelper.Print("  !N              replay history entry N", TextStyle.Subdued);
					IOHelper.Print("  !-N             replay the Nth most recent entry", TextStyle.Subdued);
					continue; // prompt again
				}
				// !? [count] [search] — show history
				if (meta.StartsWith("?")) {
					HandleHistorySearch(meta.Substring(1).Trim());
					continue; // prompt again
				}
				// !N or !-N — replay a prior input
				String recalled = RecallInput(meta);
				if (recalled == null) {
					IOHelper.Print(StringUtils.Format("No such history entry: {0}", meta), TextStyle.Error);
					continue;
				}
				IOHelper.Print(recalled, TextStyle.Subdued); // show what we're replaying
				line = recalled;
				return true;
			}

			line = input;
			return true;
		}
		// CPP: return false;	// unreachable; silences compiler warning
	}

	// Handle a Ctrl-C at the REPL prompt: forget the interrupt, and throw away
	// any partial (multi-line) input accumulated so far.
	private static void CancelREPLInput(Interpreter interp) {
		IOHelper.ClearInterrupt();
		interp.Stop();
	}

	// Parse a non-negative integer from a string.  Returns -1 on failure.
	private static Int32 ParseInt(String s) {
		if (s.Length == 0) return -1;
		Int32 result = 0;
		for (Int32 ci = 0; ci < s.Length; ci++) {
			Int32 d = (Int32)s[ci] - (Int32)'0'; // CPP: Int32 d = (Int32)(unsigned char)s[ci] - (Int32)'0';
			if (d < 0 || d > 9) return -1;
			result = result * 10 + d;
		}
		return result;
	}

	// Display REPL input history entries matching an optional count and search term.
	// metaRest is everything after "!?" with leading whitespace stripped.
	private static void HandleHistorySearch(String metaRest) {
		Int32 count = 15;
		String search = null;

		// Parse optional leading integer count, then optional search term.
		Int32 spacePos = metaRest.IndexOf(' ');
		String firstWord = spacePos >= 0 ? metaRest.Substring(0, spacePos) : metaRest;
		Int32 parsed = ParseInt(firstWord);
		if (parsed > 0) {
			count = parsed;
			String rest = spacePos >= 0 ? metaRest.Substring(spacePos + 1).Trim() : "";
			if (rest.Length > 0) search = rest;
		} else if (metaRest.Length > 0) {
			search = metaRest;
		}

		Int32 total = CoreIntrinsics.replInList.ListCount();
		// First pass (backward): find the oldest index among the last `count` matches.
		Int32 remaining = count;
		Int32 firstIdx = total;
		for (Int32 i = total - 1; i >= 0 && remaining > 0; i--) {
			String entry = CoreIntrinsics.replInList.ListGet(i).AsCString();
			if (search != null && entry.IndexOf(search) < 0) continue;
			remaining--;
			firstIdx = i;
		}
		// Second pass (forward): display in ascending order.
		Int32 shown = 0;
		for (Int32 i = firstIdx; i < total && shown < count; i++) {
			String entry = CoreIntrinsics.replInList.ListGet(i).AsCString();
			if (search != null && entry.IndexOf(search) < 0) continue;
			IOHelper.Print(StringUtils.Format(" _in[{0}]: {1}", i, entry), TextStyle.Subdued);
			shown++;
		}
		if (shown == 0) IOHelper.Print("(no matching history)", TextStyle.Subdued);
	}

	// Recall a history entry by index string ("5", "-2", etc.).
	// Returns the source string, or null if the index is out of range.
	private static String RecallInput(String indexStr) {
		Int32 total = CoreIntrinsics.replInList.ListCount();
		if (total == 0) return null;
		bool negative = indexStr.Length > 0 && indexStr[0] == '-';
		Int32 idx = ParseInt(negative ? indexStr.Substring(1) : indexStr);
		if (idx < 0) return null;
		if (negative) idx = total - idx;
		if (idx < 0 || idx >= total) return null;
		return CoreIntrinsics.replInList.ListGet(idx).AsCString();
	}

	// Return whether the given REPL input is a bare import: just `import`
	// followed by a string literal (optionally in parentheses), and optionally
	// a trailing comment.  For such input, the REPL summarizes a map result
	// rather than displaying the whole module.
	private static Boolean IsBareImport(String input) {
		String s = input.Trim();
		Int32 len = s.Length;
		if (!s.StartsWith("import")) return false;
		Int32 i = 6;
		while (i < len && Lexer.IsWhiteSpace(s[i])) i++;
		Boolean paren = false;
		if (i < len && s[i] == '(') {
			paren = true;
			i++;
			while (i < len && Lexer.IsWhiteSpace(s[i])) i++;
		}
		// Next must be a string literal (in which "" is an escaped quote).
		if (i >= len || s[i] != '"') return false;
		i++;
		while (true) {
			if (i >= len) return false;
			if (s[i] == '"') {
				if (i + 1 < len && s[i + 1] == '"') {
					i += 2;
					continue;
				}
				i++;
				break;
			}
			i++;
		}
		while (i < len && Lexer.IsWhiteSpace(s[i])) i++;
		if (paren) {
			if (i >= len || s[i] != ')') return false;
			i++;
			while (i < len && Lexer.IsWhiteSpace(s[i])) i++;
		}
		if (i == len) return true;
		return i + 1 < len && s[i] == '/' && s[i + 1] == '/';
	}

	// Return a count and noun, e.g. "1 function" or "3 functions".
	private static String CountNoun(Int32 count, String noun) {
		if (count == 1) return StringUtils.Format("1 {0}", noun);
		return StringUtils.Format("{0} {1}s", count, noun);
	}

	// Summarize a (non-empty) map by the types of its values, e.g.
	// "(map with 4 functions, 3 maps, and 12 other values)".
	private static String SummarizeMap(Value map) {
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

	// Run the interactive REPL.  Pass an Interpreter that has already run a
	// script (for -i) to continue in that script's namespace, or null to start
	// fresh.
	private static void RunREPL(Interpreter interp) {
		CoreIntrinsics.replInList = Value.make_list(0);
		CoreIntrinsics.replOutList = Value.make_list(0);

		if (interp == null) interp = new Interpreter();
		//*** BEGIN CS_ONLY ***
		interp.standardOutput = (String s, bool eol) => { IOHelper.Print(s, TextStyle.Strong); };
		interp.errorOutput = (String s, bool eol) => { IOHelper.Print(s, TextStyle.Error); };
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		interp.set_standardOutput([](String s, Boolean) { IOHelper::Print(s, TextStyle::Strong); });
		interp.set_errorOutput([](String s, Boolean) { IOHelper::Print(s, TextStyle::Error); });
		*** END CPP_ONLY ***/

		// Ctrl-C stops the current run (or abandons the current input) and
		// returns to the prompt, rather than ending the process.
		IOHelper.EnableInterruptHandling();
		/*** BEGIN CPP_ONLY ***
		#if USE_EDITLINE
		el_bind_key('\t', InsertTabSpaces);
		#endif
		*** END CPP_ONLY ***/

		String currentInput = null;
		Value inListBefore;
		Value implVal;
		while (true) {
			String line;
			if (!GetREPLInput(interp, out line)) break;
			bool needingMoreBefore = interp.NeedMoreInput();

			// A blank line at the start of an interaction does nothing; just
			// prompt again.  (Within a multi-line block, it's passed along.)
			if (!needingMoreBefore && String.IsNullOrEmpty(line.Trim())) continue;

			// Accumulate multi-line input.
			if (!needingMoreBefore) {
				currentInput = line;
			} else {
				currentInput = currentInput + "\n" + line;
			}

			inListBefore = CoreIntrinsics.replInList;
			// Run in short slices, so we notice a Ctrl-C promptly, until the
			// program finishes.  (Pause a moment whenever it yields.)
			interp.REPL(line, sliceSeconds);
			while (interp.Running() && !IOHelper.InterruptRequested()) {
				if (interp.vm.yielding) {
					Thread.Sleep(1);	// CPP: std::this_thread::sleep_for(std::chrono::milliseconds(1));
				}
				interp.ContinueREPL(sliceSeconds);
			}
			if (IOHelper.InterruptRequested()) {
				IOHelper.ClearInterrupt();
				interp.Stop();
				IOHelper.Print("");		// (the terminal has probably echoed "^C")
				IOHelper.Print("Interrupted.", TextStyle.Error);
				currentInput = null;
				continue;
			}
			if (interp.ExitRequested()) DoExit(interp.ExitCode());

			// When the interaction completes, record it and display implicit output.
			// Skip recording if reset was called (it replaces the lists with fresh ones).
			if (!interp.NeedMoreInput()) {
				bool wasReset = !CoreIntrinsics.replInList.RefEquals(inListBefore);
				if (!wasReset) {
					Int32 idx = CoreIntrinsics.replInList.ListCount();
					implVal = interp.lastImplicitResult;
					CoreIntrinsics.replInList.Push(Value.make_string(currentInput));
					CoreIntrinsics.replOutList.Push(implVal);
					// Mirror MiniScript 1.x: the global `_` always holds the most
					// recent implicit REPL result (i.e. _out[-1]).
					interp.SetGlobalValue("_", implVal);
					if (!implVal.IsNull()) {
						IOHelper.PrintNoCR(StringUtils.Format("_out[{0}]: ", idx), TextStyle.Subdued);
						if (implVal.IsMap() && implVal.MapCount() > 0 && IsBareImport(currentInput)) {
							// Don't dump a whole imported module; just summarize it.
							// (The user can enter `_` to see it in full.)
							IOHelper.Print(SummarizeMap(implVal), TextStyle.Strong);
						} else {
							// Pass the VM so nested globals display by name, as in MiniScript 1.x.
							IOHelper.Print(implVal.ToString(interp.vm), TextStyle.Strong);
						}
					}
				}
				currentInput = null;
			}
		}
	}

	//*** BEGIN CS_ONLY ***
	public static void Main(String[] args) {
		// Note: C# args does not include the program name (unlike C++ argv),
		// so we prepend a placeholder to match C++ behavior.
		List<String> argList = new List<String> { "miniscript" };
		argList.AddRange(args);
		MainProgram(argList);
	}
	//*** END CS_ONLY ***
}

/*** BEGIN CPP_ONLY ***

int main(int argc, const char* argv[]) {
	List<String> args;
	for (int i=0; i<argc; i++) args.Add(String(argv[i]));
	MiniScript::App::MainProgram(args);
}

*** END CPP_ONLY ***/

}
