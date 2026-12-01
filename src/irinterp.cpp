#include "irinterp.h"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace mc {

namespace {

// 操作数求值：
//   以 '%' 开头 -> 从寄存器表里取
//   否则        -> 当成字面量解析
Value getOperand(const std::unordered_map<std::string, Value> &regs,
                 const std::string &op) {
  if (isRegisterName(op)) {
    auto it = regs.find(op);
    if (it == regs.end())
      throw std::runtime_error("IR: 未定义的寄存器 " + op);
    return it->second;
  }
  if (op.find('.') != std::string::npos)
    return Value::fromFloat(std::stod(op));
  return Value::fromInt(std::stoll(op));
}

} // namespace

void IRInterp::run(IRProgram &prog) {
  funcs_.clear();
  for (auto &f : prog.funcs)
    funcs_[f.name] = &f;

  auto it = funcs_.find("main");
  if (it == funcs_.end())
    throw std::runtime_error("IR: 没有找到 main 函数");

  callFunction(*it->second, {});
}

Value IRInterp::callFunction(const IRFunction &f, std::vector<Value> args) {
  std::unordered_map<std::string, Value> regs;
  std::unordered_map<std::string, std::vector<Value>> arrays;

  // 绑定参数
  for (std::size_t k = 0; k < f.params.size() && k < args.size(); ++k)
    regs[f.params[k].name] = args[k];

  // 先把所有标签的位置记下来，跳转才能 O(1) 找到
  std::unordered_map<std::string, std::size_t> labels;
  for (std::size_t k = 0; k < f.code.size(); ++k)
    if (f.code[k].op == IROp::Label)
      labels[f.code[k].dst] = k;

  std::size_t pc = 0;
  std::string curLabel;  // 当前所在的块
  std::string incoming;  // 从哪个块跳进来的（phi 要用）

  while (pc < f.code.size()) {
    const Instr &in = f.code[pc];

    switch (in.op) {
    case IROp::Label:
      // 进入新块：记下"从哪个块来的"。
      // 放在这里而不是跳转指令里，是为了同时覆盖"跳转边"和"自然下落边"。
      incoming = curLabel;
      curLabel = in.dst;
      break;

    case IROp::Phi: {
      // 按"从哪来"挑一个操作数
      std::string v;
      for (std::size_t k = 0; k < in.phiPreds.size(); ++k) {
        if (in.phiPreds[k] == incoming && k < in.args.size()) {
          v = in.args[k];
          break;
        }
      }
      regs[in.dst] = getOperand(regs, v);
      break;
    }

    case IROp::Assign:
      regs[in.dst] = getOperand(regs, in.a);
      break;

    case IROp::Binary: {
      const Value l = getOperand(regs, in.a);
      const Value r = getOperand(regs, in.b);
      const bool useFloat = (l.type == Type::Float || r.type == Type::Float);

      if (useFloat) {
        const double x = l.asDouble(), y = r.asDouble();
        switch (in.binOp) {
        case Tok::Plus:  regs[in.dst] = Value::fromFloat(x + y); break;
        case Tok::Minus: regs[in.dst] = Value::fromFloat(x - y); break;
        case Tok::Star:  regs[in.dst] = Value::fromFloat(x * y); break;
        case Tok::Slash: regs[in.dst] = Value::fromFloat(x / y); break;
        case Tok::Lt: regs[in.dst] = Value::fromBool(x < y); break;
        case Tok::Le: regs[in.dst] = Value::fromBool(x <= y); break;
        case Tok::Gt: regs[in.dst] = Value::fromBool(x > y); break;
        case Tok::Ge: regs[in.dst] = Value::fromBool(x >= y); break;
        case Tok::Eq: regs[in.dst] = Value::fromBool(x == y); break;
        case Tok::Ne: regs[in.dst] = Value::fromBool(x != y); break;
        default:
          throw std::runtime_error("IR: 浮点不支持该运算符");
        }
      } else {
        const long long x = l.i, y = r.i;
        switch (in.binOp) {
        case Tok::Plus:  regs[in.dst] = Value::fromInt(x + y); break;
        case Tok::Minus: regs[in.dst] = Value::fromInt(x - y); break;
        case Tok::Star:  regs[in.dst] = Value::fromInt(x * y); break;
        case Tok::Slash:
          if (y == 0) throw std::runtime_error("IR: 除以零");
          regs[in.dst] = Value::fromInt(x / y);
          break;
        case Tok::Percent:
          if (y == 0) throw std::runtime_error("IR: 取模除数为零");
          regs[in.dst] = Value::fromInt(x % y);
          break;
        case Tok::Lt: regs[in.dst] = Value::fromBool(x < y); break;
        case Tok::Le: regs[in.dst] = Value::fromBool(x <= y); break;
        case Tok::Gt: regs[in.dst] = Value::fromBool(x > y); break;
        case Tok::Ge: regs[in.dst] = Value::fromBool(x >= y); break;
        case Tok::Eq: regs[in.dst] = Value::fromBool(x == y); break;
        case Tok::Ne: regs[in.dst] = Value::fromBool(x != y); break;
        case Tok::AndAnd: regs[in.dst] = Value::fromBool(l.b && r.b); break;
        case Tok::OrOr:   regs[in.dst] = Value::fromBool(l.b || r.b); break;
        default:
          throw std::runtime_error("IR: 不支持的运算符");
        }
      }
      break;
    }

    case IROp::Unary: {
      const Value v = getOperand(regs, in.a);
      if (in.binOp == Tok::Not)
        regs[in.dst] = Value::fromBool(!v.b);
      else if (v.type == Type::Float)
        regs[in.dst] = Value::fromFloat(-v.f);
      else
        regs[in.dst] = Value::fromInt(-v.i);
      break;
    }

    case IROp::Alloca:
      arrays[in.dst] = std::vector<Value>(
          static_cast<std::size_t>(in.size),
          in.elemType == Type::Float ? Value::fromFloat(0.0)
                                     : Value::fromInt(0));
      break;

    case IROp::Load: {
      auto it = arrays.find(in.a);
      if (it == arrays.end())
        throw std::runtime_error("IR: " + in.a + " 不是数组");
      const long long k = getOperand(regs, in.b).i;
      if (k < 0 || static_cast<std::size_t>(k) >= it->second.size())
        throw std::runtime_error("IR: 数组下标越界");
      regs[in.dst] = it->second[static_cast<std::size_t>(k)];
      break;
    }

    case IROp::Store: {
      auto it = arrays.find(in.dst);
      if (it == arrays.end())
        throw std::runtime_error("IR: " + in.dst + " 不是数组");
      const long long k = getOperand(regs, in.a).i;
      if (k < 0 || static_cast<std::size_t>(k) >= it->second.size())
        throw std::runtime_error("IR: 数组下标越界");
      it->second[static_cast<std::size_t>(k)] = getOperand(regs, in.b);
      break;
    }

    case IROp::Call: {
      auto it = funcs_.find(in.a);
      if (it == funcs_.end())
        throw std::runtime_error("IR: 未声明的函数 " + in.a);

      std::vector<Value> av;
      av.reserve(in.args.size());
      for (const std::string &s : in.args)
        av.push_back(getOperand(regs, s));

      Value r = callFunction(*it->second, std::move(av));
      if (!in.dst.empty())
        regs[in.dst] = r;
      break;
    }

    case IROp::Ret:
      return in.a.empty() ? Value{} : getOperand(regs, in.a);

    case IROp::Br:
      pc = getOperand(regs, in.a).b ? labels[in.target] : labels[in.target2];
      continue; // 已经改过 pc，别再 ++

    case IROp::Jmp:
      pc = labels[in.target];
      continue;

    case IROp::Print:
      std::cout << getOperand(regs, in.a).toString() << "\n";
      break;
    }

    ++pc;
  }
  return Value{};
}

} // namespace mc