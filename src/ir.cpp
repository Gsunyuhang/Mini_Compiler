#include "ir.h"

namespace mc {

bool isRegisterName(const std::string &s) {
  return !s.empty() && s[0] == '%';
}

std::string Instr::toString() const {
  switch (op) {
  case IROp::Assign:
    return dst + " = " + a;

  case IROp::Binary:
    return dst + " = " + a + " " + opSymbol(binOp) + " " + b;

  case IROp::Unary:
    return dst + " = " + opSymbol(binOp) + a;

  case IROp::Alloca:
    return dst + " = alloca " + std::to_string(size);

  case IROp::Load:
    return dst + " = " + a + "[" + b + "]";

  case IROp::Store:
    return dst + "[" + a + "] = " + b;

  case IROp::Call: {
    std::string s = dst.empty() ? "" : dst + " = ";
    s += "call " + a + "(";
    for (std::size_t k = 0; k < args.size(); ++k) {
      if (k)
        s += ", ";
      s += args[k];
    }
    s += ")";
    return s;
  }

  case IROp::Ret:
    return a.empty() ? "ret" : "ret " + a;

  case IROp::Br:
    return "br " + a + ", " + target + ", " + target2;

  case IROp::Jmp:
    return "jmp " + target;

  case IROp::Print:
    return "print " + a;

  case IROp::Phi: {
    std::string s = dst + " = phi ";
    for (std::size_t k = 0; k < args.size(); ++k) {
      if (k)
        s += ", ";
      s += "[";
      s += args[k];
      s += ", ";
      s += (k < phiPreds.size() ? phiPreds[k] : std::string("?"));
      s += "]";
    }
    return s;
  }

  case IROp::Label:
    return dst + ":";

  case IROp::Special:
    return dst + " = sreg " + a;

  case IROp::BarSync:
    return "bar.sync 0";
  }
  return "?";
}

void IRFunction::dump(std::ostream &os) const {
  os << "func " << name << "(";
  for (std::size_t k = 0; k < params.size(); ++k) {
    if (k)
      os << ", ";
    os << params[k].name << ": " << typeName(params[k].type);
  }
  os << ") -> " << typeName(retType) << ":\n";

  for (const Instr &in : code) {
    // 标签顶格，其余缩进两格
    if (in.op == IROp::Label)
      os << in.toString() << "\n";
    else
      os << "  " << in.toString() << "\n";
  }
}

void IRProgram::dump(std::ostream &os) const {
  for (std::size_t k = 0; k < funcs.size(); ++k) {
    if (k)
      os << "\n";
    funcs[k].dump(os);
  }
}

} // namespace mc