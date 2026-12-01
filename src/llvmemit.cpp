#include "llvmemit.h"

#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace mc {

namespace {

std::string llvmType(Type t) {
  switch (t) {
  case Type::Int:
    return "i32";
  case Type::Float:
    return "double";
  case Type::Bool:
    return "i1";
  case Type::Void:
    return "void";
  case Type::IntArray:
  case Type::FloatArray:
    return "ptr"; // 数组在 LLVM 里就是指针
  default:
    return "i32";
  }
}

// "%x.3" -> "%x"；"%t0" -> "%t0"
std::string baseName(const std::string &n) {
  const std::size_t p = n.find('.');
  return p == std::string::npos ? n : n.substr(0, p);
}

bool isLiteral(const std::string &s) { return s.empty() || s[0] != '%'; }

bool looksFloat(const std::string &s) {
  return s.find('.') != std::string::npos || s.find('e') != std::string::npos ||
         s.find('E') != std::string::npos;
}

bool isTerminator(IROp op) {
  return op == IROp::Br || op == IROp::Jmp || op == IROp::Ret;
}

// "%a" + 函数名 -> "@__sh_main_a"
std::string sharedGlobal(const std::string &fn, const std::string &reg) {
  return "@__sh_" + fn + "_" + reg.substr(1);
}

// 一个函数的翻译状态
struct FnEmitter {
  const IRFunction &f;
  const std::map<std::string, const IRFunction *> &signatures;
  std::ostringstream body;
  std::map<std::string, std::string> val; // 我们的名字 -> LLVM 操作数
  int convCount = 0;
  std::set<std::string> shared; // 分配在共享内存里的数组名

  std::string ptrOf(const std::string &name) const {
    return shared.count(baseName(name)) ? "ptr addrspace(3)" : "ptr";
  }

  Type typeOfName(const std::string &name) const {
    auto it = f.types.find(baseName(name));
    if (it != f.types.end())
      return it->second;
    return Type::Int;
  }

  // 操作数（可能是字面量）的类型
  Type typeOf(const std::string &op) const {
    if (isLiteral(op))
      return looksFloat(op) ? Type::Float : Type::Int;
    return typeOfName(op);
  }

  std::string resolve(const std::string &op) const {
    if (isLiteral(op))
      return op;
    auto it = val.find(op);
    return it == val.end() ? op : it->second;
  }

  // 把操作数转成 want 类型；必要时插入 sitofp
  std::string coerce(const std::string &op, Type want) {
    const std::string v = resolve(op);
    const Type from = isLiteral(v) ? (looksFloat(v) ? Type::Float : Type::Int)
                                   : typeOfName(v);

    if (from == want)
      return v;

    if (want == Type::Float && from == Type::Int) {
      if (isLiteral(v))
        return v + ".0";
      const std::string tmp = "%conv" + std::to_string(convCount++);
      body << "  " << tmp << " = sitofp i32 " << v << " to double\n";
      return tmp;
    }
    if (want == Type::Bool && from == Type::Int) {
      if (isLiteral(v))
        return v + ".0";
      const std::string tmp = "%conv" + std::to_string(convCount++);
      body << "  " << tmp << " = sitofp i32 " << v << " to double\n";
      return tmp;
    }
    return v;
  }

  std::string binOpName(Tok op, bool isFloat) const {
    switch (op) {
    case Tok::Plus:    return isFloat ? "fadd" : "add";
    case Tok::Minus:   return isFloat ? "fsub" : "sub";
    case Tok::Star:    return isFloat ? "fmul" : "mul";
    case Tok::Slash:   return isFloat ? "fdiv" : "sdiv";
    case Tok::Percent: return isFloat ? "frem" : "srem";
    default:           return "add";
    }
  }

  std::string cmpOpName(Tok op, bool isFloat) const {
    switch (op) {
    case Tok::Lt: return isFloat ? "olt" : "slt";
    case Tok::Le: return isFloat ? "ole" : "sle";
    case Tok::Gt: return isFloat ? "ogt" : "sgt";
    case Tok::Ge: return isFloat ? "oge" : "sge";
    case Tok::Eq: return isFloat ? "oeq" : "eq";
    case Tok::Ne: return isFloat ? "une" : "ne";
    default:      return "eq";
    }
  }

  void emitInstr(const Instr &in) {
    switch (in.op) {
    case IROp::Label:
      break;

    case IROp::Assign:
      // LLVM 里没有"把常量赋给一个名字"这种指令。
      // 这类指令在别名表里已经处理过了（见 run()），这里不用发指令。
      break;

    case IROp::Binary: {
      const bool isCmp = in.binOp == Tok::Lt || in.binOp == Tok::Le ||
                         in.binOp == Tok::Gt || in.binOp == Tok::Ge ||
                         in.binOp == Tok::Eq || in.binOp == Tok::Ne;
      const bool isLogic = in.binOp == Tok::AndAnd || in.binOp == Tok::OrOr;

      if (isLogic) {
        const std::string a = resolve(in.a);
        const std::string b = resolve(in.b);
        body << "  " << in.dst << " = "
             << (in.binOp == Tok::AndAnd ? "and" : "or") << " i1 " << a << ", "
             << b << "\n";
        val[in.dst] = in.dst;
        break;
      }

      // 算术/比较：两边先统一到"较宽"的类型
      Type operandType = typeOfName(in.dst);
      if (isCmp)
        operandType = typeOf(in.a);
      const bool isFloat = (operandType == Type::Float);

      const std::string a = coerce(in.a, operandType);
      const std::string b = coerce(in.b, operandType);

      if (isCmp) {
        body << "  " << in.dst << " = " << (isFloat ? "fcmp" : "icmp") << " "
             << cmpOpName(in.binOp, isFloat) << " " << llvmType(operandType)
             << " " << a << ", " << b << "\n";
      } else {
        body << "  " << in.dst << " = " << binOpName(in.binOp, isFloat) << " "
             << llvmType(operandType) << " " << a << ", " << b << "\n";
      }
      val[in.dst] = in.dst;
      break;
    }

    case IROp::Unary: {
      if (in.binOp == Tok::Not) {
        const std::string a = resolve(in.a);
        body << "  " << in.dst << " = xor i1 " << a << ", true\n";
      } else {
        const Type t = typeOfName(in.dst);
        const std::string a = coerce(in.a, t);
        if (t == Type::Float)
          body << "  " << in.dst << " = fneg double " << a << "\n";
        else
          body << "  " << in.dst << " = sub i32 0, " << a << "\n";
      }
      val[in.dst] = in.dst;
      break;
    }

    case IROp::Alloca: {
      const Type at = typeOfName(in.dst);
      const std::string elem =
          (at == Type::FloatArray) ? "double" : "i32";
      if (in.isShared) {
        // 共享内存是模块级变量，用 addrspace(3)，这里取出指向首元素的指针
        body << "  " << in.dst << " = getelementptr [" << in.size << " x "
             << elem << "], ptr addrspace(3) " << sharedGlobal(f.name, in.dst)
             << ", i64 0, i64 0\n";
      } else {
        body << "  " << in.dst << " = alloca " << elem << ", i32 " << in.size
             << "\n";
      }
      val[in.dst] = in.dst;
      break;
    }

    case IROp::Special:
      // tid.x -> llvm.nvvm.read.ptx.sreg.tid.x
      body << "  " << in.dst << " = call i32 @llvm.nvvm.read.ptx.sreg."
           << in.a << "()\n";
      val[in.dst] = in.dst;
      break;

    case IROp::BarSync:
      body << "  call void @llvm.nvvm.barrier0()\n";
      break;

    case IROp::Load: {
      const Type at = typeOfName(in.a);
      const std::string elem = (at == Type::FloatArray) ? "double" : "i32";
      const std::string idx = coerce(in.b, Type::Int);
      const std::string sp = ptrOf(in.a);
      const std::string gep = "%gep" + std::to_string(convCount++);
      body << "  " << gep << " = getelementptr " << elem << ", " << sp << " "
           << in.a << ", i32 " << idx << "\n";
      body << "  " << in.dst << " = load " << elem << ", " << sp << " " << gep
           << "\n";
      val[in.dst] = in.dst;
      break;
    }

    case IROp::Store: {
      const Type at = typeOfName(in.dst);
      const std::string elem = (at == Type::FloatArray) ? "double" : "i32";
      const std::string idx = coerce(in.a, Type::Int);
      const std::string sp = ptrOf(in.dst);
      const std::string v =
          coerce(in.b, (at == Type::FloatArray) ? Type::Float : Type::Int);
      const std::string gep = "%gep" + std::to_string(convCount++);
      body << "  " << gep << " = getelementptr " << elem << ", " << sp << " "
           << in.dst << ", i32 " << idx << "\n";
      body << "  store " << elem << " " << v << ", " << sp << " " << gep
           << "\n";
      break;
    }

    case IROp::Call: {
      auto it = signatures.find(in.a);
      const Type rt = it == signatures.end() ? Type::Void : it->second->retType;

      std::string args;
      for (std::size_t k = 0; k < in.args.size(); ++k) {
        if (k)
          args += ", ";
        Type want = Type::Int;
        if (it != signatures.end() && k < it->second->params.size())
          want = it->second->params[k].type;
        args += llvmType(want) + " " + coerce(in.args[k], want);
      }

      body << "  " << in.dst << " = call " << llvmType(rt) << " @" << in.a;
      if (rt != Type::Void) {
        // nothing
      }
      body << "(" << args << ")\n";
      val[in.dst] = in.dst;
      break;
    }

    case IROp::Ret: {
      const Type rt = f.retType;
      if (rt == Type::Void) {
        body << "  ret void\n";
      } else {
        body << "  ret " << llvmType(rt) << " " << coerce(in.a, rt) << "\n";
      }
      break;
    }

    case IROp::Br: {
      const std::string c = resolve(in.a);
      body << "  br i1 " << c << ", label %" << in.target << ", label %"
           << in.target2 << "\n";
      break;
    }

    case IROp::Jmp:
      body << "  br label %" << in.target << "\n";
      break;

    case IROp::Print: {
      const std::string v = resolve(in.a);
      const Type t = isLiteral(v) ? (looksFloat(v) ? Type::Float : Type::Int)
                                  : typeOfName(v);
      if (t == Type::Bool) {
        const std::string sel = "%sel" + std::to_string(convCount++);
        body << "  " << sel << " = select i1 " << v
             << ", ptr @.str.true, ptr @.str.false\n";
        body << "  call i32 (ptr, ...) @printf(ptr @.fmt.s, ptr " << sel
             << ")\n";
      } else if (t == Type::Float) {
        body << "  call i32 (ptr, ...) @printf(ptr @.fmt.f, double "
             << coerce(in.a, Type::Float) << ")\n";
      } else {
        body << "  call i32 (ptr, ...) @printf(ptr @.fmt.i, i32 "
             << coerce(in.a, Type::Int) << ")\n";
      }
      break;
    }

    case IROp::Phi: {
      const Type t = typeOfName(in.dst);
      body << "  " << in.dst << " = phi " << llvmType(t) << " ";
      for (std::size_t k = 0; k < in.args.size(); ++k) {
        if (k)
          body << ", ";
        body << "[ " << coerce(in.args[k], t) << ", %" << in.phiPreds[k]
             << " ]";
      }
      body << "\n";
      val[in.dst] = in.dst;
      break;
    }
    }
  }

  void run() {
    body.str("");

    // 先把所有 Assign 收进别名表，并做传递闭包。
    // 原因：phi 可能引用一个"后面才定义"的名字，而那个名字其实是被
    // Assign 别名掉的。不预先算好就会生成 LLVM 里不存在的值。
    for (const Instr &in : f.code)
      if (in.op == IROp::Assign)
        val[in.dst] = in.a;

    for (auto &kv : val) {
      std::string v = kv.second;
      int guard = 0;
      while (!isLiteral(v) && val.count(v) && guard++ < 100)
        v = val[v];
      kv.second = v;
    }

    // 切成基本块
    std::vector<std::pair<std::string, std::vector<Instr>>> blocks;
    for (const Instr &in : f.code) {
      if (in.op == IROp::Label)
        blocks.push_back({in.dst, {}});
      else if (!blocks.empty())
        blocks.back().second.push_back(in);
    }
    if (blocks.empty())
      blocks.push_back({"entry", {}});

    for (std::size_t b = 0; b < blocks.size(); ++b) {
      body << blocks[b].first << ":\n";
      for (const Instr &in : blocks[b].second)
        emitInstr(in);

      const bool terminated =
          !blocks[b].second.empty() && isTerminator(blocks[b].second.back().op);
      if (!terminated) {
        if (b + 1 < blocks.size())
          body << "  br label %" << blocks[b + 1].first << "\n";
        else if (f.retType == Type::Void)
          body << "  ret void\n";
        else
          body << "  ret " << llvmType(f.retType) << " "
               << (f.retType == Type::Float ? "0.0" : "0") << "\n";
      }
    }
  }
};

} // namespace

std::string emitLLVM(const IRProgram &prog) {
  std::map<std::string, const IRFunction *> signatures;
  for (const auto &fn : prog.funcs)
    signatures[fn.name] = &fn;

  std::ostringstream os;
  os << "; generated by mini-compiler\n";
  os << "@.fmt.i = private unnamed_addr constant [4 x i8] c\"%d\\0A\\00\", align 1\n";
  os << "@.fmt.f = private unnamed_addr constant [4 x i8] c\"%g\\0A\\00\", align 1\n";
  os << "@.fmt.s = private unnamed_addr constant [4 x i8] c\"%s\\0A\\00\", align 1\n";
  os << "@.str.true = private unnamed_addr constant [5 x i8] c\"true\\00\", align 1\n";
  os << "@.str.false = private unnamed_addr constant [6 x i8] c\"false\\00\", align 1\n";
  os << "declare i32 @printf(ptr, ...)\n";
  os << "declare i32 @llvm.nvvm.read.ptx.sreg.tid.x()\n";
  os << "declare i32 @llvm.nvvm.read.ptx.sreg.ctaid.x()\n";
  os << "declare i32 @llvm.nvvm.read.ptx.sreg.ntid.x()\n";
  os << "declare void @llvm.nvvm.barrier0()\n";

  // __shared__ 数组是模块级变量，住在 addrspace(3)
  for (const auto &fn : prog.funcs)
    for (const Instr &in : fn.code)
      if (in.op == IROp::Alloca && in.isShared) {
        const std::string elem =
            (in.elemType == Type::Float) ? "double" : "i32";
        os << sharedGlobal(fn.name, in.dst)
           << " = internal addrspace(3) global [" << in.size << " x " << elem
           << "] undef, align 4\n";
      }

  os << "\n";

  for (const auto &fn : prog.funcs) {
    FnEmitter e{fn, signatures, {}, {}, 0};
    for (const Instr &in : fn.code)
      if (in.op == IROp::Alloca && in.isShared)
        e.shared.insert(in.dst);
    e.run();

    os << "define " << llvmType(fn.retType) << " @" << fn.name << "(";
    for (std::size_t k = 0; k < fn.params.size(); ++k) {
      if (k)
        os << ", ";
      os << llvmType(fn.params[k].type) << " " << fn.params[k].name;
    }
    os << ") {\n";
    os << e.body.str();
    os << "}\n\n";
  }

  // __global__ 函数要打上 nvvm 的 kernel 标注，llc 才会生成 .entry
  std::vector<const IRFunction *> kernels;
  for (const auto &fn : prog.funcs)
    if (fn.isKernel)
      kernels.push_back(&fn);

  if (!kernels.empty()) {
    os << "!nvvm.annotations = !{";
    for (std::size_t k = 0; k < kernels.size(); ++k) {
      if (k)
        os << ", ";
      os << "!" << k;
    }
    os << "}\n";
    for (std::size_t k = 0; k < kernels.size(); ++k)
      os << "!" << k << " = !{ptr @" << kernels[k]->name
         << ", !\"kernel\", i32 1}\n";
  }

  return os.str();
}

} // namespace mc