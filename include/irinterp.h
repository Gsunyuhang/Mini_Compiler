#pragma once

#include "ir.h"
#include "value.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace mc {

// IR 解释器：直接执行三地址码，不生成机器码。
// 它的作用是给 AST 解释器当"对照组"——同一份程序，
// AST 解释一遍、IR 解释一遍，结果必须一样。
class IRInterp {
public:
  void run(IRProgram &prog);

private:
  Value callFunction(const IRFunction &f, std::vector<Value> args);

  std::unordered_map<std::string, const IRFunction *> funcs_;
};

} // namespace mc