#pragma once

#include "ir.h"

#include <string>

namespace mc {

// 把 SSA 形式的 IR 翻译成 LLVM IR 文本（.ll）。
// 输入必须是 SSA（每个变量只定义一次），这样才能直接映射成 LLVM 的值。
std::string emitLLVM(const IRProgram &prog);

} // namespace mc