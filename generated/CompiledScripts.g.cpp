// AUTO-GENERATED FILE.  DO NOT MODIFY.
// Transpiled from: CompiledScripts.cs

#include "CompiledScripts.g.h"
#include "BytecodeFile.g.h"
#include "ErrorTypes.g.h"
#include "IOHelper.g.h"
#include "StringUtils.g.h"

namespace MiniScript {

String CompiledScripts::BytecodePath(String sourcePath) {
	if (sourcePath.EndsWith(".ms")) return sourcePath + "c";
	return sourcePath + ".msc";
}
String CompiledScripts::SourcePath(String bytecodePath) {
	if (bytecodePath.EndsWith(".msc")) {
		return bytecodePath.Substring(0, bytecodePath.Length() - 1);
	}
	return bytecodePath;
}
List<FuncDef> CompiledScripts::TryLoad(String bytecodePath,Boolean asImport,String fileName,Boolean hasSource,String source) {
	if (!IOHelper::FileExists(bytecodePath)) return nullptr;
	List<Byte> bytes = IOHelper::ReadBytes(bytecodePath);
	if (IsNull(bytes)) {
		Discard(bytecodePath, "could not be read");
		return nullptr;
	}
	String problem;
	List<FuncDef> functions = BytecodeFile::LoadFunctions(bytes, asImport, fileName, hasSource, source, &problem);
	if (IsNull(functions)) Discard(bytecodePath, problem);
	return functions;
}
void CompiledScripts::Discard(String bytecodePath,String problem) {
	String newPath = bytecodePath + "-obsolete";
	if (IOHelper::RenameFile(bytecodePath, newPath)) {
		IOHelper::PrintErr(StringUtils::Format("Warning: {0} {1}; renamed it to {2}",
			bytecodePath, problem, newPath));
	} else {
		IOHelper::PrintErr(StringUtils::Format("Warning: {0} {1}, and could not be renamed; ignoring it",
			bytecodePath, problem));
	}
}
Boolean CompiledScripts::CompileFile(String sourcePath) {
	if (sourcePath.EndsWith(".msc") || sourcePath.EndsWith(".msa")) {
		IOHelper::PrintErr(StringUtils::Format("{0}: not a MiniScript source file", sourcePath));
		return Boolean(false);
	}
	if (!IOHelper::FileExists(sourcePath)) {
		IOHelper::PrintErr(StringUtils::Format("{0}: file not found", sourcePath));
		return Boolean(false);
	}
	String source = String::Join("\n", IOHelper::ReadFile(sourcePath));
	Value error;
	List<Byte> bytes = BytecodeFile::Build(source, sourcePath, &error);
	if (IsNull(bytes)) {
		IOHelper::PrintErr(ErrorTypes::DescribeError(error));
		return Boolean(false);
	}
	String bytecodePath = BytecodePath(sourcePath);
	if (!IOHelper::WriteBytesAtomic(bytecodePath, bytes)) {
		IOHelper::PrintErr(StringUtils::Format("{0}: could not write file", bytecodePath));
		return Boolean(false);
	}
	return Boolean(true);
}

} // end of namespace MiniScript
