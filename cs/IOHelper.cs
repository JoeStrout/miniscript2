// IOHelper
//	This is a simple wrapper for console output on each platform.

using System;
using System.Collections.Generic;
// CPP: #include <iostream>
// CPP: #include <stdio.h>
// CPP: #include <fstream>
// CPP: #include <string>
// CPP: #include <algorithm>
// CPP: #include "keyboard.h"
// CPP: #include "interrupt.h"

/*** BEGIN CPP_ONLY ***
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif
#include <cstdio>
#include <cstdlib>
#if USE_EDITLINE
#include "editline/editline.h"
#endif

// Read one line from the given stream, with the same contract as POSIX getline:
// fills a malloc'd buffer (growing it as needed), keeps the newline, and returns
// the byte count, or -1 at EOF with no data.  We use our own rather than POSIX
// getline because that's missing on Windows and some embedded platforms.
static int ReadLineFromStream(char** lineptr, size_t* n, FILE* stream) {
    if (!lineptr || !n || !stream) return -1;

    size_t pos = 0;

    // Allocate if needed
    if (*lineptr == nullptr || *n == 0) {
        *n = 128;
        *lineptr = (char*)malloc(*n);
        if (!*lineptr) return -1;
    }

    int c;
    while ((c = fgetc(stream)) != EOF) {
        // Grow buffer if needed
        if (pos + 1 >= *n) {
            size_t new_size = *n * 2;
            char* new_ptr = (char*)realloc(*lineptr, new_size);
            if (!new_ptr) return -1;
            *lineptr = new_ptr;
            *n = new_size;
        }

        (*lineptr)[pos++] = (char)c;

        if (c == '\n') break;
    }

    if (pos == 0 && c == EOF) {
        return -1; // EOF with no data
    }

    (*lineptr)[pos] = '\0';
    return (int)pos;
}
*** END CPP_ONLY ***/

namespace MiniScript {

public enum TextStyle : Int32 {
	Normal,
	Subdued,
	Strong,
	Error
}

public static class IOHelper {

	private static TextStyle currentStyle = TextStyle.Normal;
	private static bool ansiInitialized = false;
	private static bool ansiEnabled = true; // CPP: static bool ansiEnabled = false;

	private static void EnsureAnsiEnabled() {
		if (ansiInitialized) return;
		ansiInitialized = true;
		//*** BEGIN CS_ONLY ***
		// .NET enables ANSI on supported platforms automatically; we need only
		// leave the codes out when output goes to a file or pipe.
		ansiEnabled = !Console.IsOutputRedirected;
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
		HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
		if (hOut != INVALID_HANDLE_VALUE) {
		    DWORD mode = 0;
		    if (GetConsoleMode(hOut, &mode)) {
		        ansiEnabled = SetConsoleMode(hOut, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
		    }
		}
		#else
		ansiEnabled = isatty(fileno(stdout)) != 0;
		#endif
		*** END CPP_ONLY ***/
	}

	public static String GetStyleTermCode(TextStyle style) {
		EnsureAnsiEnabled();
		if (!ansiEnabled) return "";
		if (style == TextStyle.Normal) {
			return "\x1b[0m";
		} else if (style == TextStyle.Subdued) {
			return "\x1b[0;90m";
		} else if (style == TextStyle.Strong) {
			return "\x1b[0;1m";
		} else if (style == TextStyle.Error) {
			return "\x1b[0;31m";
		} else {
			return "";
		}
	}

	public static void SetStyle(TextStyle style) {
		if (style == currentStyle) return;
		Console.Write(GetStyleTermCode(style)); // CPP: std::cout << GetStyleTermCode(style);
		currentStyle = style;
	}

	public static void NoteStyleSet(TextStyle style) {
		// (Used when other code has manually set the style via GetStyleTermCode)
		currentStyle = style;
	}

	public static void Print(String message, TextStyle style=TextStyle.Normal) {
		SetStyle(style);
		Console.WriteLine(message);  // CPP: std::cout << message.c_str() << std::endl;
	}
	
	// Print to standard error (for usage errors and the like).  Style codes are
	// written to stderr too, so they stay correct when stdout is redirected.
	public static void PrintErr(String message) {
		String text = GetStyleTermCode(TextStyle.Error) + message + GetStyleTermCode(currentStyle);
		Console.Error.WriteLine(text);  // CPP: std::cerr << text.c_str() << std::endl;
	}

	public static void PrintNoCR(String message, TextStyle style=TextStyle.Normal) {
		SetStyle(style);
		Console.Write(message);  // CPP: std::cout << message.c_str() << std::flush;
	}
	
	//*** BEGIN CS_ONLY ***
	private static volatile bool _interruptRequested = false;
	private static bool _interruptHandlingEnabled = false;
	//*** END CS_ONLY ***

	// Make Ctrl-C set a flag (see InterruptRequested) instead of terminating the
	// process.  An interactive host (the REPL) calls this, then polls
	// InterruptRequested between slices of execution to stop the current run.
	// A blocking TryInput is cut short by the interrupt, and reports EOF.
	public static void EnableInterruptHandling() {
		//*** BEGIN CS_ONLY ***
		if (_interruptHandlingEnabled) return;
		_interruptHandlingEnabled = true;
		Console.CancelKeyPress += (object sender, ConsoleCancelEventArgs e) => {
			e.Cancel = true;
			_interruptRequested = true;
		};
		//*** END CS_ONLY ***
		// CPP: Interrupt::Enable();
	}

	// True if Ctrl-C was pressed since the last ClearInterrupt (and interrupt
	// handling has been enabled; otherwise Ctrl-C just ends the process).
	public static Boolean InterruptRequested() {
		return _interruptRequested; // CPP: return Interrupt::Pending();
	}

	public static void ClearInterrupt() {
		_interruptRequested = false; // CPP: Interrupt::Clear();
	}

	// Read one line from standard input.  Returns true and sets `result` to the
	// line (without its newline); returns false at end of file, leaving `result`
	// null.  Callers must test the return value rather than the string: EOF and
	// an empty line are different things, and on the C++ side an empty String is
	// easy to confuse with a null one.
	public static Boolean TryInput(String prompt, out String result, TextStyle promptStyle=TextStyle.Normal, TextStyle inputStyle=TextStyle.Normal) {
		SetStyle(promptStyle);

		//*** BEGIN CS_ONLY ***
		Console.Write(prompt);
		SetStyle(inputStyle);
		result = Console.ReadLine();
		if (_interruptRequested) result = null;	// Ctrl-C was pressed during the read
		return result != null;
		//*** END CS_ONLY ***

		/*** BEGIN CPP_ONLY ***
		// If the `key` module has put the terminal in raw (cbreak) mode, drop
		// back to cooked mode so the user gets echo and line editing here. We
		// leave it cooked afterward (last-writer-wins); the next key.get/
		// key.available re-enters raw mode.
		Keyboard::EnterCookedMode();

		#if USE_EDITLINE
		// On an interactive terminal, read through editline, for line editing
		// and history (shared with the REPL).  Redirected input keeps the plain
		// path below, which (unlike editline) also returns a final line that
		// lacks a newline.
		if (isatty(fileno(stdin))) {
			// Editline redraws its prompt as the user edits, so give it only
			// the prompt's last line; print anything before that ourselves.
			std::string fullPrompt(prompt.c_str());
			size_t lastNL = fullPrompt.rfind('\n');
			std::string elPrompt = fullPrompt;
			if (lastNL != std::string::npos) {
				std::cout << fullPrompt.substr(0, lastNL + 1);
				elPrompt = fullPrompt.substr(lastNL + 1);
			}
			std::cout << std::flush;
			elPrompt += GetStyleTermCode(inputStyle).c_str();
			char* rawLine = readline(elPrompt.c_str());
			NoteStyleSet(inputStyle);
			// A Ctrl-C (when the host handles it) makes editline return an
			// empty line; report that as EOF, as the plain path does.
			if (!rawLine || Interrupt::Pending()) {
				free(rawLine);
				*result = String(nullptr);
				return false;
			}
			*result = String(rawLine);
			free(rawLine);
			return true;
		}
		#endif

		std::cout << prompt.c_str() << std::flush;
		SetStyle(inputStyle);
		char *line = NULL;
		size_t len = 0;

		int bytes = ReadLineFromStream(&line, &len, stdin);
		if (bytes == -1) {
			free(line);
			// A Ctrl-C (when the host handles it) interrupts the read with EINTR,
			// which leaves stdin's error flag set; clear it so later reads work.
			if (Interrupt::Pending()) clearerr(stdin);
			*result = String(nullptr);
			return false;
		}
		line[strcspn (line, "\n")] = 0;   // trim \n
		*result = String(line);
		free(line);
		return true;
		*** END CPP_ONLY ***/
	}

	// Convenience form of TryInput: returns the line read, or null at end of file.
	public static String Input(String prompt, TextStyle promptStyle=TextStyle.Normal, TextStyle inputStyle=TextStyle.Normal) {
		String result;
		TryInput(prompt, out result, promptStyle, inputStyle);
		return result;
	}
	
	public static List<String> ReadFile(String filePath) {
		List<String> lines = new List<String>();
		//*** BEGIN CS_ONLY ***
		try {
			String[] fileLines = System.IO.File.ReadAllLines(filePath);
			for (Int32 i = 0; i < fileLines.Length; i++) {
				lines.Add(fileLines[i]);
			}
		} catch (Exception e) {
			Print("Error reading file: " + e.Message);
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		std::ifstream file(filePath.c_str());
		if (!file.is_open()) {
			Print(String("Error: Could not open file ") + filePath);
			return lines;
		}
		
		std::string line;
		while (std::getline(file, line)) {
			line.erase( std::remove(line.begin(), line.end(), '\r'), line.end() );
			lines.Add(String(line.c_str()));
		}
		file.close();
		*** END CPP_ONLY ***/
		return lines;
	}

	// Return whether a file exists (and can be opened for reading).
	public static Boolean FileExists(String filePath) {
		//*** BEGIN CS_ONLY ***
		return System.IO.File.Exists(filePath);
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		FILE* f = fopen(filePath.c_str(), "rb");
		if (!f) return false;
		fclose(f);
		return true;
		*** END CPP_ONLY ***/
	}

	// Read a whole file as bytes.  Returns null if it can't be read.
	public static List<Byte> ReadBytes(String filePath) {
		//*** BEGIN CS_ONLY ***
		try {
			return new List<Byte>(System.IO.File.ReadAllBytes(filePath));
		} catch (Exception) {
			return null;
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		FILE* f = fopen(filePath.c_str(), "rb");
		if (!f) return List<Byte>();
		List<Byte> result = List<Byte>::New();
		unsigned char buf[4096];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
			for (size_t i = 0; i < n; i++) result.Add(buf[i]);
		}
		bool failed = ferror(f) != 0;
		fclose(f);
		if (failed) return List<Byte>();
		return result;
		*** END CPP_ONLY ***/
	}

	// Write bytes to a file, replacing it in a single step: the data goes to a
	// temporary file beside it, which is then renamed into place, so nobody
	// reading the file ever sees it half written.  Returns true on success.
	public static Boolean WriteBytesAtomic(String filePath, List<Byte> bytes) {
		String tempPath = filePath + ".tmp";
		//*** BEGIN CS_ONLY ***
		try {
			System.IO.File.WriteAllBytes(tempPath, bytes.ToArray());
			System.IO.File.Move(tempPath, filePath, true);
			return true;
		} catch (Exception) {
			try { System.IO.File.Delete(tempPath); } catch (Exception) {}
			return false;
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		FILE* f = fopen(tempPath.c_str(), "wb");
		if (!f) return false;
		bool ok = true;
		unsigned char buf[4096];
		Int32 count = bytes.Count();
		Int32 pos = 0;
		while (ok && pos < count) {
			Int32 n = count - pos;
			if (n > (Int32)sizeof(buf)) n = (Int32)sizeof(buf);
			for (Int32 i = 0; i < n; i++) buf[i] = bytes[pos + i];
			if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) ok = false;
			pos += n;
		}
		if (fclose(f) != 0) ok = false;
		if (ok) ok = RenameFile(tempPath, filePath);
		if (!ok) remove(tempPath.c_str());
		return ok;
		*** END CPP_ONLY ***/
	}

	// Rename (move) a file, replacing any file already at newPath.
	// Returns true on success.
	public static Boolean RenameFile(String oldPath, String newPath) {
		//*** BEGIN CS_ONLY ***
		try {
			System.IO.File.Move(oldPath, newPath, true);
			return true;
		} catch (Exception) {
			return false;
		}
		//*** END CS_ONLY ***
		/*** BEGIN CPP_ONLY ***
		#ifdef _WIN32
		// Windows rename refuses to replace an existing file; MoveFileEx can.
		return MoveFileExA(oldPath.c_str(), newPath.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
		#else
		return rename(oldPath.c_str(), newPath.c_str()) == 0;
		#endif
		*** END CPP_ONLY ***/
	}

}

}
