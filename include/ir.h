#pragma once

#include "token.h"
#include "type.h"

#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace mc {

// 三地址码的指令集。每条指令最多一个运算符，结果放进一个"寄存器"。
// 这套指令集刻意做得很小——够表达我们的语言，又不会复杂到看不懂。
enum class IROp {
  Assign, // dst = a
  Binary, // dst = a <op> b
  Unary,  // dst = <op> a
  Alloca, // dst = alloca size      （数组）
  Load,   // dst = a[b]
  Store,  // dst[a] = b
  Call,   // dst = call f(args...)
  Ret,    // ret a                  （a 为空表示 void）
  Br,     // br a, target, target2
  Jmp,    // jmp target
  Print,  // print a
  Phi,    // dst = phi [a0, L0], [a1, L1]   （SSA 专有）
  Special, // dst = sreg a        （a = "tid.x" / "ctaid.x" / "ntid.x"）
  BarSync, // bar.sync 0
  Label,  // dst:
};

struct Instr {
  IROp op = IROp::Label;

  std::string dst; // 结果名 / 数组名 / 标签名
  std::string a;   // 操作数 1
  std::string b;   // 操作数 2

  Tok binOp = Tok::Unknown;      // Binary / Unary 用的运算符
  std::vector<std::string> args; // Call 的实参

  std::string target;  // Br / Jmp 的目标
  std::string target2; // Br 的假分支目标

  // Phi 专用：args[k] 来自 phiPreds[k] 这个前驱块
  std::vector<std::string> phiPreds;

  long long size = 0;    // Alloca 的长度
  Type elemType = Type::Int; // Alloca 的元素类型
  bool isShared = false;     // Alloca 是否分配在共享内存（__shared__）

  std::string toString() const;
};

struct IRParam {
  std::string name; // 例如 "%n"
  Type type = Type::Int;
};

struct IRFunction {
  std::string name;
  Type retType = Type::Void;
  std::vector<IRParam> params;
  std::vector<Instr> code;

  bool isKernel = false; // __global__ 函数

  // 每个"基名"的类型（SSA 重命名后 %x.1 的类型记在 %x 上）。
  // LLVM IR 必须显式写类型，这张表就是给它用的。
  std::map<std::string, Type> types;

  void dump(std::ostream &os) const;
};

struct IRProgram {
  std::vector<IRFunction> funcs;
  void dump(std::ostream &os) const;
};

// 操作数的约定：
//   以 '%' 开头   -> 寄存器或变量，例如 %t0、%x、%n
//   其他          -> 字面量，例如 42、3.14
bool isRegisterName(const std::string &s);

} // namespace mc