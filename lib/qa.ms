// Quality Assurance module
//
// This module provides functions for helping assure the quality of your
// code: assert conditions that you think should always be true, or otherwise
// check your assumptions and report when they fail.

if intrinsics.hasIndex("Display") and intrinsics.hasIndex("displayMode") then
	_prevMode = 0
	errDisplay = null
	
	// prepareErrDisplay is used internally to prepare the default error display.
	// You probably won't ever need to call this.
	prepareErrDisplay = function
		"Set up a text display in slot 0 for showing error messages."
		outer._prevMode = display(0).mode
		display(0).mode = displayMode.text
		outer._prevDisp = display(0)
		outer.errDisplay = new TextDisplay
		errDisplay.backColor = "#00000088"
		errDisplay.color = color.red
		errDisplay.clear
		errDisplay.install 0
	end function
	
	// clear: clears (just) the error display.
	clear = function
		"Remove the error display, restoring the display that was in slot 0."
		if errDisplay == null then prepareErrDisplay
		_prevDisp.install 0
		display(0).mode = _prevMode
		outer.errDisplay = null
	end function
else
	errDisplay = {}
	errDisplay.print = @print
	clear = null
end if

// abort: print a stack trace (optionally, after an error message),
// then exit the program.
abort = function(errMsg)
	"Print an error message and stack trace, then exit the program."
	if errDisplay == null then prepareErrDisplay
	if errMsg == null then errMsg = "qa.abort has been called."
	errDisplay.print errMsg
	errDisplay.print "Call stack:"
	i = 0
	for line in stackTrace
		if line.indexOf("qa.ms") != null then continue
		errDisplay.print "  " + i + ". " + line
		i = i + 1
	end for
	errDisplay.print "(To clear this display, enter: qa.clear)"
	if not globals.hasIndex("qa") then globals.qa = outer
	exit 1
end function

// assert: abort if the given condition is not true.
// Error message can include the given (optional) description.
assert = function(condition, desc)
	"Abort with the given description if condition is not true."
	if condition then return
	msg = "Assert failed"
	if desc != null then msg = msg + ": " + desc
	abort msg
end function

// assertEqual: abort if the first two parameters are not equal.
// Additional descriptive note is optional.
assertEqual = function(actual, expected, note)
	"Abort with a message if actual does not equal expected."
	if @actual == @expected then return
	msg = "Assert failed"
	if note != null then msg = msg + " (" + note + ")"
	msg = msg + ": expected `" + @expected + "`, but got `" + @actual + "`"
	abort msg
end function

// deprecated: don't use the namedMaps map directly.  Instead, just use the
//	typeOf function below, which is both more reliable and more efficient.
//	If you're on Mini Micro, also see the global `mapName` function added
//	in /sys/lib/startup.ms.
namedMaps = function
	"Return a map from each known class map to its name (deprecated; use typeOf)."
	result = {}
	for i in _namedMapNames.indexes
		result[_namedMapMaps[i]] = _namedMapNames[i]
	end for
	return result
end function

_namedMapMaps = []
_namedMapNames = []
addNamedMap = function(name, map=null)
	"Register a class map (by default, the intrinsic of that name) under a name for typeOf."
	if map == null and intrinsics.hasIndex(name) then map = intrinsics[name]
	if map == null then return
	idx = _namedMapNames.indexOf(name)
	if idx == null then
		_namedMapNames.push name
		_namedMapMaps.push map
	else
		_namedMapMaps[idx] = map
	end if
end function

for cls in ("number string list map " +
  "FileHandle Image Sound Sprite Bounds " +
  "Display TextDisplay SpriteDisplay TileDisplay PixelDisplay SolidColorDisplay").split
	addNamedMap cls
end for


typeOf = function(value)
	"Return the name of the type or class of the given value."
	if @value isa funcRef then return "funcRef"
	if value isa number then return "number"
	if value isa string then return "string"
	if value isa list then return "list"
	if value == null then return "null"
	if value isa map then
		mapType = value
		if value.hasIndex("__isa") then mapType = value.__isa
		for i in _namedMapMaps.indexes
			if refEquals(_namedMapMaps[i], mapType) then return _namedMapNames[i]
		end for
		if mapType.hasIndex("_name") then return mapType._name
		return "map"
	end if
	return "unknown"
end function

// assertType: abort if the first parameter is not of the specified type.
// Additional descriptive note is optional.
assertType = function(value, type, note)
	"Abort with a message if value is not of the given type."
	if @value isa type then return
	msg = "Assert failed"
	if note != null then msg = msg + " (" + note + ")"
	msg = msg + ": expected type " + namedMaps[type] + 
	  ", but got a " + typeOf(@value) + " (" + @value + ")"
	abort msg
end function


runUnitTests = function
	"Run unit tests on this module, printing any failures."
	print "Unit testing: qa"

	// We can't easily test the various assert methods, but we
	// can at least test typeOf (and through that, namedMaps).
	errorCount = 0
	assertEqual = function(actual, expected)
		"Report a test failure if actual does not equal expected."
		// for the sake of unit testing, let's round all numbers to 1 decimal place.
		if actual != expected then
			print "Unit test failure (line " + stackTrace[1].split[-1] + 
			  "): expected " + expected + ", got " + actual
			outer.errorCount = errorCount + 1
		end if
	end function
	
	assertEqual typeOf(42), "number"
	assertEqual typeOf("abc"), "string"
	assertEqual typeOf([1,2,3]), "list"
	assertEqual typeOf(@rnd), "funcRef"
	if intrinsics.hasIndex("Sprite") then
		assertEqual typeOf(new Sprite), "Sprite"
		assertEqual typeOf(gfx), "PixelDisplay"
	end if
	
	if errorCount == 0 then
		print "All tests passed.  Quality code!"
	else
		print errorCount + " error" + "s" * (errorCount!=1) + " found."
	end if	
end function

if globals == locals then runUnitTests
