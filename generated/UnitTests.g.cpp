// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: UnitTests.cs

#include "UnitTests.g.h"
#include "CS_value_util.h"
#include "IOHelper.g.h"
#include "StringUtils.g.h"
#include "Disassembler.g.h"
#include "Assembler.g.h"  // We really should automate this.
#include "Parser.g.h"
#include "Lexer.g.h"
#include "AST.g.h"
#include "CodeEmitter.g.h"
#include "CodeGenerator.g.h"
#include "Interpreter.g.h"
#include "BytecodeFile.g.h"
#include "Intrinsic.g.h"
#include "CoreIntrinsics.g.h"
#include "PerProgram.g.h"

namespace MiniScript {

Boolean UnitTests::Assert(bool condition,String message) {
	if (condition) return Boolean(true);
	IOHelper::Print( String::New("Unit test failure: ") + message);
	return Boolean(false);
}
Boolean UnitTests::AssertEqual(String actual,String expected) {
	if (actual == expected) return Boolean(true);
	Assert(Boolean(false),  String::New("Unit test failure: expected \"")
	  + expected + "\" but got \"" + actual + "\"");
	return Boolean(false);
}
Boolean UnitTests::AssertEqual(Double actual,Double expected) {
	if (actual == expected) return Boolean(true);
	Assert(Boolean(false), StringUtils::Format("Unit test failure: expected {0} but got {1}",
			expected, actual));
	return Boolean(false);
}
Boolean UnitTests::AssertEqualU(UInt32 actual,UInt32 expected) {
	if (actual == expected) return Boolean(true);
	Assert(Boolean(false),  String::New("Unit test failure: expected 0x")
	  + StringUtils::ToHex(expected) + "\" but got 0x" + StringUtils::ToHex(actual));
	return Boolean(false);
}
Boolean UnitTests::AssertEqual(List<String> actual,List<String> expected) {
	Boolean ok = Boolean(true);
	// (no nulls)
	if (ok && actual.Count() != expected.Count()) ok = Boolean(false);
	for (Int32 i = 0; ok && i < actual.Count(); i++) {
		if (actual[i] != expected[i]) ok = Boolean(false);
	}
	if (ok) return Boolean(true);
	Assert(Boolean(false),  String::New("Unit test failure: expected ")
	  + StringUtils::Str(expected) + " but got " + StringUtils::Str(actual));
	return Boolean(false);
}
Boolean UnitTests::TestStringUtils() {
	return 
		AssertEqual(StringUtils::ToHex((UInt32)123456789), "075BCD15")
	&&  AssertEqual( String::New("abcdef").Left(3), "abc")
	&&	AssertEqual( String::New("abcdef").Right(3), "def");
}
Boolean UnitTests::TestDisassembler() {
	return
		AssertEqual(Disassembler::ToString(0x01050A00), "LOAD    r5, r10")
	// Global references print as gN, not kN: the operand indexes the
	// function's global-reference table, not its constant pool.
	&&	AssertEqual(Disassembler::ToString(BytecodeUtil::INS_AB(Opcode::GLOADC_rA_iBC, 3, 7)),
			"GLOADC  r3, g7")
	&&	AssertEqual(Disassembler::ToString(BytecodeUtil::INS_AB(Opcode::GLOADV_rA_iBC, 1, 0)),
			"GLOADV  r1, g0")
	&&	AssertEqual(Disassembler::ToString(BytecodeUtil::INS_AB(Opcode::GSTORE_rA_iBC, 2, 5)),
			"GSTORE  r2, g5");
}
Boolean UnitTests::TestAssembler() {
	// Test tokenization
	Boolean tokensOk = 
		AssertEqual(Assembler::GetTokens("   LOAD r5, r6 # comment"),
		   List<String>::New({ "LOAD", "r5", "r6" }))
	&&  AssertEqual(Assembler::GetTokens("  NOOP  "),
		   List<String>::New({ "NOOP" }))
	&&  AssertEqual(Assembler::GetTokens(" # comment only"),
		   List<String>::New())
	&&  AssertEqual(Assembler::GetTokens("LOAD r1, \"Hello world\""),
		   List<String>::New({ "LOAD", "r1", "\"Hello world\"" }))
	&&  AssertEqual(Assembler::GetTokens("LOAD r2, \"test\" # comment after string"),
		   List<String>::New({ "LOAD", "r2", "\"test\"" }));
	
	if (!tokensOk) return Boolean(false);
	
	// Test instruction assembly
	Assembler assem =  Assembler::New();
	
	// Test NOOP
	Boolean asmOk = AssertEqual(assem.AddLine("NOOP"), 
		BytecodeUtil::INS(Opcode::NOOP));
	
	// Test LOAD variants
	asmOk = asmOk && AssertEqualU(assem.AddLine("LOAD r5, r3"),
		BytecodeUtil::INS_ABC(Opcode::LOAD_rA_rB, 5, 3, 0));

	asmOk = asmOk && AssertEqualU(assem.AddLine("LOAD r2, 42"),
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_iBC, 2, 42));

	asmOk = asmOk && AssertEqualU(assem.AddLine("LOAD r7, k15"),
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 7, 15));

	// Test arithmetic
	asmOk = asmOk && AssertEqualU(assem.AddLine("ADD r1, r2, r3"),
		BytecodeUtil::INS_ABC(Opcode::ADD_rA_rB_rC, 1, 2, 3));

	asmOk = asmOk && AssertEqualU(assem.AddLine("SUB r4, r5, r6"),
		BytecodeUtil::INS_ABC(Opcode::SUB_rA_rB_rC, 4, 5, 6));

	// Test control flow
	asmOk = asmOk && AssertEqualU(assem.AddLine("JUMP 10"),
		BytecodeUtil::INS(Opcode::JUMP_iABC) | (UInt32)(10 & 0xFFFFFF));

	asmOk = asmOk && AssertEqualU(assem.AddLine("LT r7, r8, r9"),
		BytecodeUtil::INS_ABC(Opcode::LT_rA_rB_rC, 7, 8, 9));

	asmOk = asmOk && AssertEqualU(assem.AddLine("BRTRUE r7, 3"),
		BytecodeUtil::INS_AB(Opcode::BRTRUE_rA_iBC, 7, 3));

	asmOk = asmOk && AssertEqualU(assem.AddLine("RETURN"),
		BytecodeUtil::INS(Opcode::RETURN));

	// Global access.  The name is interned into the function's
	// global-reference table, so the first mention of "gx" is g0 and the
	// second mention of the same name reuses it.
	asmOk = asmOk && AssertEqualU(assem.AddLine("GSTORE r1, \"gx\""),
		BytecodeUtil::INS_AB(Opcode::GSTORE_rA_iBC, 1, 0));

	asmOk = asmOk && AssertEqualU(assem.AddLine("GLOADC r2, \"gy\""),
		BytecodeUtil::INS_AB(Opcode::GLOADC_rA_iBC, 2, 1));

	asmOk = asmOk && AssertEqualU(assem.AddLine("GLOADV r3, \"gx\""),
		BytecodeUtil::INS_AB(Opcode::GLOADV_rA_iBC, 3, 0));
	
	// Test label assembly with two-pass approach
	List<String> labelTest =  List<String>::New({
		"NOOP",
		"loop:",
		"LOAD r1, 42",
		"SUB r1, r1, r0", 
		"LT r2, r1, r0",
		"JUMP loop",
		"RETURN"
	});
	
	Assembler labelAssem =  Assembler::New();
	labelAssem.Assemble(labelTest);
	
	// Find the @main function
	FuncDef mainFunc = labelAssem.FindFunction("@main");
	asmOk = asmOk && Assert(mainFunc, "@main function not found");
	
	// Verify the assembled instructions
	asmOk = asmOk && AssertEqual(mainFunc.Code().Count(), 6); // 6 instructions (label doesn't count)
	
	// Check that JUMP loop resolves to correct relative offset
	// loop is at instruction 1, JUMP is at instruction 5, so offset should be 1-5 = -4
	UInt32 jumpInstruction = mainFunc.Code()[4]; // 5th instruction (0-indexed)
	UInt32 expectedJump = BytecodeUtil::INS(Opcode::JUMP_iABC) | (UInt32)((-4) & 0xFFFFFF);
	asmOk = asmOk && AssertEqualU(jumpInstruction, expectedJump);
	
	// Test constant support
	List<String> constantTest =  List<String>::New({
		"LOAD r0, \"hello\"",    // Should use constant index 0
		"LOAD r1, 3.14",        // Should use constant index 1  
		"LOAD r2, 100000"       // Should use constant index 2
	});
	
	Assembler constAssem =  Assembler::New();
	constAssem.Assemble(constantTest);
	
	FuncDef constFunc = constAssem.FindFunction("@main");
	asmOk = asmOk && Assert(constFunc, "@main function not found in constant test");
	
	// Verify the assembled instructions use correct constant indices
	asmOk = asmOk && AssertEqualU(constFunc.Code()[0],
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 0, 0)); // Should use constant index 0
	asmOk = asmOk && AssertEqualU(constFunc.Code()[1],
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 1, 1)); // Should use constant index 1
	asmOk = asmOk && AssertEqualU(constFunc.Code()[2],
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 2, 2)); // Should use constant index 2
	
	// Verify we have 3 constants
	asmOk = asmOk && AssertEqual(constFunc.Constants().Count(), 3);
	
	// Test small integer (should use immediate form, not constant)
	List<String> immediateTest =  List<String>::New({ "LOAD r3, 42" });
	
	Assembler immediateAssem =  Assembler::New();
	immediateAssem.Assemble(immediateTest);
	
	FuncDef immediateFunc = immediateAssem.FindFunction("@main");
	asmOk = asmOk && Assert(immediateFunc, "@main function not found in immediate test");
	
	asmOk = asmOk && AssertEqualU(immediateFunc.Code()[0],
		BytecodeUtil::INS_AB(Opcode::LOAD_rA_iBC, 3, 42)); // Should use immediate
	asmOk = asmOk && AssertEqual(immediateFunc.Constants().Count(), 0); // No constants added
	
	// Test two-pass assembly with multiple constants and instructions
	List<String> multiTest =  List<String>::New({
		"LOAD r1, \"Hello\"",
		"LOAD r2, \"World\"", 
		"ADD r0, r1, r2",
		"RETURN"
	});
	
	Assembler multiAssem =  Assembler::New();
	multiAssem.Assemble(multiTest);
	
	FuncDef multiFunc = multiAssem.FindFunction("@main");
	asmOk = asmOk && Assert(multiFunc, "@main function not found in multi test");
	
	// Check that we have 2 constants
	asmOk = asmOk && AssertEqual(multiFunc.Constants().Count(), 2);
	
	// Check that we have 4 instructions
	asmOk = asmOk && AssertEqual(multiFunc.Code().Count(), 4);
	
	// Check specific instructions
	if (multiFunc.Code().Count() >= 4) {
		// First instruction: LOAD r1, k0 (where k0 = "Hello")
		asmOk = asmOk && AssertEqualU(multiFunc.Code()[0],
			BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 1, 0));

		// Second instruction: LOAD r2, k1 (where k1 = "World")
		asmOk = asmOk && AssertEqualU(multiFunc.Code()[1],
			BytecodeUtil::INS_AB(Opcode::LOAD_rA_kBC, 2, 1));

		// Third instruction: ADD r0, r1, r2
		asmOk = asmOk && AssertEqualU(multiFunc.Code()[2],
			BytecodeUtil::INS_ABC(Opcode::ADD_rA_rB_rC, 0, 1, 2));

		// Fourth instruction: RETURN
		asmOk = asmOk && AssertEqualU(multiFunc.Code()[3],
			BytecodeUtil::INS(Opcode::RETURN));
	}
	
	return asmOk;
}
Boolean UnitTests::TestValueMap() {
	// Test map creation
	Value map = Value::make_empty_map();
	Boolean basicOk = Assert(map.IsMap(), "Map should be identified as map")
		&& AssertEqual(map.MapCount(), 0);

	if (!basicOk) return Boolean(false);

	// Test insertion and lookup
	Value key1 = Value::make_string("name");
	Value value1 = Value::make_string("John");
	Value key2 = Value::make_string("age");
	Value value2 = Value(30.0);

	Boolean insertOk = map.MapSet(key1, value1)
		&& map.MapSet(key2, value2)
		&& AssertEqual(map.MapCount(), 2);

	if (!insertOk) return Boolean(false);

	// Test lookup
	Value retrieved1 = map.MapGet(key1);
	Value retrieved2 = map.MapGet(key2);
	Boolean lookupOk = Assert(retrieved1.IsString(), "Retrieved value should be string")
		&& Assert(retrieved2.IsNumber(), "Retrieved value should be number")
		&& AssertEqual((int)retrieved2.DoubleValue(), 30);

	if (!lookupOk) return Boolean(false);

	// Test key existence
	Boolean hasKeyOk = Assert(map.HasKey(key1), "Should have key1")
		&& Assert(map.HasKey(key2), "Should have key2")
		&& Assert(!map.HasKey(Value::make_string("nonexistent")), "Should not have nonexistent key");

	if (!hasKeyOk) return Boolean(false);

	// Test lookup of nonexistent key
	// (For now; later: this should invoke error-handling pipeline)
	Value nonexistent = map.MapGet(Value::make_string("missing"));
	Boolean nonexistentOk = Assert(nonexistent.IsNull(), "Nonexistent key should return null");

	if (!nonexistentOk) return Boolean(false);

	// Test removal
	Boolean removeOk = Assert(map.MapRemove(key1), "Should successfully remove existing key")
		&& AssertEqual(map.MapCount(), 1)
		&& Assert(!map.HasKey(key1), "Should no longer have removed key")
		&& Assert(map.HasKey(key2), "Should still have other key")
		&& Assert(!map.MapRemove(key1), "Should return false when removing nonexistent key");

	if (!removeOk) return Boolean(false);

	// Test string conversion (runtime C functions)
	Value singleMap = Value::make_empty_map();
	singleMap.MapSet("test", Value(42));
	Value singleStr = singleMap.ToStringValue(nullptr);
	Boolean singleStrOk = Assert(singleStr.IsString(), "Map toString should return string")
		&& AssertEqual(singleStr.AsCString(), "{\"test\": 42}");
	if (!singleStrOk) return Boolean(false);
	String result = singleMap.ToStringValue(nullptr).AsCString();
	if (!AssertEqual(result, "{\"test\": 42}")) return Boolean(false);

	// Note: We have successfully implemented and tested both conversion approaches:
	// 1. Runtime C functions (list_to_string, map_to_string) → GC Value strings
	// 2. Host-level C++ functions (StringUtils::makeString) → StringPool String
	// Both are working correctly in their respective contexts.

	// Test clearing
	map.Clear();
	Boolean clearOk = AssertEqual(map.MapCount(), 0);

	return clearOk;
}
Boolean UnitTests::CheckParse(Parser parser,String input,String expected) {
	ASTNode ast = parser.Parse(input);
	if (parser.HadError()) {
		IOHelper::Print(Interp("Parse error for input: {}", input));
		return Boolean(false);
	}
	ASTNode simplified = ast.Simplify();
	String result = simplified.ToStr();
	if (result != expected) {
		IOHelper::Print(Interp("Parser test failed for: {}", input));
		IOHelper::Print(Interp("  Expected: {}", expected));
		IOHelper::Print(Interp("  Got:      {}", result));
		return Boolean(false);
	}
	return Boolean(true);
}
Boolean UnitTests::TestParser() {
	//IOHelper.Print("  Testing parser...");
	Parser parser =  Parser::New();
	Boolean ok = Boolean(true);

	// Test simple numbers
	ok = ok && CheckParse(parser, "42", "42");
	ok = ok && CheckParse(parser, "3.14", "3.14");

	// Test simple arithmetic with constant folding
	ok = ok && CheckParse(parser, "2 + 3", "5");
	ok = ok && CheckParse(parser, "10 - 4", "6");
	ok = ok && CheckParse(parser, "6 * 7", "42");
	ok = ok && CheckParse(parser, "20 / 4", "5");
	ok = ok && CheckParse(parser, "17 % 5", "2");

	// Test precedence (multiplication before addition)
	ok = ok && CheckParse(parser, "2 + 3 * 4", "14");
	ok = ok && CheckParse(parser, "2 * 3 + 4", "10");

	// Test parentheses override precedence
	ok = ok && CheckParse(parser, "(2 + 3) * 4", "20");

	// Test unary minus
	ok = ok && CheckParse(parser, "-5", "-5");
	ok = ok && CheckParse(parser, "10 + -3", "7");

	// Test power operator (right associative)
	ok = ok && CheckParse(parser, "2 ^ 3", "8");
	ok = ok && CheckParse(parser, "2 ^ 3 ^ 2", "512");  // 2^(3^2) = 2^9 = 512

	// Test comparison operators (result is 1 for true, 0 for false)
	ok = ok && CheckParse(parser, "5 == 5", "1");
	ok = ok && CheckParse(parser, "5 == 6", "0");
	ok = ok && CheckParse(parser, "5 != 6", "1");
	ok = ok && CheckParse(parser, "3 < 5", "1");
	ok = ok && CheckParse(parser, "5 < 3", "0");
	ok = ok && CheckParse(parser, "5 <= 5", "1");
	ok = ok && CheckParse(parser, "5 > 3", "1");
	ok = ok && CheckParse(parser, "5 >= 5", "1");

	// Test logical operators
	ok = ok && CheckParse(parser, "1 and 1", "1");
	ok = ok && CheckParse(parser, "1 and 0", "0");
	ok = ok && CheckParse(parser, "0 or 1", "1");
	ok = ok && CheckParse(parser, "0 or 0", "0");
	ok = ok && CheckParse(parser, "not 0", "1");
	ok = ok && CheckParse(parser, "not 1", "0");

	// Test identifiers (these don't simplify, just return as-is)
	ok = ok && CheckParse(parser, "x", "x");
	ok = ok && CheckParse(parser, "foo", "foo");

	// Test expressions with identifiers (partial simplification)
	ok = ok && CheckParse(parser, "x + 0", "PLUS(x, 0)");
	ok = ok && CheckParse(parser, "2 + x", "PLUS(2, x)");

	// Test string literals
	ok = ok && CheckParse(parser, "\"hello\"", "\"hello\"");

	// Test list literals
	ok = ok && CheckParse(parser, "[]", "[]");
	ok = ok && CheckParse(parser, "[1, 2, 3]", "[1, 2, 3]");

	// Test map literals
	ok = ok && CheckParse(parser, "{}", "{}");

	// Test function calls (don't simplify)
	ok = ok && CheckParse(parser, "sqrt(4)", "sqrt(4)");
	ok = ok && CheckParse(parser, "max(1, 2)", "max(1, 2)");

	// Test index access
	ok = ok && CheckParse(parser, "list[0]", "list[0]");
	ok = ok && CheckParse(parser, "map[\"key\"]", "map[\"key\"]");

	// Test member access
	ok = ok && CheckParse(parser, "obj.field", "obj.field");

	// Test chained operations
	ok = ok && CheckParse(parser, "a.b.c", "a.b.c");
	ok = ok && CheckParse(parser, "list[0][1]", "list[0][1]");
	ok = ok && CheckParse(parser, "obj.method(x)", "obj.method(x)");

	// Test complex expressions with mixed operators
	ok = ok && CheckParse(parser, "1 + 2 * 3 - 4", "3");  // 1 + 6 - 4 = 3
	ok = ok && CheckParse(parser, "10 / 2 + 3 * 4", "17");  // 5 + 12 = 17

	// Test nested parentheses
	ok = ok && CheckParse(parser, "((1 + 2))", "3");
	ok = ok && CheckParse(parser, "((2 + 3) * (4 + 5))", "45");

	// Test assignment (returns assignment node, doesn't simplify)
	ok = ok && CheckParse(parser, "x = 5", "x = 5");
	ok = ok && CheckParse(parser, "y = 2 + 3", "y = 5");

	return ok;
}
Boolean UnitTests::CheckCodeGen(Parser parser,String input,List<String> expectedLines) {
	ASTNode ast = parser.Parse(input);
	if (parser.HadError()) {
		IOHelper::Print(Interp("Parse error for input: {}", input));
		return Boolean(false);
	}

	AssemblyEmitter emitter =  AssemblyEmitter::New();
	CodeGenerator gen =  CodeGenerator::New(emitter);
	gen.CompileFunction(ast, "@main");

	List<String> actualLines = emitter.GetLines();

	// Compare line by line (ignoring comments)
	if (actualLines.Count() != expectedLines.Count()) {
		IOHelper::Print(Interp("CodeGen test failed for: {}", input));
		IOHelper::Print(Interp("  Expected {} lines, got {}", expectedLines.Count(), actualLines.Count()));
		IOHelper::Print("  Actual output:");
		for (Int32 i = 0; i < actualLines.Count(); i++) {
			IOHelper::Print(Interp("    {}", actualLines[i]));
		}
		return Boolean(false);
	}

	for (Int32 i = 0; i < expectedLines.Count(); i++) {
		// Strip comments from actual line for comparison
		String actual = actualLines[i];
		Int32 commentPos = actual.IndexOf(';');
		if (commentPos >= 0) actual = actual.Substring(0, commentPos).TrimEnd();

		String expected = expectedLines[i];
		if (actual != expected) {
			IOHelper::Print(Interp("CodeGen test failed for: {}", input));
			IOHelper::Print(Interp("  Line {}: expected \"{}\" but got \"{}\"", i, expected, actual));
			return Boolean(false);
		}
	}

	return Boolean(true);
}
Boolean UnitTests::CheckBytecodeGen(Parser parser,String input,Int32 expectedInstructions,Int32 expectedConstants) {
	ASTNode ast = parser.Parse(input);
	if (parser.HadError()) {
		IOHelper::Print(Interp("Parse error for input: {}", input));
		return Boolean(false);
	}

	BytecodeEmitter emitter =  BytecodeEmitter::New();
	CodeGenerator gen =  CodeGenerator::New(emitter);
	FuncDef func = gen.CompileFunction(ast, "@main");

	if (func.Code().Count() != expectedInstructions) {
		IOHelper::Print(Interp("BytecodeGen test failed for: {}", input));
		IOHelper::Print(Interp("  Expected {} instructions, got {}", expectedInstructions, func.Code().Count()));
		return Boolean(false);
	}

	if (func.Constants().Count() != expectedConstants) {
		IOHelper::Print(Interp("BytecodeGen test failed for: {}", input));
		IOHelper::Print(Interp("  Expected {} constants, got {}", expectedConstants, func.Constants().Count()));
		return Boolean(false);
	}

	return Boolean(true);
}
Boolean UnitTests::TestCodeGenerator() {
	//IOHelper.Print("  Testing code generator...");
	Parser parser =  Parser::New();
	Boolean ok = Boolean(true);

	// Test simple integer (immediate form, no constants)
	ok = ok && CheckBytecodeGen(parser, "42", 2, 0);  // LOAD + RETURN

	// Test float (requires constant)
	ok = ok && CheckBytecodeGen(parser, "3.14", 2, 1);  // LOAD_kBC + RETURN

	// Test large integer (requires constant)
	ok = ok && CheckBytecodeGen(parser, "100000", 2, 1);  // LOAD_kBC + RETURN

	// Test string (requires constant)
	ok = ok && CheckBytecodeGen(parser, "\"hello\"", 2, 1);  // LOAD_kBC + RETURN

	// Test simple addition
	// With resultReg allocated first: LOAD r1,2; LOAD r2,3; ADD r0,r1,r2; RETURN
	ok = ok && CheckBytecodeGen(parser, "2 + 3", 4, 0);

	// Test assembly output for simple number
	ok = ok && CheckCodeGen(parser, "42",  List<String>::New({
		"  LOAD_rA_iBC r0, 42",
		"  RETURN"
	}));

	// Test assembly output for addition (resultReg r0 allocated first)
	ok = ok && CheckCodeGen(parser, "2 + 3",  List<String>::New({
		"  LOAD_rA_iBC r1, 2",
		"  LOAD_rA_iBC r2, 3",
		"  ADD_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test subtraction
	ok = ok && CheckCodeGen(parser, "10 - 4",  List<String>::New({
		"  LOAD_rA_iBC r1, 10",
		"  LOAD_rA_iBC r2, 4",
		"  SUB_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test multiplication
	ok = ok && CheckCodeGen(parser, "6 * 7",  List<String>::New({
		"  LOAD_rA_iBC r1, 6",
		"  LOAD_rA_iBC r2, 7",
		"  MUL_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test division
	ok = ok && CheckCodeGen(parser, "20 / 4",  List<String>::New({
		"  LOAD_rA_iBC r1, 20",
		"  LOAD_rA_iBC r2, 4",
		"  DIV_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test comparison (less than)
	ok = ok && CheckCodeGen(parser, "3 < 5",  List<String>::New({
		"  LOAD_rA_iBC r1, 3",
		"  LOAD_rA_iBC r2, 5",
		"  LT_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test comparison (greater than - uses swapped LT)
	ok = ok && CheckCodeGen(parser, "5 > 3",  List<String>::New({
		"  LOAD_rA_iBC r1, 5",
		"  LOAD_rA_iBC r2, 3",
		"  LT_rA_rB_rC r0, r2, r1",  // swapped: r2 < r1
		"  RETURN"
	}));

	// Test unary minus
	// r0 = result, r1 = 5, r2 = 0, SUB r0, r2, r1 (result = 0 - 5)
	ok = ok && CheckCodeGen(parser, "-5",  List<String>::New({
		"  LOAD_rA_iBC r1, 5",
		"  LOAD_rA_iBC r2, 0",
		"  SUB_rA_rB_rC r0, r2, r1",
		"  RETURN"
	}));

	// Test grouping (parentheses) - should compile inner expression directly
	ok = ok && CheckCodeGen(parser, "(42)",  List<String>::New({
		"  LOAD_rA_iBC r0, 42",
		"  RETURN"
	}));

	// Test list literal
	ok = ok && CheckCodeGen(parser, "[1, 2, 3]",  List<String>::New({
		"  LIST_rA_iBC r0, 3",
		"  LOAD_rA_iBC r1, 1",
		"  PUSH_rA_rB r0, r1, r0",
		"  LOAD_rA_iBC r1, 2",
		"  PUSH_rA_rB r0, r1, r0",
		"  LOAD_rA_iBC r1, 3",
		"  PUSH_rA_rB r0, r1, r0",
		"  RETURN"
	}));

	// Test empty list
	ok = ok && CheckCodeGen(parser, "[]",  List<String>::New({
		"  LIST_rA_iBC r0, 0",
		"  RETURN"
	}));

	// Test map literal
	ok = ok && CheckBytecodeGen(parser, "{}", 2, 0);  // MAP + RETURN

	// Test index access (resultReg r0 allocated first)
	ok = ok && CheckCodeGen(parser, "x[0]",  List<String>::New({
		"  GLOADC_rA_iBC r1, 0",   // x: free name, so a global reference
		"  LOAD_rA_iBC r2, 0",   // index 0
		"  IDXGET_rA_rB_rC r0, r1, r2",
		"  RETURN"
	}));

	// Test nested expression (precedence)
	// 2 + 3 * 4: outer result r0, load 2 into r1, inner mult result r2, load 3,4 into r3,r4
	// LOAD r1,2; LOAD r3,3; LOAD r4,4; MUL r2,r3,r4; ADD r0,r1,r2; RETURN
	ok = ok && CheckBytecodeGen(parser, "2 + 3 * 4", 6, 0);

	// Test register reuse with nested expressions
	// (1 + 2) + (3 + 4): outer r0, first group r1 (with r2,r3 for operands),
	// second group r2 (reused after freeing r2,r3), with r3,r4 for operands
	// LOAD r2,1; LOAD r3,2; ADD r1,r2,r3; LOAD r3,3; LOAD r4,4; ADD r2,r3,r4; ADD r0,r1,r2; RETURN
	ok = ok && CheckBytecodeGen(parser, "(1 + 2) + (3 + 4)", 8, 0);

	return ok;
}
Boolean UnitTests::TestEmitPatternValidation() {
	//IOHelper.Print("  Testing emit pattern validation...");
	Boolean ok = Boolean(true);

	// Test that GetEmitPattern correctly identifies patterns
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::RETURN) == EmitPattern::None,
		"RETURN should be EmitPattern.None");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::NOOP) == EmitPattern::None,
		"NOOP should be EmitPattern.None");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::LOCALS_rA) == EmitPattern::A,
		"LOCALS_rA should be EmitPattern.A");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::ARG_rA) == EmitPattern::A,
		"ARG_rA should be EmitPattern.A");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::LOAD_rA_iBC) == EmitPattern::AB,
		"LOAD_rA_iBC should be EmitPattern.AB");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::LOAD_rA_rB) == EmitPattern::ABC,
		"LOAD_rA_rB should be EmitPattern.ABC");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::ADD_rA_rB_rC) == EmitPattern::ABC,
		"ADD_rA_rB_rC should be EmitPattern.ABC");
	ok = ok && Assert(BytecodeUtil::GetEmitPattern(Opcode::LT_rA_rB_iC) == EmitPattern::ABC,
		"LT_rA_rB_iC should be EmitPattern.ABC");

	return ok;
}
Boolean UnitTests::TestLexer() {
	//IOHelper.Print("  Testing lexer...");
	Boolean ok = Boolean(true);

	// Helper to check a single token
	Lexer lexer;
	Token tok;

	// Test simple number
	lexer = Lexer("42");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER token");
	ok = ok && AssertEqual(tok.Text, "42");
	ok = ok && AssertEqual(tok.DoubleValue, 42);

	// Test float
	lexer = Lexer("3.14");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER token for float");
	ok = ok && AssertEqual(tok.Text, "3.14");

	// Test string
	lexer = Lexer("\"hello\"");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::STRING, "Expected STRING token");
	ok = ok && AssertEqual(tok.Text, "hello");
	ok = ok && Assert(!lexer.HadError(), "Expected no lexer error for closed string");

	// Test unterminated strings (at end of input, and at a line break)
	lexer = Lexer("\"hello");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::STRING, "Expected STRING token for unterminated string");
	ok = ok && Assert(lexer.HadError(), "Expected lexer error for string at end of input");
	lexer = Lexer("\"hello\nworld\"");
	tok = lexer.NextToken();
	ok = ok && AssertEqual(tok.Text, "hello");
	ok = ok && Assert(lexer.HadError(), "Expected lexer error for string spanning lines");

	// Test leading-dot number
	lexer = Lexer(".5");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER token for .5");
	ok = ok && AssertEqual(tok.DoubleValue, 0.5);

	// Test identifier
	lexer = Lexer("myVar");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::IDENTIFIER, "Expected IDENTIFIER token");
	ok = ok && AssertEqual(tok.Text, "myVar");

	// Test operators
	lexer = Lexer("+ - * / %");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::PLUS, "Expected PLUS");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::MINUS, "Expected MINUS");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::TIMES, "Expected TIMES");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::DIVIDE, "Expected DIVIDE");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::MOD, "Expected MOD");

	// Test comparison operators
	lexer = Lexer("== != < > <= >=");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::EQUALS, "Expected EQUALS");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::NOT_EQUAL, "Expected NOT_EQUAL");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::LESS_THAN, "Expected LESS_THAN");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::GREATER_THAN, "Expected GREATER_THAN");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::LESS_EQUAL, "Expected LESS_EQUAL");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::GREATER_EQUAL, "Expected GREATER_EQUAL");

	// Test keywords
	lexer = Lexer("and or not");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::AND, "Expected AND");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::OR, "Expected OR");
	ok = ok && Assert(lexer.NextToken().Type == TokenType::NOT, "Expected NOT");

	// Test comment at end of line
	lexer = Lexer("42 // this is a comment");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER before comment");
	ok = ok && AssertEqual(tok.Text, "42");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::COMMENT, "Expected COMMENT token");
	ok = ok && AssertEqual(tok.Text, "// this is a comment");

	// Test comment-only line
	lexer = Lexer("// just a comment");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::COMMENT, "Expected COMMENT token for comment-only");
	ok = ok && AssertEqual(tok.Text, "// just a comment");

	// Test comment followed by newline and more code
	lexer = Lexer("x // comment\ny");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::IDENTIFIER, "Expected IDENTIFIER x");
	ok = ok && AssertEqual(tok.Text, "x");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::COMMENT, "Expected COMMENT");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::EOL, "Expected EOL after comment");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::IDENTIFIER, "Expected IDENTIFIER y");
	ok = ok && AssertEqual(tok.Text, "y");

	// Test division vs comment
	lexer = Lexer("10 / 2");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER 10");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::DIVIDE, "Expected DIVIDE, not COMMENT");
	tok = lexer.NextToken();
	ok = ok && Assert(tok.Type == TokenType::NUMBER, "Expected NUMBER 2");

	return ok;
}
	static List<String> gTestOutput;
List<String> UnitTests::RunREPLSequence(List<String> inputs) {
	List<String> output =  List<String>::New();
	gTestOutput = output;
	Interpreter interp =  Interpreter::New();
	interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.set_implicitOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
	for (Int32 i = 0; i < inputs.Count(); i++) {
		interp.REPL(inputs[i]);
	}
	return output;
}
Boolean UnitTests::TestParserNeedMoreInput() {
	Boolean ok = Boolean(true);

	// Incomplete while block should need more input
	Parser parser =  Parser::New();
	parser.Init("while true");
	parser.ParseProgram();
	ok = ok && Assert(parser.NeedMoreInput(), "while without end should need more input");

	// Incomplete if block
	parser =  Parser::New();
	parser.Init("if true then");
	parser.ParseProgram();
	ok = ok && Assert(parser.NeedMoreInput(), "if-then without end should need more input");

	// Incomplete for block
	parser =  Parser::New();
	parser.Init("for i in range(10)");
	parser.ParseProgram();
	ok = ok && Assert(parser.NeedMoreInput(), "for without end should need more input");

	// Incomplete function block
	parser =  Parser::New();
	parser.Init("f = function(x)");
	parser.ParseProgram();
	ok = ok && Assert(parser.NeedMoreInput(), "function without end should need more input");

	// Complete statement should NOT need more input
	parser =  Parser::New();
	parser.Init("x = 42");
	parser.ParseProgram();
	ok = ok && Assert(!parser.NeedMoreInput(), "complete statement should not need more input");

	// Syntax error should NOT be treated as need-more-input
	parser =  Parser::New();
	parser.Init("if + then");
	parser.ParseProgram();
	ok = ok && Assert(!parser.NeedMoreInput(), "syntax error should not be need-more-input");

	if (!ok) IOHelper::Print("TestParserNeedMoreInput FAILED");
	return ok;
}
Boolean UnitTests::TestREPL() {
	Boolean ok = Boolean(true);

	// Test 1: Simple global persistence
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("x = 42");
		inputs.Add("print x");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "42",
			StringUtils::Format("Global persistence: expected '42' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 2: Global update (x = x + 1)
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("x = 10");
		inputs.Add("x = x + 1");
		inputs.Add("print x");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "11",
			StringUtils::Format("Global update: expected '11' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 3: Function reading globals implicitly
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function; print x; end function");
		inputs.Add("x = 42; f");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "42",
			StringUtils::Format("Function accessing globals (implicitly): expected '42' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 3b: Function reading globals explicitly
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function; print globals.x; end function");
		inputs.Add("x = 42; f");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "42",
			StringUtils::Format("Function accessing globals (explicitly): expected '42' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 3b: Function updating globals, then read in main
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("incX = function; globals.x += 1; end function");
		inputs.Add("x = 10; incX; print x");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "11",
			StringUtils::Format("Function updating global: expected '11' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 4: Implicit output for bare expression
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("2 + 3");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "5",
			StringUtils::Format("Implicit output: expected '5' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 5: No implicit output for assignment
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("x = 42");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() == 0,
			StringUtils::Format("Assignment should not produce output, got {0} items",
				output.Count()));
	}

	// Test 6: Multi-line block via NeedMoreInput
	{
		Interpreter interp =  Interpreter::New();
		List<String> output =  List<String>::New();
		gTestOutput = output;
		interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
		interp.REPL("if true then");
		ok = ok && Assert(interp.NeedMoreInput(), "After 'if true then', should need more input");
		interp.REPL("print 99");
		ok = ok && Assert(interp.NeedMoreInput(), "After body line, should still need more input");
		interp.REPL("end if");
		ok = ok && Assert(!interp.NeedMoreInput(), "After 'end if', should not need more input");
		ok = ok && Assert(output.Count() >= 1 && output[0] == "99",
			StringUtils::Format("Multi-line if: expected '99' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 7: Function call with argument across REPL entries
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function(s)");
		inputs.Add("return s * 4");
		inputs.Add("end function");
		inputs.Add("print f(\"spam\")");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "spamspamspamspam",
			StringUtils::Format("Function call with arg: expected 'spamspamspamspam' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 8: Function call as expression (implicit output) — not via print
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function(s)");
		inputs.Add("return s * 4");
		inputs.Add("end function");
		inputs.Add("f(\"spam\")");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "spamspamspamspam",
			StringUtils::Format("Function call implicit output: expected 'spamspamspamspam' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 9: Function call result used in expression
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function(s)");
		inputs.Add("return s * 4");
		inputs.Add("end function");
		inputs.Add("print f(\"spam \") + \"and spam!\"");
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 1 && output[0] == "spam spam spam spam and spam!",
			StringUtils::Format("Function call in expression: expected 'spam spam spam spam and spam!' but got {0}",
				output.Count() > 0 ? output[0] : "(empty)"));
	}

	// Test 10: Multiple functions
	{
		List<String> inputs =  List<String>::New();
		inputs.Add("f = function; return 101; end function");
		inputs.Add("g = function; return 202; end function");
		inputs.Add("print f");
		inputs.Add("print g");
		inputs.Add("print f(\"spam \") + \" and spam!\"");			
		List<String> output = RunREPLSequence(inputs);
		ok = ok && Assert(output.Count() >= 2 && output[0] == "101" && output[1] == "202",
			StringUtils::Format("Multi-function test: expected 101 and 102 but got {0} and {1}",
				output[0], output[1]));
	}

	if (!ok) IOHelper::Print("TestREPL FAILED");
	return ok;
}
Boolean UnitTests::TestResetPreservingGlobals() {
	Boolean ok = Boolean(true);

	List<String> output =  List<String>::New();
	gTestOutput = output;
	Interpreter interp;
	interp =  Interpreter::New("a = 42\ns = \"kept\"\nf = function; return a * 2; end function");
	interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.RunUntilDone(10, Boolean(false));
	ok = ok && Assert(output.Count() == 0,
		StringUtils::Format("first program should print nothing, got {0} lines", output.Count()));

	// Chain to a second program.  It reads a global it never assigns (s),
	// reads then reassigns another (a), and calls a function the first
	// program defined -- which must still see the globals through its
	// closure, and must still find the `print` intrinsic on the new VM.
	interp.ResetPreservingGlobals("print s\nprint a\nprint f\na = 7\nprint a");
	// Collect before running: the preserved globals are reachable only as
	// the new VM's persistent globals map, so this fails if that map (and
	// the gathered entries in it) is not treated as a GC root.
	GCManager::CollectGarbage();
	interp.RunUntilDone(10, Boolean(false));

	ok = ok && Assert(output.Count() == 4,
		StringUtils::Format("chained program should print 4 lines, got {0}", output.Count()));
	if (output.Count() == 4) {
		ok = ok && Assert(output[0] == "kept",
			StringUtils::Format("global untouched by new program: expected 'kept', got '{0}'", output[0]));
		ok = ok && Assert(output[1] == "42",
			StringUtils::Format("global read before reassignment: expected '42', got '{0}'", output[1]));
		ok = ok && Assert(output[2] == "84",
			StringUtils::Format("function from old program: expected '84', got '{0}'", output[2]));
		ok = ok && Assert(output[3] == "7",
			StringUtils::Format("global reassigned by new program: expected '7', got '{0}'", output[3]));
	}

	// A plain Reset must still start clean.
	interp.Reset("if globals.hasIndex(\"a\") then print \"leaked\" else print \"clean\"");
	interp.RunUntilDone(10, Boolean(false));
	ok = ok && Assert(output.Count() == 5 && output[4] == "clean",
		StringUtils::Format("plain Reset should not preserve globals, got '{0}'",
			output.Count() > 4 ? output[4] : "(no output)"));

	if (!ok) IOHelper::Print("TestResetPreservingGlobals FAILED");
	return ok;
}
void UnitTests::CollectAndChurn() {
	GCManager::FullCollectGarbage();
	FuncDef dummy =  FuncDef::New();
	for (Int32 i = 0; i < 2000; i++) {
		Value junk = Value::make_string(StringUtils::Format("junk string number {0}, padded out to heap length.....", i));
		Value junkFunc = Value::make_funcref(dummy, Value::Null);
	}
}
Boolean UnitTests::TestCompiledProgram() {
	Boolean ok = Boolean(true);

	Value err;
	String src = "tail = \" and this is a string constant long enough to live on the heap\"\nf = function(x); return x + \" -- also a rather long string constant, in a nested function\"; end function\nprint f(\"one\") + tail";
	CompiledProgram compiled = Interpreter::CompileProgram(src, "prog.ms", &err);
	ok = ok && Assert(!IsNull(compiled) && err.IsNull(), "CompileProgram should succeed");
	if (!ok) {
		IOHelper::Print("TestCompiledProgram FAILED");
		return ok;
	}
	FuncDef mainFunc = compiled.MainFunction();
	ok = ok && Assert(mainFunc.Name() == "@main", "MainFunction() should be @main");
	ok = ok && Assert(mainFunc.FileName() == "prog.ms", "FileName should be recorded");
	String expected = "one -- also a rather long string constant, in a nested function and this is a string constant long enough to live on the heap";

	List<String> output =  List<String>::New();
	gTestOutput = output;
	for (Int32 round = 0; round < 3; round++) {
		CollectAndChurn();
		Interpreter interp =  Interpreter::New();
		interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
		interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
		interp.Reset(compiled);
		interp.RunUntilDone(10, Boolean(false));
		// And once more in the same interpreter, after another collection.
		CollectAndChurn();
		interp.Restart();
		interp.RunUntilDone(10, Boolean(false));
		interp.Reset();
	}
	ok = ok && Assert(output.Count() == 6,
		StringUtils::Format("expected 6 lines of output, got {0}", output.Count()));
	for (Int32 i = 0; i < output.Count(); i++) {
		ok = ok && Assert(output[i] == expected,
			StringUtils::Format("run {0}: got '{1}'", i, output[i]));
	}
	compiled.Release();
	compiled.Release();   // harmless the second time

	// A compile error: null program, error set.
	CompiledProgram bad = Interpreter::CompileProgram("x = (1 +", "bad.ms", &err);
	ok = ok && Assert(IsNull(bad), "a compile error should return null");
	ok = ok && Assert(!err.IsNull(), "a compile error should set error");

	// A module compiles the same way.
	CompiledProgram module = Interpreter::CompileModule("x = 1", "mod.ms", &err);
	ok = ok && Assert(!IsNull(module) && err.IsNull(), "CompileModule should succeed");
	if (!IsNull(module)) module.Release();

	// An empty program compiles, and runs to completion.
	CompiledProgram empty = Interpreter::CompileProgram("", "", &err);
	ok = ok && Assert(!IsNull(empty) && err.IsNull(), "an empty program should compile");
	if (!IsNull(empty)) {
		Interpreter interp2 =  Interpreter::New();
		interp2.Reset(empty);
		interp2.RunUntilDone(10, Boolean(false));
		ok = ok && Assert(interp2.Done(), "an empty program should finish");
		empty.Release();
	}

	if (!ok) IOHelper::Print("TestCompiledProgram FAILED");
	return ok;
}
Int32 UnitTests::StepToEnd(CompileJob job,Int32 lineBudget) {
	Int32 steps = 0;
	while (Boolean(true)) {
		steps = steps + 1;
		if (job.Step(lineBudget)) break;
		CollectAndChurn();
	}
	return steps;
}
Boolean UnitTests::TestCompileJob() {
	Boolean ok = Boolean(true);

	String src = "tail = \" and this is a string constant long enough to live on the heap\"\n\nf = function(x)\n\treturn x + \" -- also a rather long string constant, in a nested function\"\nend function\ng = function(x)\n\treturn f(x) + tail\nend function\nprint g(\"one\")\n";
	String expected = "one -- also a rather long string constant, in a nested function and this is a string constant long enough to live on the heap";

	// Budget 1: a step per statement (lines 1-2, 3-5, 6-8, 9).
	// Budget 3: lines 1-5, 6-8, 9.
	List<String> output =  List<String>::New();
	gTestOutput = output;
	for (Int32 budget = 1; budget <= 3; budget = budget + 2) {
		CompileJob job =  CompileJob::New(src, "sliced.ms", Boolean(false));
		Int32 steps = StepToEnd(job, budget);
		Int32 expectedSteps = 4;
		if (budget == 3) expectedSteps = 3;
		ok = ok && Assert(steps == expectedSteps,
			StringUtils::Format("budget {0}: expected {1} steps, took {2}", budget, expectedSteps, steps));
		ok = ok && Assert(job.Done() && job.Error().IsNull(), "the job should finish without error");
		CompiledProgram program = job.Program();
		ok = ok && Assert(!IsNull(program), "Program() should return the program");
		if (IsNull(program)) break;
		FuncDef mainFunc = program.MainFunction();
		ok = ok && Assert(mainFunc.Name() == "@main", "MainFunction() should be @main");
		CollectAndChurn();
		Interpreter interp =  Interpreter::New();
		interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
		interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
		interp.Reset(program);
		interp.RunUntilDone(10, Boolean(false));
		interp.Reset();
		program.Release();
	}
	ok = ok && Assert(output.Count() == 2,
		StringUtils::Format("expected 2 lines of output, got {0}", output.Count()));
	for (Int32 i = 0; i < output.Count(); i++) {
		ok = ok && Assert(output[i] == expected,
			StringUtils::Format("run {0}: got '{1}'", i, output[i]));
	}

	// A module, in slices.
	CompileJob modJob =  CompileJob::New("x = 1\ny = 2\nz = 3\n", "mod.ms", Boolean(true));
	ok = ok && Assert(StepToEnd(modJob, 1) == 3, "a 3-line module should take 3 steps at budget 1");
	CompiledProgram module = modJob.Program();
	ok = ok && Assert(!IsNull(module), "a module job should succeed");
	if (!IsNull(module)) {
		FuncDef modMain = module.MainFunction();
		ok = ok && Assert(modMain.Name() == "mod.ms", "a module's @main is named for its file");
		module.Release();
	}

	// A compile error (line 2), then a parse error (line 4): as for a
	// one-step compile, the parse error is the one reported.
	CompileJob badJob =  CompileJob::New("f = function\n\tx = x + 1\nend function\ny = (2 +\n", "bad.ms", Boolean(false));
	StepToEnd(badJob, 1);
	ok = ok && Assert(badJob.Done(), "a job with errors should still finish");
	CompiledProgram badProgram = badJob.Program();
	ok = ok && Assert(IsNull(badProgram), "a job with errors should have no program");
	String badMsg = StringUtils::Format("{0}", badJob.Error().Message());
	ok = ok && Assert(badMsg == "Expected ')' after expression",
		StringUtils::Format("expected the parse error, got '{0}'", badMsg));

	// A released job stops, with no result.
	CompileJob dropped =  CompileJob::New(src, "dropped.ms", Boolean(false));
	ok = ok && Assert(!dropped.Step(1), "the first step should not finish the job");
	dropped.Release();
	ok = ok && Assert(dropped.Step(1), "a released job should be done");
	CompiledProgram droppedProgram = dropped.Program();
	ok = ok && Assert(IsNull(droppedProgram), "a released job should have no program");
	dropped.Release();   // harmless the second time

	if (!ok) IOHelper::Print("TestCompileJob FAILED");
	return ok;
}
List<Byte> UnitTests::CopyBytes(List<Byte> bytes) {
	List<Byte> result =  List<Byte>::New(bytes.Count());
	for (Int32 i = 0; i < bytes.Count(); i++) result.Add(bytes[i]);
	return result;
}
Boolean UnitTests::TestBytecodeFile() {
	Boolean ok = Boolean(true);
	String src = "x = 1\nf = function(a=[1, 2], b={\"k\": 3})\n\treturn a.len + b.k\nend function\ny = f\n";
	Value err;
	List<Byte> bytes = BytecodeFile::Build(src, "made.ms", &err);
	ok = ok && Assert(!IsNull(bytes), "Build should succeed");
	if (IsNull(bytes)) return Boolean(false);

	// The same source always gives the same bytes.
	List<Byte> again = BytecodeFile::Build(src, "made.ms", &err);
	Boolean same = (again.Count() == bytes.Count());
	for (Int32 i = 0; same && i < bytes.Count(); i++) same = (again[i] == bytes[i]);
	ok = ok && Assert(same, "Build should be deterministic");

	// Load as a program, under a new name.
	String problem;
	CompiledProgram program = BytecodeFile::Load(bytes, Boolean(false), "run.ms", Boolean(true), src, &problem);
	ok = ok && Assert(!IsNull(program), StringUtils::Format("Load as program failed: {0}", problem));
	if (!IsNull(program)) {
		FuncDef mainFunc = program.MainFunction();
		ok = ok && Assert(mainFunc.Name() == "@main", "a program's @main should be @main");
		ok = ok && Assert(mainFunc.FileName() == "run.ms", "FileName should be the name loaded under");
		ok = ok && Assert(program.Functions().Count() == 2, "should have @main and f");
		if (program.Functions().Count() == 2) {
			FuncDef f = program.Functions()[1];
			ok = ok && Assert(f.SourceLoc() == "run.ms line 2", StringUtils::Format("SourceLoc renamed: got '{0}'", f.SourceLoc()));
			ok = ok && Assert(f.ParamNames().Count() == 2, "f should have 2 parameters");
			ok = ok && Assert(f.ParamDefaults()[0].IsList() && f.ParamDefaults()[0].IsFrozen(), "list default should be a frozen list");
			ok = ok && Assert(f.ParamDefaults()[1].IsMap() && f.ParamDefaults()[1].IsFrozen(), "map default should be a frozen map");
		}
		// Code and line numbers match a fresh compile, function by function.
		CompiledProgram fresh = Interpreter::CompileProgram(src, "run.ms", &err);
		Boolean match = (fresh.Functions().Count() == program.Functions().Count());
		for (Int32 i = 0; match && i < fresh.Functions().Count(); i++) {
			FuncDef a = fresh.Functions()[i];
			FuncDef b = program.Functions()[i];
			match = (a.Code().Count() == b.Code().Count() && a.MaxRegs() == b.MaxRegs()
				&& a.Constants().Count() == b.Constants().Count() && a.GlobalNames().Count() == b.GlobalNames().Count());
			for (Int32 pc = 0; match && pc < a.Code().Count(); pc++) {
				match = (a.Code()[pc] == b.Code()[pc] && a.GetLineNumber(pc) == b.GetLineNumber(pc));
			}
		}
		ok = ok && Assert(match, "loaded code and line numbers should match a fresh compile");
		fresh.Release();
		program.Release();
	}

	// Load as a module: @main is named for its file.
	CompiledProgram module = BytecodeFile::Load(bytes, Boolean(true), "lib/mod.ms", Boolean(true), src, &problem);
	ok = ok && Assert(!IsNull(module), StringUtils::Format("Load as module failed: {0}", problem));
	if (!IsNull(module)) {
		FuncDef modMain = module.MainFunction();
		ok = ok && Assert(modMain.Name() == "lib/mod.ms", "a module's @main is named for its file");
		module.Release();
	}

	// Differences in line endings don't make the file out of date.
	String crlf = "x = 1\r\nf = function(a=[1, 2], b={\"k\": 3})\r\n\treturn a.len + b.k\r\nend function\r\ny = f\r\n\r\n";
	CompiledProgram p2 = BytecodeFile::Load(bytes, Boolean(false), "", Boolean(true), crlf, &problem);
	ok = ok && Assert(!IsNull(p2), "line endings alone should not matter");
	if (!IsNull(p2)) p2.Release();

	// A change to the source does.
	p2 = BytecodeFile::Load(bytes, Boolean(false), "", Boolean(true), src + "z = 2\n", &problem);
	ok = ok && Assert(IsNull(p2) && problem == "is out of date with its source",
		StringUtils::Format("changed source: got '{0}'", problem));
	// ...unless there is no source to compare with.
	p2 = BytecodeFile::Load(bytes, Boolean(false), "", Boolean(false), "", &problem);
	ok = ok && Assert(!IsNull(p2), "with no source, the file should load");
	if (!IsNull(p2)) p2.Release();

	// A different stamp (here, a changed byte in it) is refused.
	List<Byte> bad = CopyBytes(bytes);
	bad[10] = (Byte)(bad[10] ^ 1);
	p2 = BytecodeFile::Load(bad, Boolean(false), "", Boolean(false), "", &problem);
	ok = ok && Assert(IsNull(p2) && problem == "was compiled by a different version of MiniScript",
		StringUtils::Format("changed stamp: got '{0}'", problem));

	// A truncated file is refused.
	bad = CopyBytes(bytes);
	bad.RemoveAt(bad.Count() - 1);
	p2 = BytecodeFile::Load(bad, Boolean(false), "", Boolean(false), "", &problem);
	ok = ok && Assert(IsNull(p2) && problem == "is damaged",
		StringUtils::Format("truncated: got '{0}'", problem));

	// Something else entirely is refused.
	bad = BytecodeFile::Utf8Bytes("Dear diary, today I wrote a file called foo.msc");
	p2 = BytecodeFile::Load(bad, Boolean(false), "", Boolean(false), "", &problem);
	ok = ok && Assert(IsNull(p2) && problem == "is not a MiniScript bytecode file",
		StringUtils::Format("not bytecode: got '{0}'", problem));

	// A file with only a program section can't be imported.
	CompiledProgram compiled = Interpreter::CompileProgram(src, "made.ms", &err);
	List<Byte> programOnly = BytecodeFile::Save(compiled, nullptr, src, &problem);
	compiled.Release();
	p2 = BytecodeFile::Load(programOnly, Boolean(true), "", Boolean(false), "", &problem);
	ok = ok && Assert(IsNull(p2) && problem == "holds no compiled module",
		StringUtils::Format("no module: got '{0}'", problem));
	p2 = BytecodeFile::Load(programOnly, Boolean(false), "", Boolean(false), "", &problem);
	ok = ok && Assert(!IsNull(p2), "the program section alone should load");
	if (!IsNull(p2)) p2.Release();

	if (!ok) IOHelper::Print("TestBytecodeFile FAILED");
	return ok;
}
Boolean UnitTests::TestIntrinsicSet() {
	Boolean ok = Boolean(true);
	List<String> output =  List<String>::New();
	gTestOutput = output;

	// A registered (host) intrinsic, and an unregistered one that only VMs
	// given a set with it will have.
	Intrinsic host = Intrinsic::Create("__testSetHost");
	host.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult::Null;
	});
	Intrinsic emit = Intrinsic::CreateUnregistered("_emit");
	emit.AddParam("x");
	emit.set_AffectsState(Boolean(true));
	emit.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		gTestOutput.Add(ctx.GetArg(0).ToString(nullptr));
		return IntrinsicResult::Null;
	});

	IntrinsicSet def = IntrinsicSet::Default();
	ok = ok && Assert(def.IsFrozen(), "the default set should be frozen");
	ok = ok && Assert(def.Contains("print") && def.Contains("__testSetHost"), "the default set should have every registered intrinsic");
	ok = ok && Assert(!def.Contains("_emit"), "the default set should not have unregistered intrinsics");
	ok = ok && Assert(!def.Add(emit), "a frozen set should refuse Add");
	IntrinsicSet core = IntrinsicSet::Core();
	ok = ok && Assert(core.Contains("print") && core.Contains("len"), "Core should have the core intrinsics");
	ok = ok && Assert(!core.Contains("__testSetHost"), "Core should not have host intrinsics");

	IntrinsicSet restricted = IntrinsicSet::Core();
	ok = ok && Assert(restricted.Remove("print"), "Remove should remove");
	ok = ok && Assert(!restricted.Remove("print"), "Remove of a missing name should return false");
	ok = ok && Assert(restricted.Add(emit), "Add of an unregistered intrinsic should work");
	ok = ok && Assert(!restricted.Add("noSuchIntrinsic"), "Add of an unknown name should return false");
	String src = "_emit intrinsics.hasIndex(\"print\")\n_emit intrinsics.hasIndex(\"_emit\")\n_emit intrinsics.len\nf = function; return @print; end function\n_emit f";
	String count = StringUtils::Format("{0}", restricted.Count());
	// Two interpreters sharing the set.
	for (Int32 round = 0; round < 2; round++) {
		Interpreter interp =  Interpreter::New();
		interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(String("ERR ") + s); });
		interp.set_Intrinsics(restricted);
		interp.Reset(src);
		interp.RunUntilDone(10, Boolean(false));
	}
	ok = ok && Assert(output.Count() == 8, StringUtils::Format("expected 8 lines of output, got {0}", output.Count()));
	for (Int32 round = 0; round < 2 && output.Count() == 8; round++) {
		ok = ok && Assert(output[round*4] == "0", "restricted VM: intrinsics should not list print");
		ok = ok && Assert(output[round*4+1] == "1", "restricted VM: intrinsics should list _emit");
		ok = ok && Assert(output[round*4+2] == count, "restricted VM: intrinsics should list just its set");
		ok = ok && Assert(output[round*4+3].IndexOf("ERR ") == 0 && output[round*4+3].IndexOf("print") > 0,
			StringUtils::Format("restricted VM: print should be undefined, got: {0}", output[round*4+3]));
	}
	ok = ok && Assert(restricted.IsFrozen(), "giving a set to a VM should freeze it");
	ok = ok && Assert(!restricted.Add("print"), "a frozen set should refuse Add");
	IntrinsicSet copy = restricted.Copy();
	ok = ok && Assert(!copy.IsFrozen() && copy.Add("print") && copy.Count() == restricted.Count() + 1, "a copy should be unfrozen");

	// A default VM doesn't have the unregistered intrinsic.
	output.Clear();
	Interpreter plain =  Interpreter::New();
	plain.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	plain.set_errorOutput([](String s, Boolean) { gTestOutput.Add(String("ERR ") + s); });
	plain.Reset("print intrinsics.hasIndex(\"_emit\")\nprint intrinsics.hasIndex(\"__testSetHost\")\n_emit 1");
	plain.RunUntilDone(10, Boolean(false));
	ok = ok && Assert(output.Count() == 3 && output[0] == "0" && output[1] == "1"
		&& output[2].IndexOf("ERR ") == 0 && output[2].IndexOf("_emit") > 0,
		"a default VM should have registered intrinsics but not unregistered ones");

	if (!ok) IOHelper::Print("TestIntrinsicSet FAILED");
	return ok;
}
Boolean UnitTests::TestTypeMapIsolation() {
	Boolean ok = Boolean(true);

	List<String> output =  List<String>::New();
	gTestOutput = output;
	Interpreter a;
	a =  Interpreter::New(
		"list.double = function; return self + self; end function\nstring.shout = function; return self.upper + \"!\"; end function\nprint [1].double\nprint \"hi\".shout");
	a.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	a.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
	a.RunUntilDone(10, Boolean(false));

	Interpreter b =  Interpreter::New("print list.hasIndex(\"double\")\nprint string.hasIndex(\"shout\")\nprint [] isa list");
	b.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	b.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });
	b.RunUntilDone(10, Boolean(false));

	// A chained program keeps the namespace, so it keeps the added methods.
	a.ResetPreservingGlobals("print [2].double");
	GCManager::CollectGarbage();
	a.RunUntilDone(10, Boolean(false));

	// A new program gets a new namespace, and so the original type maps.
	a.Reset("print list.hasIndex(\"double\")");
	a.RunUntilDone(10, Boolean(false));

	ok = ok && Assert(output.Count() == 7,
		StringUtils::Format("expected 7 lines of output, got {0}", output.Count()));
	if (output.Count() == 7) {
		ok = ok && Assert(output[0] == "[1, 1]",
			StringUtils::Format("added list method: expected '[1, 1]', got '{0}'", output[0]));
		ok = ok && Assert(output[1] == "HI!",
			StringUtils::Format("added string method: expected 'HI!', got '{0}'", output[1]));
		ok = ok && Assert(output[2] == "0",
			StringUtils::Format("other interpreter saw list.double: got '{0}'", output[2]));
		ok = ok && Assert(output[3] == "0",
			StringUtils::Format("other interpreter saw string.shout: got '{0}'", output[3]));
		ok = ok && Assert(output[4] == "1",
			StringUtils::Format("[] isa list in other interpreter: expected '1', got '{0}'", output[4]));
		ok = ok && Assert(output[5] == "[2, 2]",
			StringUtils::Format("chained program lost list.double: got '{0}'", output[5]));
		ok = ok && Assert(output[6] == "0",
			StringUtils::Format("plain Reset kept list.double: got '{0}'", output[6]));
	}

	if (!ok) IOHelper::Print("TestTypeMapIsolation FAILED");
	return ok;
}
Value UnitTests::BuildPerProgramTestMap() {
	Value m = Value::make_map(2);
	m.MapSet("greeting", "hello there");
	return m;
}
Boolean UnitTests::TestPerProgram() {
	Boolean ok = Boolean(true);
	PerProgram pp = PerProgram::New(UnitTests::BuildPerProgramTestMap, "ppTest");
	Interpreter a =  Interpreter::New("x = 1");
	Interpreter b =  Interpreter::New("x = 2");

	Value va = pp.GetFor(a.GetGlobals());
	Value vb = pp.GetFor(b.GetGlobals());
	ok = ok && Assert(va.IsMap(), "PerProgram value should be the built map");
	ok = ok && Assert(pp.GetFor(a.GetGlobals()).RefEquals(va), "same program should get the same value");
	ok = ok && Assert(!vb.RefEquals(va), "different programs should get different values");
	ok = ok && Assert(a.GetGlobals().PerProgramName(va) == "ppTest", "display name should be registered");

	// Kept alive by the namespace alone.
	GCManager::FullCollectGarbage();
	Value greeting;
	ok = ok && Assert(va.TryGet(Value::make_string("greeting"), &greeting)
		&& greeting.ToString(nullptr) == "hello there", "value should survive a full collection");

	// Cleared by ClearGlobals (what `reset` does), then rebuilt on request.
	a.ClearGlobals();
	Value va2 = pp.GetFor(a.GetGlobals());
	ok = ok && Assert(va2.IsMap() && !va2.RefEquals(va), "ClearGlobals should cause a fresh value to be built");
	ok = ok && Assert(pp.GetFor(b.GetGlobals()).RefEquals(vb), "ClearGlobals on one program must not affect another");

	if (!ok) IOHelper::Print("TestPerProgram FAILED");
	return ok;
}
Boolean UnitTests::TestHostGlobals() {
	Boolean ok = Boolean(true);

	List<String> output =  List<String>::New();
	gTestOutput = output;
	Interpreter interp;
	interp =  Interpreter::New("print seeded\nresult = seeded * 2\nmine = \"here\"");
	interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });

	// Seed before anything is compiled -- there is no VM at this point.
	interp.SetGlobalValue("seeded", Value(21));
	ok = ok && Assert(interp.GetGlobalValue("seeded") == Value(21),
		"host Set then Get, before the first compile");

	interp.RunUntilDone(10, Boolean(false));
	ok = ok && Assert(output.Count() == 1 && output[0] == "21",
		StringUtils::Format("program should see the seeded global, got '{0}'",
			output.Count() > 0 ? output[0] : "(no output)"));

	// Read after the program has ended.  Both a global the program computed
	// from the seed and one it invented from nothing must still be there;
	// @main's registers are long gone, and that used to take half of them
	// with it.
	ok = ok && Assert(interp.GetGlobalValue("result") == Value(42),
		"global computed by the program, read after it ended");
	ok = ok && Assert(interp.GetGlobalValue("mine") == Value::make_string("here"),
		"global created by the program, read after it ended");

	// An unset name is null, not an error and not the Unassigned sentinel.
	ok = ok && Assert(interp.GetGlobalValue("neverSet").IsNull(),
		"unset global should read as null");

	// Reset drops the namespace.
	interp.Reset("");
	ok = ok && Assert(interp.GetGlobalValue("mine").IsNull(),
		"Reset should discard globals");

	if (!ok) IOHelper::Print("TestHostGlobals FAILED");
	return ok;
}
Boolean UnitTests::TestGlobalsSwitch() {
	Boolean ok = Boolean(true);

	List<String> output =  List<String>::New();
	gTestOutput = output;
	Interpreter interp;
	// Reads three globals it never assigns; gamma is read from inside a
	// function, so it exercises an inner FuncDef's reference table too (each
	// FuncDef carries its own cache and its own guard).
	interp =  Interpreter::New("print alpha\nprint beta\nshow = function; return gamma; end function\nprint show");
	interp.set_standardOutput([](String s, Boolean) { gTestOutput.Add(s); });
	interp.set_errorOutput([](String s, Boolean) { gTestOutput.Add(s); });

	// Namespace A: the interpreter's own.  Seeding order fixes the slots.
	interp.SetGlobalValue("alpha", Value::make_string("A-alpha"));
	interp.SetGlobalValue("beta",  Value::make_string("A-beta"));
	interp.SetGlobalValue("gamma", Value::make_string("A-gamma"));
	Globals gA = interp.GetGlobals();

	// Namespace B: same three names, seeded in a rotated order so no name
	// keeps its slot number.  Globals.Create roots the map, so B survives
	// collection while we hold it.
	Globals gB = Globals::Create();
	gB.SetSlot(gB.Resolve(Value::make_string("gamma")), Value::make_string("B-gamma"));
	gB.SetSlot(gB.Resolve(Value::make_string("alpha")), Value::make_string("B-alpha"));
	gB.SetSlot(gB.Resolve(Value::make_string("beta")),  Value::make_string("B-beta"));

	ok = ok && Assert(gA.Id() != gB.Id(), "two namespaces must have distinct Ids");
	// If these ever coincide the test still passes, but stops proving anything.
	ok = ok && Assert(gA.Find(Value::make_string("alpha")) != gB.Find(Value::make_string("alpha"))
	              && gA.Find(Value::make_string("beta"))  != gB.Find(Value::make_string("beta"))
	              && gA.Find(Value::make_string("gamma")) != gB.Find(Value::make_string("gamma")),
		"test setup: every shared name must sit at a different slot in A and B");

	// Run 1: namespace A.
	interp.RunUntilDone(10, Boolean(false));
	ok = ok && CheckGlobalsSwitchRun(output, 0, "A", "first run, in namespace A");

	// Run 2: point the VM at B and run the very same FuncDefs.  Their caches
	// now name slots in A, and every one of them is wrong for B.
	VM theVM = interp.vm();
	theVM.SetGlobals(gB);
	interp.Restart();
	interp.RunUntilDone(10, Boolean(false));
	ok = ok && CheckGlobalsSwitchRun(output, 3, "B", "second run, after switching to namespace B");

	// Run 3: back to A.  The caches now name B's slots, so this catches a
	// guard that only invalidates once.
	theVM.SetGlobals(gA);
	interp.Restart();
	interp.RunUntilDone(10, Boolean(false));
	ok = ok && CheckGlobalsSwitchRun(output, 6, "A", "third run, after switching back to namespace A");

	// Neither namespace should have been disturbed by running against the other.
	ok = ok && Assert(gB.ValueAtSlot(gB.Find(Value::make_string("alpha"))) == Value::make_string("B-alpha"),
		"namespace B unchanged after running in A again");
	ok = ok && Assert(interp.GetGlobalValue("alpha") == Value::make_string("A-alpha"),
		"namespace A unchanged after running in B");

	// Point the VM back at something the interpreter owns before dropping our
	// root on B, so nothing is left holding a released namespace.
	gB.Release();

	if (!ok) IOHelper::Print("TestGlobalsSwitch FAILED");
	return ok;
}
Boolean UnitTests::CheckGlobalsSwitchRun(List<String> output,Int32 first,String tag,String what) {
	if (output.Count() < first + 3) {
		return Assert(Boolean(false), StringUtils::Format("{0}: expected 3 more lines, have {1} in total",
			what, output.Count()));
	}
	Boolean ok = Boolean(true);
	ok = ok && Assert(output[first] == tag + "-alpha",
		StringUtils::Format("{0}: expected '{1}-alpha', got '{2}'", what, tag, output[first]));
	ok = ok && Assert(output[first + 1] == tag + "-beta",
		StringUtils::Format("{0}: expected '{1}-beta', got '{2}'", what, tag, output[first + 1]));
	// Read from inside a function: the stage-5 path, with its own FuncDef cache.
	ok = ok && Assert(output[first + 2] == tag + "-gamma",
		StringUtils::Format("{0}: expected '{1}-gamma' (read inside a function), got '{2}'",
			what, tag, output[first + 2]));
	return ok;
}
Int32 UnitTests::_handleFinalizerCallCount = 0;
void UnitTests::TestHandleFinalizer(object userData) {
	_handleFinalizerCallCount++;
}
Boolean UnitTests::TestGCHandle() {
	Boolean ok = Boolean(true);
	_handleFinalizerCallCount = 0;

	// Allocate a handle and verify the predicate.
	Value h = GCManager::NewHandle(nullptr, TestHandleFinalizer);
	ok = ok && Assert(h.IsHandle(), "NewHandle should produce a handle value");
	ok = ok && Assert(!h.IsMap(), "handle should not test as map");
	ok = ok && Assert(!h.IsNull(), "handle should not test as null");

	// Keep the handle alive across a GC cycle via a root; callback must not fire yet.
	GCManager::AddRoot(h);
	GCManager::CollectGarbage();
	ok = ok && Assert(_handleFinalizerCallCount == 0,
		"callback should not fire while handle is still reachable");

	// Remove the root — handle is now unreachable.  Next GC must sweep it.
	GCManager::RemoveRoot(h);
	GCManager::CollectGarbage();
	ok = ok && Assert(_handleFinalizerCallCount == 1,
		"callback should fire exactly once when handle is collected");

	if (!ok) IOHelper::Print("TestGCHandle FAILED");
	return ok;
}
Boolean UnitTests::TestGCSlotTrim() {
	Boolean ok = Boolean(true);
	GCManager::CollectGarbage();
	Int32 baseSlots = GCManager::Lists.SlotCount();

	// Enough garbage to fill any free slots and grow the table...
	for (Int32 i = 0; i < baseSlots + 5000; i++) GCManager::NewList(4);
	ok = ok && Assert(GCManager::Lists.SlotCount() > baseSlots,
		"garbage lists should grow the slot table");

	// ...and collecting it gives the tail back.
	GCManager::CollectGarbage();
	ok = ok && Assert(GCManager::Lists.SlotCount() <= baseSlots,
		"Sweep should trim free slots off the end of the table");

	// Free slots are reused lowest first.
	List<Value> kept =  List<Value>::New();
	for (Int32 i = 0; i < 10; i++) {
		Value v = GCManager::NewList(4);
		GCManager::AddRoot(v);
		kept.Add(v);
	}
	Int32 idx2 = kept[2].ItemIndex();
	Int32 idx5 = kept[5].ItemIndex();
	GCManager::RemoveRoot(kept[2]);
	GCManager::RemoveRoot(kept[5]);
	GCManager::CollectGarbage();
	Value r1 = GCManager::NewList(4);
	Value r2 = GCManager::NewList(4);
	ok = ok && Assert(r1.ItemIndex() <= idx2 && r2.ItemIndex() <= idx5
		&& r1.ItemIndex() < r2.ItemIndex(), "free slots should be reused lowest first");

	for (Int32 i = 0; i < 10; i++) {
		if (i != 2 && i != 5) GCManager::RemoveRoot(kept[i]);
	}
	GCManager::CollectGarbage();

	if (!ok) IOHelper::Print("TestGCSlotTrim FAILED");
	return ok;
}
Boolean UnitTests::TestGCAllocTrigger() {
	Boolean ok = Boolean(true);
	Int32 savedFloor = GCManager::GCMinAllocsBeforeCollect;
	Double savedFactor = GCManager::GCAllocGrowthFactor;
	GCManager::GCMinAllocsBeforeCollect = 1000;
	GCManager::GCAllocGrowthFactor = 0.0;

	// Also restarts the tick clock, so only the allocation trigger can fire
	// below (an encouraged call does not advance the ticks).
	GCManager::CollectGarbage();
	Int32 before = GCManager::Lists.LiveCount();

	for (Int32 i = 0; i < 999; i++) GCManager::NewList(4);
	GCManager::MaybeCollect(Boolean(true));
	ok = ok && Assert(GCManager::Lists.LiveCount() == before + 999,
		"MaybeCollect should not collect below the allocation allowance");

	GCManager::NewList(4);
	GCManager::MaybeCollect(Boolean(true));
	ok = ok && Assert(GCManager::Lists.LiveCount() == before,
		"MaybeCollect should collect once allocations reach the allowance");

	GCManager::GCMinAllocsBeforeCollect = savedFloor;
	GCManager::GCAllocGrowthFactor = savedFactor;

	if (!ok) IOHelper::Print("TestGCAllocTrigger FAILED");
	return ok;
}
Boolean UnitTests::TestGCInternTrigger() {
	Boolean ok = Boolean(true);
	Int32 savedMin = GCManager::GCInternMinForFullCollect;
	Double savedGrowth = GCManager::GCInternGrowthForFullCollect;
	GCManager::GCInternGrowthForFullCollect = 2.0;

	// Keep 300 interned strings alive, so the baseline after a full
	// collection is at least that.  (The full collection also restarts the
	// tick clock, so only the intern trigger can fire below.)
	Value keep = GCManager::NewList(300);
	GCManager::AddRoot(keep);
	for (Int32 i = 0; i < 300; i++) keep.Push(GCManager::InternString(StringUtils::Format("keep{0}", i)));
	GCManager::FullCollectGarbage();
	Int32 baseline = GCManager::InternedStrings.LiveCount();
	ok = Assert(baseline >= 300, "kept interned strings should survive a full collection") && ok;
	Int32 serial = 0;

	// Past the minimum but not yet double the baseline: no full collection.
	GCManager::GCInternMinForFullCollect = 10;
	for (Int32 i = 0; i < baseline - 1; i++) GCManager::InternString(StringUtils::Format("tmp{0}", serial++));
	GCManager::MaybeCollect(Boolean(true));
	ok = Assert(GCManager::InternedStrings.LiveCount() == baseline * 2 - 1,
		"MaybeCollect should not do a full collection before the interned set doubles") && ok;

	// Double the baseline, but below the minimum: still none.
	GCManager::GCInternMinForFullCollect = baseline * 2 + 100;
	GCManager::InternString(StringUtils::Format("tmp{0}", serial++));
	GCManager::MaybeCollect(Boolean(true));
	ok = Assert(GCManager::InternedStrings.LiveCount() == baseline * 2,
		"MaybeCollect should not do a full collection below the minimum") && ok;

	// Both: a full collection frees the unused ones.
	for (Int32 i = 0; i < 100; i++) GCManager::InternString(StringUtils::Format("tmp{0}", serial++));
	GCManager::MaybeCollect(Boolean(true));
	ok = Assert(GCManager::InternedStrings.LiveCount() == baseline,
		StringUtils::Format("MaybeCollect should free unused interned strings ({0} left, expected {1})",
			GCManager::InternedStrings.LiveCount(), baseline)) && ok;

	GCManager::RemoveRoot(keep);
	GCManager::GCInternMinForFullCollect = savedMin;
	GCManager::GCInternGrowthForFullCollect = savedGrowth;
	GCManager::FullCollectGarbage();

	if (!ok) IOHelper::Print("TestGCInternTrigger FAILED");
	return ok;
}
Boolean UnitTests::CheckMayReadVar(Parser parser,String input,String varName,Boolean expected) {
	ASTNode ast = parser.Parse(input);
	if (parser.HadError()) {
		IOHelper::Print(Interp("Parse error for input: {}", input));
		return Boolean(false);
	}
	AssignmentNode assign = As<AssignmentNode, AssignmentNodeStorage>(ast.Simplify());
	if (IsNull(assign)) {
		IOHelper::Print(Interp("MayReadVar test input is not an assignment: {}", input));
		return Boolean(false);
	}
	Boolean result = assign.Value().MayReadVar(varName);
	if (result != expected) {
		IOHelper::Print(Interp("MayReadVar('{}') on RHS of `{}`: expected {}, got {}", varName, input, expected, result));
		return Boolean(false);
	}
	return Boolean(true);
}
Boolean UnitTests::TestMayReadVar() {
	Parser parser =  Parser::New();
	Boolean ok = Boolean(true);

	// Structural recursion should find the name wherever it appears.
	ok = ok && CheckMayReadVar(parser, "x = x", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = @x", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = [x]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = [[1, x]]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = {x: 1}", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = {1: x}", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = 1 + x * 2", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = -x", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = f(x)", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = x(1)", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = x.foo", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = x[1]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = a[1:x]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = 0 <= x <= 9", "x", Boolean(true));

	// ...and answer false when it genuinely does not appear.
	ok = ok && CheckMayReadVar(parser, "x = 42", "x", Boolean(false));
	ok = ok && CheckMayReadVar(parser, "x = \"s\"", "x", Boolean(false));
	ok = ok && CheckMayReadVar(parser, "x = []", "x", Boolean(false));
	ok = ok && CheckMayReadVar(parser, "x = [y, z]", "x", Boolean(false));
	ok = ok && CheckMayReadVar(parser, "x = f(y)", "x", Boolean(false));
	// A member name is not a variable read: y.x reads y, not x.
	ok = ok && CheckMayReadVar(parser, "x = y.x", "x", Boolean(false));

	// ScopeNode resolves by name at runtime, reaching registers the AST never
	// names, so it must answer true for any variable.  This is what keeps
	// "x = [globals.x]" from building a list containing itself.
	ok = ok && CheckMayReadVar(parser, "x = [globals.x]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = [locals.x]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = globals[\"x\"]", "x", Boolean(true));
	ok = ok && CheckMayReadVar(parser, "x = [outer.somethingElse]", "x", Boolean(true));

	if (!ok) IOHelper::Print("TestMayReadVar FAILED");
	return ok;
}
Boolean UnitTests::TestIntrinsicDefaults() {
	List<String> before = CollectIntrinsicStringDefaults();
	GCManager::FullCollectGarbage();
	List<String> after = CollectIntrinsicStringDefaults();

	Boolean ok = Assert(before.Count() > 0, "expected some string-valued defaults")
		&& AssertEqual(after.Count(), before.Count());
	if (!ok) return Boolean(false);
	for (Int32 i = 0; i < before.Count(); i++) {
		if (!AssertEqual(after[i], before[i])) return Boolean(false);
	}

	// The short-name registry holds Values the same way (cs/Intrinsic.cs).
	Value listType = CoreIntrinsics::ListType();
	GCManager::FullCollectGarbage();
	return AssertEqual(Intrinsic::GetShortName(listType), "list");
}
Boolean UnitTests::TestIntrinsicNotes() {
	Int32 count = Intrinsic::Count();
	for (Int32 i = 0; i < count; i++) {
		Intrinsic intr = Intrinsic::GetByIndex(i);
		if (!intr.IsCore()) continue;
		if (!Assert(intr.GetNote() != "", StringUtils::Format("core intrinsic #{0} ({1}) has no note", i, intr.Name()))) return Boolean(false);
		FuncDef def = intr.BuildFuncDef();
		if (!AssertEqual(def.Note(), intr.GetNote())) return Boolean(false);
	}

	Intrinsic f = Intrinsic::CreateUnregistered("_noteTest");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		return IntrinsicResult::Null;
	});
	f.SetNote("before");
	Value funcRef = f.GetFunc();
	if (!AssertEqual(funcRef.FunctionDef().Note(), "before")) return Boolean(false);
	Value funcRef2 = f.WithNote("after");
	if (!AssertEqual(funcRef2.FunctionDef().Note(), "after")) return Boolean(false);
	return AssertEqual(funcRef.FunctionDef().Note(), "after");
}
List<String> UnitTests::CollectIntrinsicStringDefaults() {
	List<String> result =  List<String>::New();
	Int32 count = Intrinsic::Count();
	for (Int32 i = 0; i < count; i++) {
		FuncDef def = Intrinsic::GetByIndex(i).BuildFuncDef();
		for (Int32 j = 0; j < def.ParamDefaults().Count(); j++) {
			Value d = def.ParamDefaults()[j];
			if (d.IsString()) result.Add(d.AsCString());
		}
	}
	return result;
}
Boolean UnitTests::TestGlobals() {
	Globals g = Globals::Create();
	Value map = g.AsMap();

	Value nameX = Value::make_string("x");
	Value nameY = Value::make_string("y");

	// ── Create ────────────────────────────────────────────────────────────
	Boolean createOk = Assert(map.IsMap(), "globals view should be a map")
		&& AssertEqual(g.Count(), 0)
		&& AssertEqual(g.SlotCount(), 0)
		&& AssertEqual(map.MapCount(), 0)
		&& Assert(g.Id() > 0, "Globals should have a positive Id");
	if (!createOk) return Boolean(false);

	// ── Resolve creates a slot but not a global ───────────────────────────
	// A resolved-but-unset name must NOT read as a global; that is what lets
	// compiled code resolve every name a function mentions up front.
	Int32 slotX = g.Resolve(nameX);
	Boolean resolveOk = AssertEqual(slotX, 0)
		&& AssertEqual(g.SlotCount(), 1)
		&& AssertEqual(g.Count(), 0)
		&& Assert(!g.SlotIsAssigned(slotX), "a resolved slot starts unassigned")
		&& Assert(!map.HasKey(nameX), "resolving must not create a global")
		&& Assert(g.ValueAtSlot(slotX).IsUnassigned(), "empty slot holds the sentinel")
		&& Assert(g.NameAtSlot(slotX) == nameX, "slot remembers its name")
		&& AssertEqual(g.Resolve(nameX), 0)
		&& Assert(g.Find(nameY) == -1, "Find must not create a slot");
	if (!resolveOk) return Boolean(false);

	// ── Assign, through both doors ────────────────────────────────────────
	// Writing a slot directly and writing through the map must be the same
	// operation -- that identity is the whole point of the design.
	g.SetSlot(slotX, Value(42.0));
	map.MapSet(nameY, Value::make_string("hello"));
	Int32 slotY = g.Find(nameY);
	Value readX;
	Boolean assignOk = AssertEqual(g.Count(), 2)
		&& AssertEqual(map.MapCount(), 2)
		&& AssertEqual(slotY, 1)
		&& AssertEqual(map.MapGet(nameX).DoubleValue(), 42.0)
		&& Assert(g.TryGet(nameY, &readX), "TryGet should find y")
		&& AssertEqual(readX.ToString(nullptr), "hello")
		&& AssertEqual(g.ValueAtSlot(slotY).ToString(nullptr), "hello");
	if (!assignOk) return Boolean(false);

	// ── null is a value; Unassigned is not ────────────────────────────────
	// Storing null must leave the global bound, and must not read back as
	// the sentinel.  Conflating these is the bug the sentinel exists to
	// prevent.
	map.MapSet(nameX, Value::Null);
	Value nullRead;
	Boolean nullOk = Assert(map.HasKey(nameX), "a global set to null is still bound")
		&& AssertEqual(g.Count(), 2)
		&& Assert(g.SlotIsAssigned(slotX), "null-valued slot is assigned")
		&& Assert(!g.ValueAtSlot(slotX).IsUnassigned(), "null is not Unassigned")
		&& Assert(g.TryGet(nameX, &nullRead), "TryGet finds a null-valued global")
		&& Assert(nullRead.IsNull(), "and reads back as null");
	if (!nullOk) return Boolean(false);

	// The sentinel must not equal anything user code can make, including
	// itself-by-content: it is a funcref compared by identity.
	Boolean sentinelOk = Assert(!Value::Null.IsUnassigned(), "null is not the sentinel")
		&& Assert(!Value::make_string("x").IsUnassigned(), "a string is not the sentinel")
		&& Assert(Value::Unassigned.IsUnassigned(), "the sentinel is itself")
		&& Assert(!Value::Unassigned.IsNull(), "the sentinel is not null");
	if (!sentinelOk) return Boolean(false);

	// ── Remove, and re-add into the SAME slot ─────────────────────────────
	// Slot stability is what lets compiled code cache a slot index forever.
	Boolean removeOk = Assert(map.MapRemove(nameX), "removing a bound global reports true")
		&& AssertEqual(g.Count(), 1)
		&& AssertEqual(g.SlotCount(), 2)
		&& Assert(!map.HasKey(nameX), "removed global is gone")
		&& Assert(g.ValueAtSlot(slotX).IsUnassigned(), "its slot is unassigned again")
		&& Assert(!g.Remove(nameX), "removing it twice reports false")
		&& Assert(g.Find(nameX) == slotX, "but the slot is still reserved for the name");
	if (!removeOk) return Boolean(false);

	map.MapSet(nameX, Value(7.0));
	Boolean readdOk = AssertEqual(g.Find(nameX), slotX)
		&& AssertEqual(g.SlotCount(), 2)
		&& AssertEqual(g.Count(), 2)
		&& AssertEqual(map.MapGet(nameX).DoubleValue(), 7.0);
	if (!readdOk) return Boolean(false);

	// ── Iteration skips unassigned slots ──────────────────────────────────
	map.MapSet(Value::make_string("z"), Value(3.0));
	map.MapRemove(nameY);            // leaves a hole in the middle
	Int32 seen = 0;
	Boolean sawX = Boolean(false);
	Boolean sawY = Boolean(false);
	Boolean sawZ = Boolean(false);
	MapIterator it = map.Iterator();
	Value iterKey, iterVal;
	while (map_iterator_next(&it, &iterKey, &iterVal)) {
		seen++;			
		if (iterKey == nameX) sawX = Boolean(true);
		if (iterKey == nameY) sawY = Boolean(true);
		if (iterKey == Value::make_string("z")) sawZ = Boolean(true);
		if (iterVal.IsUnassigned()) {
			Assert(Boolean(false), "iteration must never yield the sentinel");
			return Boolean(false);
		}
	}
	Boolean iterOk = AssertEqual(seen, 2)
		&& Assert(sawX, "iteration should see x")
		&& Assert(!sawY, "iteration should skip the removed y")
		&& Assert(sawZ, "iteration should see z");
	if (!iterOk) return Boolean(false);

	// ── Non-string keys work, as they do on any map ───────────────────────
	Value numKey = Value(42.0);
	map.MapSet(numKey, Value::make_string("answer"));
	Boolean numKeyOk = Assert(map.HasKey(numKey), "globals should accept a non-string key")
		&& AssertEqual(map.MapGet(numKey).ToString(nullptr), "answer");
	if (!numKeyOk) return Boolean(false);

	// ── A name built at run time must match the same name as a literal ────
	// The name->slot index is a hash, so this is the property it depends on:
	// `globals["dyn" + i]` has to find the same slot as a compiled reference
	// to `dyn0`.  It was broken in the C++ port for keys of 5 bytes or less
	// (equal strings hashed differently depending on representation); the
	// integration suite covers it more thoroughly under SECTION: STRING
	// REPRESENTATION AND MAP KEYS.
	Value builtName = Value::make_string("d").Add(Value::make_string("yn0"));
	map.MapSet(Value::make_string("dyn0"), Value(11.0));
	Boolean keyReprOk = Assert(map.HasKey(builtName),
		"a computed key must find the same global as the literal key");
	if (!keyReprOk) return Boolean(false);

	// ── Clear keeps the slots (and therefore cached slot indices) ─────────
	Int32 slotsBeforeClear = g.SlotCount();
	map.Clear();
	Boolean clearOk = AssertEqual(g.Count(), 0)
		&& AssertEqual(map.MapCount(), 0)
		&& AssertEqual(g.SlotCount(), slotsBeforeClear)
		&& AssertEqual(g.Find(nameX), slotX)
		&& Assert(!map.HasKey(nameX), "cleared global is unbound")
		;
	if (!clearOk) return Boolean(false);

	// ── Survives collection ───────────────────────────────────────────────
	// The map is rooted by Globals.Create; the names and values hanging off
	// the slot table are reachable only through GCMap.MarkChildren -> here.
	// This uses a FULL collection on purpose: global names are short strings
	// and therefore interned, and only a full pass sweeps the interned set.
	Value survivor = Value::make_string("a string long enough to be heap-allocated, not tiny");
	map.MapSet(nameX, survivor);
	GCManager::FullCollectGarbage();
	Boolean gcOk = Assert(map.HasKey(nameX), "global should survive collection")
		&& AssertEqual(map.MapGet(nameX).ToString(nullptr),
			"a string long enough to be heap-allocated, not tiny")
		&& AssertEqual(g.Count(), 1);
	if (!gcOk) return Boolean(false);

	// ── Distinct namespaces are independent, with distinct Ids ────────────
	Globals g2 = Globals::Create();
	g2.AsMap().MapSet(nameX, Value(99.0));
	Boolean twoOk = Assert(g2.Id() != g.Id(), "each Globals gets its own Id")
		&& AssertEqual(g2.AsMap().MapGet(nameX).DoubleValue(), 99.0)
		&& AssertEqual(map.MapGet(nameX).ToString(nullptr),
			"a string long enough to be heap-allocated, not tiny");
	if (!twoOk) return Boolean(false);

	// ── Freeze ────────────────────────────────────────────────────────────
	// Done last, on its own table: Freeze is one-way, and the write that a
	// frozen map rejects reports through VM.ActiveVM(), which is null here.
	// Enforcement lives in Value.MapSet, above the backing, so there is
	// nothing globals-specific to exercise beyond the flag round-tripping.
	Globals g3 = Globals::Create();
	g3.AsMap().MapSet(nameX, Value(1.0));
	Boolean freezeOk = Assert(!g3.AsMap().IsFrozen(), "a new globals map is not frozen");
	g3.AsMap().Freeze();
	freezeOk = freezeOk && Assert(g3.AsMap().IsFrozen(), "globals map should report frozen");
	if (!freezeOk) return Boolean(false);

	g.Release();
	g2.Release();
	g3.Release();
	return Boolean(true);
}
Boolean UnitTests::TestRunFunction() {
	Boolean ok = Boolean(true);

	Interpreter interp;
	interp =  Interpreter::New(
		"triple = function(x)\n\treturn x * 3\nend function\nscriptRef = @triple\nabsRef = @abs\nrndRef = @rnd\nroundRef = @round\n");
	interp.RunUntilDone(10, Boolean(false));

	List<Value> args =  List<Value>::New();

	// No arguments, intrinsic callee.
	Value r = interp.RunFunction(interp.GetGlobalValue("rndRef"), args);
	ok = ok && Assert(r.IsNumber() && r.DoubleValue() >= 0 && r.DoubleValue() < 1,
		StringUtils::Format("RunFunction(@rnd) should give a number in [0,1), got {0}",
			r.ToString(nullptr)));

	// One argument, intrinsic callee.
	args.Add(Value(-4));
	r = interp.RunFunction(interp.GetGlobalValue("absRef"), args);
	ok = ok && Assert(r == Value(4),
		StringUtils::Format("RunFunction(@abs, [-4]) should give 4, got {0}", r.ToString(nullptr)));

	// An argument the caller omits takes the intrinsic's declared default:
	// round(x) with no decimalPlaces rounds to a whole number.
	args.Clear();
	args.Add(Value(3.7));
	r = interp.RunFunction(interp.GetGlobalValue("roundRef"), args);
	ok = ok && Assert(r == Value(4),
		StringUtils::Format("RunFunction(@round, [3.7]) should give 4, got {0}", r.ToString(nullptr)));

	// Script functions still go the long way round, unchanged.
	args.Clear();
	args.Add(Value(5));
	r = interp.RunFunction(interp.GetGlobalValue("scriptRef"), args);
	ok = ok && Assert(r == Value(15),
		StringUtils::Format("RunFunction(@triple, [5]) should give 15, got {0}", r.ToString(nullptr)));

	// ...and an intrinsic call straight after one, since the short path skips
	// the save/restore of outer execution state that the long path does.
	args.Clear();
	args.Add(Value(-7));
	r = interp.RunFunction(interp.GetGlobalValue("absRef"), args);
	ok = ok && Assert(r == Value(7),
		StringUtils::Format("RunFunction(@abs, [-7]) after a script call should give 7, got {0}",
			r.ToString(nullptr)));

	if (!ok) IOHelper::Print("TestRunFunction FAILED");
	return ok;
}
Boolean UnitTests::CheckRunFunctionFails(String source,String funcName) {
	Interpreter interp =  Interpreter::New(source);
	interp.set_errorOutput([](String, Boolean) {});
	interp.RunUntilDone(10, Boolean(true));
	Boolean ok = Assert(interp.vm().IsRunning() && interp.vm().yielding(),
		"RunFunction wait test: fixture should be paused at its yield");
	Value r = interp.RunFunction(interp.GetGlobalValue(funcName),  List<Value>::New());
	String msg = interp.vm().Error().IsError() ? StringUtils::Format("{0}", interp.vm().Error().Message()) : "";
	ok = ok && Assert(r.IsNull(),
		StringUtils::Format("RunFunction(@{0}) should return null, got {1}", funcName, r.ToString(nullptr)));
	ok = ok && Assert(msg.IndexOf("synchronous callback") >= 0,
		StringUtils::Format("RunFunction(@{0}) should fail with a synchronous-callback error, got '{1}'",
			funcName, msg));
	ok = ok && Assert(!interp.vm().IsRunning(),
		StringUtils::Format("RunFunction(@{0}) error should stop the VM", funcName));
	if (funcName == "importer") {
		interp.RunFunction(interp.GetGlobalValue("restorePath"),  List<Value>::New());
	}
	return ok;
}
Boolean UnitTests::TestRunFunctionCantWait() {
	Boolean ok = Boolean(true);
	String source =  String::New("waiter = function\n\twait 0.01\n\treturn 1\nend function\n");
	source += "yielder = function\n\tyield\n\treturn 2\nend function\n";
	source += "importer = function\n\tenv.MS_IMPORT_PATH = \"tests/modules\"\n\timport \"waitInModule\"\n\treturn 3\nend function\n";
	source += "triple = function(x)\n\treturn x * 3\nend function\n";
	source += "restorePath = function\n\tenv.MS_IMPORT_PATH = savedPath\nend function\n";
	source += "yieldRef = @yield\n";
	source += "waitRef = @wait\n";
	source += "savedPath = env.MS_IMPORT_PATH\n";
	source += "yield\n";
	source += "finished = 1\n";

	ok = CheckRunFunctionFails(source, "waiter") && ok;
	ok = CheckRunFunctionFails(source, "yielder") && ok;
	ok = CheckRunFunctionFails(source, "importer") && ok;

	// The same, calling the intrinsics directly rather than from a script
	// function (RunFunction's short path for native callees).
	ok = CheckRunFunctionFails(source, "yieldRef") && ok;
	ok = CheckRunFunctionFails(source, "waitRef") && ok;

	// An ordinary callee works while the outer script is paused at a yield,
	// and leaves that yield in place for the host; the script then resumes.
	Interpreter interp =  Interpreter::New(source);
	interp.RunUntilDone(10, Boolean(true));
	List<Value> args =  List<Value>::New();
	args.Add(Value(5));
	Value r = interp.RunFunction(interp.GetGlobalValue("triple"), args);
	ok = Assert(r == Value(15),
		StringUtils::Format("RunFunction(@triple, [5]) while yielding should give 15, got {0}",
			r.ToString(nullptr))) && ok;
	ok = Assert(interp.vm().Error().IsNull(), "RunFunction while yielding should not error") && ok;
	ok = Assert(interp.vm().yielding(), "RunFunction should leave the outer yield flag set") && ok;
	interp.RunUntilDone(10, Boolean(false));
	ok = Assert(interp.GetGlobalValue("finished") == Value(1),
		"script should run to completion after RunFunction") && ok;

	if (!ok) IOHelper::Print("TestRunFunctionCantWait FAILED");
	return ok;
}
Boolean UnitTests::TestRunFunctionAfterMain() {
	Boolean ok = Boolean(true);
	String source = "setLocal = function\n\tlocals.q = 7\n\treturn locals\nend function\n";
	source += "makeGetter = function\n\ty = 10\n\tgetY = function\n\t\treturn y\n\tend function\n\treturn @getY\nend function\n";
	Interpreter interp =  Interpreter::New(source);
	interp.RunUntilDone(10, Boolean(false));
	ok = Assert(!interp.vm().IsRunning(), "fixture should have run to completion") && ok;

	List<Value> args =  List<Value>::New();
	Value r = interp.RunFunction(interp.GetGlobalValue("setLocal"), args);
	String s = r.ToString(nullptr);
	ok = Assert(s == "{\"q\": 7}",
		StringUtils::Format("RunFunction(@setLocal) after @main should give its locals (q: 7), got {0}", s)) && ok;
	ok = Assert(interp.GetGlobalValue("q").IsNull(),
		"RunFunction(@setLocal) after @main should not set global q") && ok;

	// A closure made inside the callee captures the callee's locals, not globals.
	Value getter = interp.RunFunction(interp.GetGlobalValue("makeGetter"), args);
	ok = Assert(interp.GetGlobalValue("y").IsNull(),
		"RunFunction(@makeGetter) after @main should not set global y") && ok;
	r = interp.RunFunction(getter, args);
	ok = Assert(r == Value(10),
		StringUtils::Format("closure from makeGetter should give 10, got {0}", r.ToString(nullptr))) && ok;

	ok = Assert(interp.vm().Error().IsNull(), "RunFunction after @main should not error") && ok;
	ok = Assert(!interp.vm().IsRunning(), "RunFunction after @main should leave the VM stopped") && ok;

	if (!ok) IOHelper::Print("TestRunFunctionAfterMain FAILED");
	return ok;
}
Boolean UnitTests::_pushCallIntrinsicsMade = Boolean(false);
void UnitTests::MakePushCallTestIntrinsics() {
	if (_pushCallIntrinsicsMade) return;
	_pushCallIntrinsicsMade = Boolean(true);
	Intrinsic f;

	// __testApply(func, items): a list of func(item) for each item, calling
	// func via PushCall once per element.  The partial result is the list
	// of results so far, whose length is also the index of the next item.
	f = Intrinsic::Create("__testApply");
	f.AddParam("func");
	f.AddParam("items");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		Value items = ctx.GetArg(1);
		Value results;
		if (partialResult.done) {
			results = Value::make_list(4);
		} else {
			results = partialResult.result;
			results.Push(ctx.vm.ManualCallResult);
		}
		Int32 i = results.ListCount();
		if (i >= items.ListCount()) return IntrinsicResult(results);
		List<Value> args =  List<Value>::New();
		args.Add(items.ListGet(i));
		if (!ctx.vm.PushCall(ctx.GetArg(0), args)) return IntrinsicResult::Null;
		return IntrinsicResult(results, Boolean(false));
	});

	// __testMethod(obj, name, arg): obj.name(arg) (or obj.name, if arg is
	// null), via PushMethodCall.
	f = Intrinsic::Create("__testMethod");
	f.AddParam("obj");
	f.AddParam("name");
	f.AddParam("arg");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (!partialResult.done) return IntrinsicResult(ctx.vm.ManualCallResult);
		List<Value> args =  List<Value>::New();
		if (!ctx.GetArg(2).IsNull()) args.Add(ctx.GetArg(2));
		if (!ctx.vm.PushMethodCall(ctx.GetArg(0), ctx.GetArg(1).ToString(nullptr), args)) {
			return IntrinsicResult::Null;
		}
		return IntrinsicResult(Value::Null, Boolean(false));
	});

	// __testCallSelf(func, obj, arg): func(arg) as a method on obj, via
	// PushCall with self (and the default super).
	f = Intrinsic::Create("__testCallSelf");
	f.AddParam("func");
	f.AddParam("obj");
	f.AddParam("arg");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (!partialResult.done) return IntrinsicResult(ctx.vm.ManualCallResult);
		List<Value> args =  List<Value>::New();
		args.Add(ctx.GetArg(2));
		if (!ctx.vm.PushCall(ctx.GetArg(0), args, ctx.GetArg(1))) return IntrinsicResult::Null;
		return IntrinsicResult(Value::Null, Boolean(false));
	});

	// __testSelfCall(self): self.go, via PushMethodCall.  Taking only self,
	// it can be invoked without parentheses (o.run), which exercises the
	// VM's auto-invoke path rather than CALL.
	f = Intrinsic::Create("__testSelfCall");
	f.AddParam("self");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (!partialResult.done) return IntrinsicResult(ctx.vm.ManualCallResult);
		if (!ctx.vm.PushMethodCall(ctx.GetArg(0), "go",  List<Value>::New())) return IntrinsicResult::Null;
		return IntrinsicResult(Value::Null, Boolean(false));
	});

	// __testDouble(func): misuse -- pushes two calls in one invocation.
	f = Intrinsic::Create("__testDouble");
	f.AddParam("func");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		if (!partialResult.done) return IntrinsicResult(ctx.vm.ManualCallResult);
		ctx.vm.PushCall(ctx.GetArg(0),  List<Value>::New());
		if (!ctx.vm.PushCall(ctx.GetArg(0),  List<Value>::New())) return IntrinsicResult::Null;
		return IntrinsicResult(Value::Null, Boolean(false));
	});
}
Boolean UnitTests::CheckGlobal(Interpreter interp,String name,String expected) {
	String actual = StringUtils::Format("{0}", interp.GetGlobalValue(name));
	return Assert(actual == expected,
		StringUtils::Format("PushCall test: {0} should be {1}, got {2}", name, expected, actual));
}
Boolean UnitTests::TestPushCall() {
	MakePushCallTestIntrinsics();
	Boolean ok = Boolean(true);
	String source =  String::New("k = 10\n");
	source += "f = function(x)\n\twait 0.001\n\tyield\n\treturn x * k\nend function\n";
	source += "r1 = __testApply(@f, [1, 2, 3])\n";
	// A closure keeps its outer variables, and does not see the calling
	// intrinsic's parameter names among them.
	source += "g = function\n\tm = 3\n";
	source += "\th = function(x)\n\t\treturn [x * m, outer.hasIndex(\"items\"), outer.hasIndex(\"func\")]\n\tend function\n";
	source += "\treturn __testApply(@h, [1, 2])\nend function\n";
	source += "r2 = g\n";
	// An intrinsic callee.
	source += "r3 = __testApply(@abs, [-1, 2, -3])\n";
	// Methods: self and super, found by PushMethodCall as a dot-call would.
	source += "Base = {}\nBase.describe = function(n)\n\treturn \"base \" + n\nend function\n";
	source += "Sub = new Base\nSub.describe = function(n)\n\treturn \"sub \" + super.describe(n) + \" \" + self.name\nend function\n";
	source += "obj = new Sub\nobj.name = \"o\"\n";
	source += "r4 = __testMethod(obj, \"describe\", 5)\n";
	source += "r5 = __testMethod([3, 1, 2], \"indexOf\", 1)\n";
	source += "r6 = __testMethod(obj, \"name\", null)\n";
	// PushCall with self and the default super: for a method on self
	// itself, self.__isa.
	source += "own = new Base\nown.describe = function(n)\n\treturn \"own \" + super.describe(n)\nend function\n";
	source += "r7 = __testCallSelf(@own.describe, own, 4)\n";
	// ...and for an inherited method, where the default super is found up
	// the chain: Sub.describe's super is Base, not obj.__isa (= Sub).
	source += "r10 = __testCallSelf(@Sub.describe, obj, 6)\n";
	// An intrinsic method invoked without parentheses.
	source += "o = {}\no.go = function\n\treturn 42\nend function\no.run = @__testSelfCall\n";
	source += "r8 = o.run\n";
	// A pushed callee that itself uses a pushing intrinsic.
	source += "nested = function(x)\n\treturn __testApply(@f, [x, x + 1])\nend function\n";
	source += "r9 = __testApply(@nested, [1, 3])\n";
	// For RunFunction (from the test, below).
	source += "viaRunFunctionNative = function\n\treturn __testApply(@abs, [-5])\nend function\n";
	source += "viaRunFunctionScript = function\n\treturn __testApply(@f, [1])\nend function\n";

	// Drive the script as a host does, returning to it on every yield, and
	// count those: the callee's yields and waits must reach the host.
	Interpreter interp =  Interpreter::New(source);
	Int32 yields = 0;
	Int32 guard = 0;
	interp.RunUntilDone(10, Boolean(true));
	while (interp.Running() && guard < 100000) {
		if (interp.vm().yielding()) yields++;
		interp.RunUntilDone(10, Boolean(true));
		guard++;
	}
	ok = Assert(!interp.Running(), "PushCall test script should finish") && ok;
	ok = Assert(interp.vm().Error().IsNull(), StringUtils::Format("PushCall test script should not error: {0}",
		interp.vm().Error().IsNull() ? "" : StringUtils::Format("{0}", interp.vm().Error().Message()))) && ok;
	ok = Assert(yields >= 7, StringUtils::Format(
		"PushCall callee's yields should reach the host (expected at least 7, got {0})", yields)) && ok;
	ok = CheckGlobal(interp, "r1", "[10, 20, 30]") && ok;
	ok = CheckGlobal(interp, "r2", "[[3, 0, 0], [6, 0, 0]]") && ok;
	ok = CheckGlobal(interp, "r3", "[1, 2, 3]") && ok;
	ok = CheckGlobal(interp, "r4", "sub base 5 o") && ok;
	ok = CheckGlobal(interp, "r5", "1") && ok;
	ok = CheckGlobal(interp, "r6", "o") && ok;
	ok = CheckGlobal(interp, "r7", "own base 4") && ok;
	ok = CheckGlobal(interp, "r8", "42") && ok;
	ok = CheckGlobal(interp, "r9", "[[10, 20], [30, 40]]") && ok;
	ok = CheckGlobal(interp, "r10", "sub base 6 o") && ok;

	// Inside RunFunction, an intrinsic callee completes on the spot, so
	// that works; a script callee would need to be resumed, so it fails
	// cleanly (issue #44).
	Value r = interp.RunFunction(interp.GetGlobalValue("viaRunFunctionNative"),  List<Value>::New());
	ok = Assert(StringUtils::Format("{0}", r) == "[5]",
		StringUtils::Format("PushCall of an intrinsic inside RunFunction should give [5], got {0}",
			r.ToString(nullptr))) && ok;
	interp.set_errorOutput([](String, Boolean) {});
	r = interp.RunFunction(interp.GetGlobalValue("viaRunFunctionScript"),  List<Value>::New());
	String msg = interp.vm().Error().IsError() ? StringUtils::Format("{0}", interp.vm().Error().Message()) : "";
	ok = Assert(r.IsNull() && msg.IndexOf("synchronous callback") >= 0,
		StringUtils::Format("PushCall of a script function inside RunFunction should fail cleanly, got '{0}'",
			msg)) && ok;

	// Pushing twice in one invocation is an error.
	interp =  Interpreter::New("f = function\n\treturn 1\nend function\nx = __testDouble(@f)\n");
	interp.set_errorOutput([](String, Boolean) {});
	interp.RunUntilDone(10, Boolean(false));
	msg = interp.vm().Error().IsError() ? StringUtils::Format("{0}", interp.vm().Error().Message()) : "";
	ok = Assert(msg.IndexOf("only one call") >= 0,
		StringUtils::Format("pushing two calls should fail with 'only one call', got '{0}'", msg)) && ok;

	if (!ok) IOHelper::Print("TestPushCall FAILED");
	return ok;
}
Boolean UnitTests::_getVarIntrinsicMade = Boolean(false);
Boolean UnitTests::TestGetVar() {
	if (!_getVarIntrinsicMade) {
		_getVarIntrinsicMade = Boolean(true);
		// __testGetVar(a, b, c=7, twoPhase=1): [c, a, b, nope], all read by
		// name.  If twoPhase is true, first returns a not-done result, and
		// reads the arguments only when re-invoked.
		Intrinsic f = Intrinsic::Create("__testGetVar");
		f.AddParam("a");
		f.AddParam("b");
		f.AddParam("c", Value(7));
		f.AddParam("twoPhase", Value::one);
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
			if (partialResult.done && ctx.GetVar("twoPhase").BoolValue()) {
				return IntrinsicResult(Value::one, Boolean(false));
			}
			Value result = Value::make_list(4);
			result.Push(ctx.GetVar("c"));
			result.Push(ctx.GetVar("a"));
			result.Push(ctx.GetVar("b"));
			result.Push(ctx.GetVar("nope"));
			return IntrinsicResult(result);
	});
	}
	Boolean ok = Boolean(true);
	String source =  String::New("r1 = __testGetVar(1, 2, 3, 0)\n");
	source += "r2 = __testGetVar(\"x\", \"y\")\n";
	source += "f = function(a)\n\tb = 100\n\treturn __testGetVar(b, a)\nend function\n";
	source += "r3 = f(5)\n";
	source += "g = @__testGetVar\n";
	Interpreter interp =  Interpreter::New(source);
	interp.RunUntilDone(10, Boolean(false));
	ok = Assert(interp.vm().Error().IsNull(), StringUtils::Format("GetVar test script should not error: {0}",
		interp.vm().Error().IsNull() ? "" : StringUtils::Format("{0}", interp.vm().Error().Message()))) && ok;
	ok = CheckGlobalNamed(interp, "GetVar", "r1", "[3, 1, 2, null]") && ok;
	ok = CheckGlobalNamed(interp, "GetVar", "r2", "[7, \"x\", \"y\", null]") && ok;
	ok = CheckGlobalNamed(interp, "GetVar", "r3", "[7, 100, 5, null]") && ok;

	List<Value> args =  List<Value>::New();
	args.Add(Value(10));
	args.Add(Value(20));
	args.Add(Value(30));
	args.Add(Value::zero);
	Value r = interp.RunFunction(interp.GetGlobalValue("g"), args);
	ok = Assert(StringUtils::Format("{0}", r) == "[30, 10, 20, null]",
		StringUtils::Format("GetVar via RunFunction should give [30, 10, 20, null], got {0}",
			StringUtils::Format("{0}", r))) && ok;

	if (!ok) IOHelper::Print("TestGetVar FAILED");
	return ok;
}
Boolean UnitTests::CheckGlobalNamed(Interpreter interp,String testName,String name,String expected) {
	String actual = StringUtils::Format("{0}", interp.GetGlobalValue(name));
	return Assert(actual == expected,
		StringUtils::Format("{0} test: {1} should be {2}, got {3}", testName, name, expected, actual));
}
Boolean UnitTests::TestSpilledLocals() {
	Boolean ok = Boolean(true);
	Int32 count = 300;

	List<String> lines =  List<String>::New(count + 1);
	lines.Add("f = function()\n");
	for (Int32 i = 1; i <= count; i++) {
		lines.Add(StringUtils::Format("\tv{0} = {1}\n", i, i));
	}
	String source = String::Join("", lines);
	// A spilled variable read and written, a spilled loop variable, and a
	// closure that captures a spilled variable.
	source += "\tv1 = v1 + 40\n";
	source += "\ttotal = 0\n\tfor item in [10, 20]\n\t\ttotal = total + item\n\tend for\n";
	source += "\tinner = function\n\t\treturn v250\n\tend function\n";
	source += StringUtils::Format("\treturn [v1, v{0}, total, inner, locals.len]\n", count);
	source += "end function\nresult = f\n";

	Interpreter interp;
	interp =  Interpreter::New(source);
	interp.RunUntilDone(30, Boolean(false));

	Value result = interp.GetGlobalValue("result");
	ok = ok && Assert(result.IsList() && result.ListCount() == 5,
		"spilled-locals test should return a list of 5");
	if (!ok) {
		IOHelper::Print("TestSpilledLocals FAILED");
		return Boolean(false);
	}
	ok = ok && Assert(result.ListGet(0) == Value(41), "v1 (spilled, updated) should be 41");
	ok = ok && Assert(result.ListGet(1) == Value(count), "the last variable should be its own number");
	ok = ok && Assert(result.ListGet(2) == Value(30), "spilled loop variable should sum to 30");
	ok = ok && Assert(result.ListGet(3) == Value(250), "closure over a spilled variable should see 250");
	ok = ok && Assert(result.ListGet(4).IntValue() >= count,
		"`locals` should hold every variable, spilled or not");

	if (!ok) IOHelper::Print("TestSpilledLocals FAILED");
	return ok;
}
Boolean UnitTests::_stackGrowthIntrinsicsMade = Boolean(false);
void UnitTests::MakeStackGrowthTestIntrinsics() {
	if (_stackGrowthIntrinsicsMade) return;
	_stackGrowthIntrinsicsMade = Boolean(true);
	// __testRunSync(func, arg): func(arg), via RunFunction.
	Intrinsic f = Intrinsic::Create("__testRunSync");
	f.AddParam("func");
	f.AddParam("arg");
	f.set_Code([](Context ctx, IntrinsicResult partialResult) -> IntrinsicResult {
		List<Value> args =  List<Value>::New();
		args.Add(ctx.GetArg(1));
		return IntrinsicResult(ctx.vm.RunFunction(ctx.GetArg(0), args));
	});
}
Boolean UnitTests::TestStackGrowth() {
	MakeStackGrowthTestIntrinsics();
	Boolean ok = Boolean(true);
	String source =  String::New("deep = function(n)\n");
	source += "\tif n == 0 then return 0\n";
	source += "\treturn 1 + deep(n-1)\n";
	source += "end function\n";
	// The first (and so stack-growing) deep recursion happens inside
	// RunFunction; afterward, the caller uses its registers again.
	source += "caller = function\n";
	source += "\ta = 7\n\tb = 8\n";
	source += "\tr = __testRunSync(@deep, 5000)\n";
	source += "\ta = a + 1\n";
	source += "\treturn [a, b, r, a + b + r]\n";
	source += "end function\n";
	source += "result1 = caller\n";
	// Then ordinary deep recursion, past the old 256-frame limit.
	source += "result2 = deep(20000)\n";

	Interpreter interp =  Interpreter::New(source);
	interp.RunUntilDone(60, Boolean(false));
	ok = Assert(interp.vm().Error().IsNull(), StringUtils::Format("stack growth test should not error: {0}",
		interp.vm().Error().IsNull() ? "" : StringUtils::Format("{0}", interp.vm().Error().Message()))) && ok;
	String r1 = StringUtils::Format("{0}", interp.GetGlobalValue("result1"));
	ok = Assert(r1 == "[8, 8, 5000, 5016]",
		StringUtils::Format("after RunFunction grew the stack, caller should give [8, 8, 5000, 5016], got {0}", r1)) && ok;
	String r2 = StringUtils::Format("{0}", interp.GetGlobalValue("result2"));
	ok = Assert(r2 == "20000", StringUtils::Format("deep(20000) should give 20000, got {0}", r2)) && ok;

	// The host-configurable limit.
	interp =  Interpreter::New("f = function(n)\n\tif n == 0 then return 0\n\treturn 1 + f(n-1)\nend function\nok = f(40)\nx = f(60)\n");
	interp.set_MaxCallDepth(50);
	interp.set_errorOutput([](String, Boolean) {});
	interp.RunUntilDone(60, Boolean(false));
	String msg = interp.Error().IsError() ? StringUtils::Format("{0}", interp.Error().Message()) : "";
	ok = Assert(msg.IndexOf("Call stack overflow") >= 0,
		StringUtils::Format("recursing past MaxCallDepth should give a call stack overflow, got '{0}'", msg)) && ok;
	String okVal = StringUtils::Format("{0}", interp.GetGlobalValue("ok"));
	ok = Assert(okVal == "40", StringUtils::Format("recursing within MaxCallDepth should work, got {0}", okVal)) && ok;

	if (!ok) IOHelper::Print("TestStackGrowth FAILED");
	return ok;
}
Boolean UnitTests::TestRunWithoutYield() {
	Boolean ok = Boolean(true);
	String source =  String::New("fib = function(n)\n");
	source += "\tif n < 2 then return n\n";
	source += "\treturn fib(n-1) + fib(n-2)\n";
	source += "end function\n";
	source += "m = {}\nlst = []\ntotal = 0\n";
	source += "for i in range(1, 20)\n";
	source += "\tm[i] = i * 2\n\tlst.push i\n\ttotal = total + m[i]\n";
	source += "end for\n";
	source += "Obj = {\"v\": 1}\no = new Obj\no.v = 5\nisObj = o isa Obj\n";
	source += "s = \"abc\" + str(total)\n";
	source += "while total > 100\n\ttotal = total - 7\nend while\n";
	source += "result = [fib(10), total, lst[-1], isObj, s.len, o.v]\n";

	Interpreter interp;
	interp =  Interpreter::New(source);
	interp.Compile();
	ok = ok && Assert(!IsNull(interp.vm()) && interp.vm().IsRunning(),
		"run-without-yield test program should compile and be ready to run");
	if (!ok) {
		IOHelper::Print("TestRunWithoutYield FAILED");
		return Boolean(false);
	}
	interp.vm().Run();
	ok = ok && Assert(!interp.vm().IsRunning(),
		"a single vm.Run() should run the program to completion; it returned early, so some opcode handler exited the dispatch loop (e.g. a plain `break` in a VM_CASE)");
	if (!ok) {
		IOHelper::Print("TestRunWithoutYield FAILED");
		return Boolean(false);
	}
	ok = ok && Assert(interp.vm().Error().IsNull(), "run-without-yield test program should not error");

	Value result = interp.GetGlobalValue("result");
	ok = ok && Assert(result.IsList() && result.ListCount() == 6,
		"run-without-yield test should produce a list of 6");
	if (!ok) {
		IOHelper::Print("TestRunWithoutYield FAILED");
		return Boolean(false);
	}
	ok = ok && Assert(result.ListGet(0) == Value(55), "fib(10) should be 55");
	ok = ok && Assert(result.ListGet(1) == Value(98), "total should end at 98");
	ok = ok && Assert(result.ListGet(2) == Value(20), "lst[-1] should be 20");
	ok = ok && Assert(result.ListGet(3) == Value(1), "o isa Obj should be true");
	ok = ok && Assert(result.ListGet(4) == Value(6), "s.len should be 6");
	ok = ok && Assert(result.ListGet(5) == Value(5), "o.v should be 5");

	if (!ok) IOHelper::Print("TestRunWithoutYield FAILED");
	return ok;
}
Boolean UnitTests::TestCyclesExecuted() {
	Boolean ok = Boolean(true);

	// Straight-line code runs each instruction of @main exactly once.
	Interpreter interp =  Interpreter::New("x = 1\ny = x + 2\nz = [x, y]\n");
	interp.Compile();
	Int32 codeLen = interp.vm().CurrentFunction().Code().Count();
	ok = Assert(interp.vm().CyclesExecuted() == 0, "CyclesExecuted should be 0 after Reset") && ok;
	interp.vm().Run();
	ok = Assert(!interp.vm().IsRunning(), "cycle test 1 should run to completion") && ok;
	ok = Assert(interp.vm().CyclesExecuted() == codeLen,
		StringUtils::Format("straight-line @main of {0} instructions should count {0}, got {1}",
			codeLen, interp.vm().CyclesExecuted())) && ok;

	// A program with calls, a loop and a yield: run it unsliced, then in small
	// slices, and the totals must agree.  Each slice counts at most its size,
	// and exactly its size unless it stopped early (a yield or the end).
	String source =  String::New("f = function(x)\n\treturn x * 2\nend function\n");
	source += "total = 0\nfor i in range(1, 50)\n\ttotal = total + f(i)\nend for\n";
	source += "yield\ntotal = total + 1\n";
	interp =  Interpreter::New(source);
	interp.Compile();
	while (interp.vm().IsRunning()) {
		interp.vm().set_yielding(Boolean(false));
		interp.vm().Run();
	}
	ok = Assert(interp.vm().Error().IsNull(), "cycle test 2 should not error") && ok;
	Int64 fullCount = interp.vm().CyclesExecuted();
	ok = Assert(fullCount > 200, StringUtils::Format("cycle test 2 should take over 200 instructions, got {0}", fullCount)) && ok;

	interp =  Interpreter::New(source);
	interp.Compile();
	Int32 shortSlices = 0;
	while (interp.vm().IsRunning()) {
		Int64 before = interp.vm().CyclesExecuted();
		interp.vm().Run(7);
		Int64 used = interp.vm().CyclesExecuted() - before;
		ok = Assert(used <= 7, StringUtils::Format("a 7-cycle slice counted {0}", used)) && ok;
		if (interp.vm().yielding() || !interp.vm().IsRunning()) {
			if (used < 7) shortSlices++;
			interp.vm().set_yielding(Boolean(false));
		} else {
			ok = Assert(used == 7, StringUtils::Format("an uninterrupted 7-cycle slice counted {0}", used)) && ok;
		}
	}
	ok = Assert(interp.vm().CyclesExecuted() == fullCount,
		StringUtils::Format("sliced total {0} should equal unsliced total {1}", interp.vm().CyclesExecuted(), fullCount)) && ok;
	ok = Assert(shortSlices >= 1, "the yield (or the end) should have cut at least one slice short") && ok;

	// RunFunction's instructions count too.
	Int64 beforeCall = interp.vm().CyclesExecuted();
	List<Value> args =  List<Value>::New();
	args.Add(Value(3));
	Value r = interp.RunFunction(interp.GetGlobalValue("f"), args);
	ok = Assert(r == Value(6), "RunFunction(f, [3]) should give 6") && ok;
	ok = Assert(interp.vm().CyclesExecuted() > beforeCall, "RunFunction should add to CyclesExecuted") && ok;

	// Reset (here via Restart, which reuses the VM) clears the count.
	interp.Restart();
	ok = Assert(interp.vm().CyclesExecuted() == 0, "CyclesExecuted should be 0 after Restart") && ok;

	if (!ok) IOHelper::Print("TestCyclesExecuted FAILED");
	return ok;
}
Boolean UnitTests::TestRunTimeLimit() {
	Boolean ok = Boolean(true);

	// Plain instructions, no cycle limit: stops at about the time limit.
	Interpreter interp =  Interpreter::New("x = 0\nwhile 1\n\tx = x + 1\nend while\n");
	interp.Compile();
	double t0 = interp.vm().ElapsedTime();
	interp.vm().Run(0, 0.02);
	double took = interp.vm().ElapsedTime() - t0;
	ok = Assert(interp.vm().IsRunning() && interp.vm().Error().IsNull(), "time-limited endless loop should still be running") && ok;
	ok = Assert(took >= 0.02 && took < 0.25,
		StringUtils::Format("plain loop with a 0.02 s limit took {0} s", took)) && ok;
	ok = Assert(interp.vm().CyclesExecuted() > 4096, "plain loop should run many chunks") && ok;

	// A cycle limit still applies under a time limit, exactly, across chunks.
	Int64 before = interp.vm().CyclesExecuted();
	interp.vm().Run(10000, 10);
	ok = Assert(interp.vm().CyclesExecuted() - before == 10000,
		StringUtils::Format("Run(10000, 10) should run exactly 10000 cycles, ran {0}", interp.vm().CyclesExecuted() - before)) && ok;

	// Expensive intrinsics: each iteration is a few instructions but a lot of
	// work.  Checking the clock only every TimeCheckInterval instructions would
	// take seconds here; the check after each intrinsic call stops it on time.
	interp =  Interpreter::New("l = range(1, 100000)\nwhile 1\n\tl.shuffle\n\tl.sort\nend while\n");
	interp.Compile();
	t0 = interp.vm().ElapsedTime();
	interp.vm().Run(0, 0.01);
	took = interp.vm().ElapsedTime() - t0;
	ok = Assert(interp.vm().IsRunning() && interp.vm().Error().IsNull(), "time-limited sort loop should still be running") && ok;
	ok = Assert(took < 0.25, StringUtils::Format("sort loop with a 0.01 s limit took {0} s", took)) && ok;

	// Many tiny time slices add up to the same instruction count as one run.
	String source =  String::New("total = 0\nfor i in range(1, 20000)\n\ttotal = total + i % 7\nend for\n");
	interp =  Interpreter::New(source);
	interp.Compile();
	interp.vm().Run();
	ok = Assert(!interp.vm().IsRunning(), "time test unsliced run should finish") && ok;
	Int64 fullCount = interp.vm().CyclesExecuted();
	interp =  Interpreter::New(source);
	interp.Compile();
	Int32 slices = 0;
	while (interp.vm().IsRunning() && slices < 1000000) {
		interp.vm().Run(0, 0.0001);
		slices++;
	}
	ok = Assert(interp.vm().Error().IsNull(), "time test sliced run should not error") && ok;
	ok = Assert(interp.vm().CyclesExecuted() == fullCount,
		StringUtils::Format("time-sliced total {0} should equal unsliced total {1}", interp.vm().CyclesExecuted(), fullCount)) && ok;

	if (!ok) IOHelper::Print("TestRunTimeLimit FAILED");
	return ok;
}
Interpreter UnitTests::RunMemoryTest(String source,Int64 limit) {
	Interpreter interp =  Interpreter::New(source);
	interp.set_errorOutput([](String, Boolean) {});
	interp.set_MemoryLimit(limit);
	interp.RunUntilDone(30, Boolean(false));
	return interp;
}
Boolean UnitTests::TestMemoryLimit() {
	Boolean ok = Boolean(true);
	Int64 limit = 2 * 1024 * 1024;

	// Measured use: two lists of 1000 strings of 300+ bytes each, but only one
	// is kept (in a global); the other is garbage once its function returns.
	String src =  String::New("make = function\n\tr = []\n\tfor i in range(1, 1000)\n");
	src += "\t\tr.push \"x\" * 300 + i\n\tend for\n\treturn r\nend function\n";
	src += "count = function\n\treturn make.len\nend function\n";
	src += "keep = make\nn = count\n";   // (count's frame, holding its list, is gone after)
	Interpreter interp = RunMemoryTest(src, 0);
	ok = Assert(interp.vm().Error().IsNull(), "memory test 1 should not error") && ok;
	GCManager::CollectGarbage();
	Int64 used = interp.vm().MemoryUsed();
	ok = Assert(used > 1000 * 300 && used < 1000 * 600,
		StringUtils::Format("one kept list of 1000 strings of ~300 bytes should measure 300-600 KB, got {0}", used)) && ok;
	interp.Stop();

	// A script that keeps everything it allocates stops when over its limit.
	interp = RunMemoryTest( String::New("a = []\nwhile true\n\ta.push \"y\" * 10000 + a.len\nend while\n"), limit);
	String msg = interp.vm().Error().IsError() ? StringUtils::Format("{0}", interp.vm().Error().Message()) : "";
	ok = Assert(msg.IndexOf("Out of memory") >= 0,
		StringUtils::Format("a script holding more than its limit should fail with out of memory, got '{0}'", msg)) && ok;
	ok = Assert(!interp.vm().IsRunning(), "out of memory should stop the VM") && ok;
	Value a = interp.GetGlobalValue("a");
	Int32 kept = a.IsList() ? a.ListCount() : 0;
	ok = Assert(kept * 10000 <= limit * 2,
		StringUtils::Format("the script should be stopped near its limit, but kept {0} 10 KB strings", kept)) && ok;
	interp.Stop();

	// Garbage alone does not: 20 MB allocated, but almost none of it kept.
	interp = RunMemoryTest( String::New("for i in range(1, 2000)\n\ts = \"z\" * 10000 + i\nend for\ndone = 1\n"), limit);
	ok = Assert(interp.vm().Error().IsNull(),
		StringUtils::Format("a script making only garbage should not run out of memory, got '{0}'",
			interp.vm().Error().IsError() ? StringUtils::Format("{0}", interp.vm().Error().Message()) : "")) && ok;
	ok = Assert(interp.GetGlobalValue("done") == Value(1), "the garbage-only script should finish") && ok;
	interp.Stop();

	// A handle's declared bytes count toward live memory.
	GCManager::CollectGarbage();
	Int64 before = GCManager::LiveBytes();
	Value h = GCManager::NewHandle(nullptr, TestHandleFinalizer, 5000000);
	GCManager::AddRoot(h);
	GCManager::CollectGarbage();
	ok = Assert(GCManager::LiveBytes() - before >= 5000000,
		StringUtils::Format("a 5 MB handle should add 5 MB to live bytes, added {0}", GCManager::LiveBytes() - before)) && ok;

	// Resizing it (SetHandleBytes) charges growth to the byte trigger, and
	// the next collection counts the new size, up or down.
	Int64 sinceBefore = GCManager::BytesSinceCollect();
	GCManager::SetHandleBytes(h, 8000000);
	ok = Assert(GCManager::BytesSinceCollect() - sinceBefore == 3000000,
		StringUtils::Format("growing a handle by 3 MB should note 3 MB allocated, noted {0}", GCManager::BytesSinceCollect() - sinceBefore)) && ok;
	GCManager::CollectGarbage();
	ok = Assert(GCManager::LiveBytes() - before >= 8000000,
		StringUtils::Format("an 8 MB handle should add 8 MB to live bytes, added {0}", GCManager::LiveBytes() - before)) && ok;
	sinceBefore = GCManager::BytesSinceCollect();
	GCManager::SetHandleBytes(h, 1000);
	ok = Assert(GCManager::BytesSinceCollect() == sinceBefore,
		"shrinking a handle should not change bytes allocated") && ok;
	GCManager::CollectGarbage();
	ok = Assert(GCManager::LiveBytes() - before < 100000,
		StringUtils::Format("a handle shrunk to 1 KB should add little to live bytes, added {0}", GCManager::LiveBytes() - before)) && ok;
	GCManager::RemoveRoot(h);
	GCManager::CollectGarbage();

	if (!ok) IOHelper::Print("TestMemoryLimit FAILED");
	return ok;
}
Boolean UnitTests::TestHostMapSetters() {
	Dictionary<Value, Value> plain =  Dictionary<Value, Value>::New();
	plain[Value::make_string("x")] = Value(1.0);
	Value plainMap = GCManager::NewMapFromDict(plain);

	Dictionary<Value, Value> withSetter =  Dictionary<Value, Value>::New();
	withSetter[Value::make_string("x")] = Value(1.0);
	withSetter[Value::make_string("x=")] = Value::Null;   // i.e. a read-only property
	Value setterMap = GCManager::NewMapFromDict(withSetter);

	// Too long for the tiny-string form, so this covers the heap-string
	// branch of Value.IsSetterKey as well as the bit-twiddling one.
	Dictionary<Value, Value> longName =  Dictionary<Value, Value>::New();
	longName[Value::make_string("backgroundColor=")] = Value::Null;
	Value longMap = GCManager::NewMapFromDict(longName);

	// A map that does not exist yet can have no descendants, so being born
	// with a setter must not retire every other map's cached answer.
	Int32 genBeforeBirth = GCManager::SetterGeneration;
	Dictionary<Value, Value> another =  Dictionary<Value, Value>::New();
	another[Value::make_string("y=")] = Value::Null;
	Value anotherMap = GCManager::NewMapFromDict(another);
	Int32 genAfterBirth = GCManager::SetterGeneration;

	// The other native path: a setter stored into a map that already exists,
	// which is how an intrinsic class map is built (cs/ShellIntrinsics.cs).
	// Here the bump IS required, since the map may already have descendants.
	Value liveMap = Value::make_map(4);
	liveMap.MapSet(Value::make_string("x"), Value(1.0));
	Boolean liveCleanFirst = GCManager::Maps.Get(liveMap.ItemIndex())._setterStatus != -1;
	Int32 genBeforeStore = GCManager::SetterGeneration;
	liveMap.MapSet(Value::make_string("x="), Value::Null);
	Int32 genAfterStore = GCManager::SetterGeneration;

	return Assert(liveCleanFirst,
			"an ordinary key stored natively should not stamp the map")
		&& Assert(GCManager::Maps.Get(liveMap.ItemIndex())._setterStatus == -1,
			"a setter key stored natively should stamp the map")
		&& Assert(GCManager::Maps.Get(plainMap.ItemIndex())._setterStatus == 0,
			"a host map with no setter key should not be stamped")
		&& Assert(GCManager::Maps.Get(setterMap.ItemIndex())._setterStatus == -1,
			"a host map holding \"x=\" should be stamped as holding a setter")
		&& Assert(GCManager::Maps.Get(longMap.ItemIndex())._setterStatus == -1,
			"a heap-string setter key should be stamped too")
		&& Assert(genAfterBirth == genBeforeBirth,
			"a map born with a setter should not bump the setter generation")
		&& Assert(genAfterStore != genBeforeStore,
			"a setter stored into a live map should bump the setter generation")
		&& Assert(GCManager::Maps.Get(anotherMap.ItemIndex())._setterStatus == -1,
			"...and should still be stamped itself");
}
Boolean UnitTests::TestIsaContains() {
	ErrorTypes::Init();
	Value err = ErrorTypes::RuntimeError("boom");
	Value other = ErrorTypes::CompilerError("nope");

	return Assert(err.IsaContains(err),
			"an error should be isa itself")
		&& Assert(ErrorTypes::runtime.IsaContains(ErrorTypes::runtime),
			"a prototype error should be isa itself")
		&& Assert(err.IsaContains(ErrorTypes::runtime),
			"a runtime error should be isa the runtime prototype")
		&& Assert(!err.IsaContains(ErrorTypes::compiler),
			"a runtime error should not be isa the compiler prototype")
		&& Assert(other.IsaContains(ErrorTypes::compiler),
			"a compiler error should be isa the compiler prototype")
		&& Assert(!err.IsaContains(other),
			"unrelated errors should not be isa one another")
		&& Assert(!Value::Null.IsaContains(Value::Null),
			"null is not isa anything, itself included");
}
Boolean UnitTests::RunAll() {
	return TestIntrinsicDefaults()   // first: wants to run before any VM builds the funcrefs
		&& TestStringUtils()
		&& TestDisassembler()
		&& TestAssembler()
		&& TestValueMap()
		&& TestHostMapSetters()
		&& TestIsaContains()
		&& TestGlobals()
		&& TestLexer()
		&& TestParser()
		&& TestMayReadVar()
		&& TestCodeGenerator()
		&& TestEmitPatternValidation()
		&& TestParserNeedMoreInput()
		&& TestREPL()
		&& TestResetPreservingGlobals()
		&& TestCompiledProgram()
		&& TestCompileJob()
		&& TestBytecodeFile()
		&& TestIntrinsicSet()
		&& TestIntrinsicNotes()
		&& TestTypeMapIsolation()
		&& TestPerProgram()
	&& TestHostGlobals()
	&& TestGlobalsSwitch()
		&& TestRunFunction()
		&& TestRunFunctionCantWait()
		&& TestRunFunctionAfterMain()
		&& TestPushCall()
		&& TestGetVar()
		&& TestSpilledLocals()
		&& TestStackGrowth()
		&& TestRunWithoutYield()
		&& TestCyclesExecuted()
		&& TestMemoryLimit()
		&& TestRunTimeLimit()
		&& TestGCHandle()
		&& TestGCSlotTrim()
		&& TestGCAllocTrigger()
		&& TestGCInternTrigger();
}

} // end of namespace MiniScript
