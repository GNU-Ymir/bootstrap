// What brokkr needs of LLVM that its C API does not expose, declared in src/brokkr/native.yr

#include "llvm-c/TargetMachine.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/TargetParser/Triple.h"

#include <optional>

// Have LLVM lower the exceptions of WebAssembly in their exnref form, its options being the ones of the process
static bool enableWasmExceptions() {
    const char *args[] = {"brokkr", "-wasm-enable-eh", "-wasm-use-legacy-eh=false"};
    return llvm::cl::ParseCommandLineOptions(3, args);
}

// Create a target machine registering the package constructors in .init_array, the .ctors of the C API being run by the
// GNU linkers only, and on WebAssembly lowering the exceptions
extern "C" LLVMTargetMachineRef brokkr_native_create_target_machine(LLVMTargetRef target, const char *name, uint32_t level,
                                                                    bool pic) {
    llvm::Triple triple(name);
    llvm::TargetOptions options;
    options.UseInitArray = true;
    const char *features = "";
    if (triple.isWasm()) {
        static const bool enabled = enableWasmExceptions();
        (void)enabled;
        options.ExceptionModel = llvm::ExceptionHandling::Wasm;
        features = "+exception-handling,+multivalue,+reference-types";
    }

    auto codeGen = llvm::CodeGenOpt::getLevel(static_cast<int>(level)).value_or(llvm::CodeGenOptLevel::Default);
    auto *machine = reinterpret_cast<const llvm::Target *>(target)->createTargetMachine(
        triple, "generic", features, options, pic ? llvm::Reloc::PIC_ : llvm::Reloc::Static, std::nullopt, codeGen);
    return reinterpret_cast<LLVMTargetMachineRef>(machine);
}
