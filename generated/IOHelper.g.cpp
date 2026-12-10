// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: IOHelper.cs

#include "IOHelper.g.h"
#include <iostream>
#include <stdio.h>
#include <fstream>
#include <string>
#include <algorithm>
#include "keyboard.h"
#include "interrupt.h"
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

namespace MiniScript {

TextStyle IOHelper::currentStyle = TextStyle::Normal;
bool IOHelper::ansiInitialized = Boolean(false);
	static bool ansiEnabled = false;
void IOHelper::EnsureAnsiEnabled() {
	if (ansiInitialized) return;
	ansiInitialized = Boolean(true);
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
}
String IOHelper::GetStyleTermCode(TextStyle style) {
	EnsureAnsiEnabled();
	if (!ansiEnabled) return "";
	if (style == TextStyle::Normal) {
		return "\x1b[0m";
	} else if (style == TextStyle::Subdued) {
		return "\x1b[0;90m";
	} else if (style == TextStyle::Strong) {
		return "\x1b[0;1m";
	} else if (style == TextStyle::Error) {
		return "\x1b[0;31m";
	} else {
		return "";
	}
}
void IOHelper::SetStyle(TextStyle style) {
	if (style == currentStyle) return;
	std::cout << GetStyleTermCode(style);
	currentStyle = style;
}
void IOHelper::NoteStyleSet(TextStyle style) {
	// (Used when other code has manually set the style via GetStyleTermCode)
	currentStyle = style;
}
void IOHelper::Print(String message,TextStyle style) {
	SetStyle(style);
	std::cout << message.c_str() << std::endl;
}
void IOHelper::PrintErr(String message) {
	String text = GetStyleTermCode(TextStyle::Error) + message + GetStyleTermCode(currentStyle);
	std::cerr << text.c_str() << std::endl;
}
void IOHelper::PrintNoCR(String message,TextStyle style) {
	SetStyle(style);
	std::cout << message.c_str() << std::flush;
}
void IOHelper::EnableInterruptHandling() {
	Interrupt::Enable();
}
Boolean IOHelper::InterruptRequested() {
	return Interrupt::Pending();
}
void IOHelper::ClearInterrupt() {
	Interrupt::Clear();
}
Boolean IOHelper::TryInput(String prompt,String* result,TextStyle promptStyle,TextStyle inputStyle) {
	SetStyle(promptStyle);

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
}
String IOHelper::Input(String prompt,TextStyle promptStyle,TextStyle inputStyle) {
	String result;
	TryInput(prompt, &result, promptStyle, inputStyle);
	return result;
}
List<String> IOHelper::ReadFile(String filePath) {
	List<String> lines =  List<String>::New();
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
	return lines;
}
Boolean IOHelper::FileExists(String filePath) {
	FILE* f = fopen(filePath.c_str(), "rb");
	if (!f) return false;
	fclose(f);
	return true;
}
List<Byte> IOHelper::ReadBytes(String filePath) {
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
}
Boolean IOHelper::WriteBytesAtomic(String filePath,List<Byte> bytes) {
	String tempPath = filePath + ".tmp";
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
}
Boolean IOHelper::RenameFile(String oldPath,String newPath) {
	#ifdef _WIN32
	// Windows rename refuses to replace an existing file; MoveFileEx can.
	return MoveFileExA(oldPath.c_str(), newPath.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
	#else
	return rename(oldPath.c_str(), newPath.c_str()) == 0;
	#endif
}

} // end of namespace MiniScript
