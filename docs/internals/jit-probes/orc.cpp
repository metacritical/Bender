// AI-authored bounded LLVM ORC feasibility probe, not a VM execution benchmark.
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/ExecutionEngine/Orc/ExecutionUtils.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/DynamicLibrary.h>
#include <chrono>
#include <cstdio>
using namespace llvm;
static double now() { return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
int main(int argc,char **argv) {
  double t=now(); InitializeNativeTarget(); InitializeNativeTargetAsmPrinter();
  sys::DynamicLibrary::LoadLibraryPermanently(argv[2]);
  auto jit=orc::LLJITBuilder().create(); if (!jit) { logAllUnhandledErrors(jit.takeError(),errs()); return 1; }
  auto gen=orc::DynamicLibrarySearchGenerator::GetForCurrentProcess((*jit)->getDataLayout().getGlobalPrefix());
  if (!gen) { logAllUnhandledErrors(gen.takeError(),errs()); return 2; }
  (*jit)->getMainJITDylib().addGenerator(std::move(*gen));
  printf("init_ms=%.3f\n",now()-t); t=now();
  auto ctx=std::make_unique<LLVMContext>(); SMDiagnostic diag;
  auto m=parseIRFile(argv[1],diag,*ctx); if (!m) { diag.print("orc-probe",errs()); return 3; }
  if (auto e=(*jit)->addIRModule(orc::ThreadSafeModule(std::move(m),std::move(ctx)))) { logAllUnhandledErrors(std::move(e),errs()); return 4; }
  auto sym=(*jit)->lookup("jit_probe_descriptor");
  if (!sym) { logAllUnhandledErrors(sym.takeError(),errs()); return 5; }
  printf("parse_add_materialize_ms=%.3f symbol_nonzero=%d\n",now()-t,sym->getValue()!=0);
  return 0;
}
