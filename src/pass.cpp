#include "pass.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace mc {

namespace {

// "%x.3" -> "%x"；"%t0" -> "%t0"
std::string baseName(const std::string &n) {
  const std::size_t p = n.find('.');
  return p == std::string::npos ? n : n.substr(0, p);
}

bool isReg(const std::string &s) { return !s.empty() && s[0] == '%'; }

bool isIntLit(const std::string &s) {
  if (s.empty())
    return false;
  std::size_t k = (s[0] == '-') ? 1 : 0;
  if (k >= s.size())
    return false;
  for (; k < s.size(); ++k)
    if (!std::isdigit(static_cast<unsigned char>(s[k])))
      return false;
  return true;
}

bool isFloatLit(const std::string &s) {
  if (s.empty() || s[0] == '%')
    return false;
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
      s.find('E') == std::string::npos)
    return false;
  char *end = nullptr;
  std::strtod(s.c_str(), &end);
  return end != nullptr && *end == '\0';
}

bool isLit(const std::string &s) { return isIntLit(s) || isFloatLit(s); }

std::string intText(long long v) { return std::to_string(v); }

std::string floatText(double v) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%g", v);
  return buf;
}

std::string boolText(bool v) { return v ? "1" : "0"; }

Type typeOf(const IRFunction &fn, const std::string &name) {
  auto it = fn.types.find(baseName(name));
  return it == fn.types.end() ? Type::Int : it->second;
}

// 折叠一条二元指令；成功时把结果写进 out
bool foldBinary(const Instr &in, std::string &out) {
  const bool useFloat = isFloatLit(in.a) || isFloatLit(in.b);

  if (useFloat) {
    if (in.binOp == Tok::Percent || in.binOp == Tok::AndAnd ||
        in.binOp == Tok::OrOr)
      return false;
    const double a = std::strtod(in.a.c_str(), nullptr);
    const double b = std::strtod(in.b.c_str(), nullptr);
    switch (in.binOp) {
    case Tok::Plus:  out = floatText(a + b); return true;
    case Tok::Minus: out = floatText(a - b); return true;
    case Tok::Star:  out = floatText(a * b); return true;
    case Tok::Slash:
      if (b == 0.0)
        return false;
      out = floatText(a / b);
      return true;
    case Tok::Lt: out = boolText(a < b); return true;
    case Tok::Le: out = boolText(a <= b); return true;
    case Tok::Gt: out = boolText(a > b); return true;
    case Tok::Ge: out = boolText(a >= b); return true;
    case Tok::Eq: out = boolText(a == b); return true;
    case Tok::Ne: out = boolText(a != b); return true;
    default: return false;
    }
  }

  const long long a = std::strtoll(in.a.c_str(), nullptr, 10);
  const long long b = std::strtoll(in.b.c_str(), nullptr, 10);
  switch (in.binOp) {
  case Tok::Plus:  out = intText(a + b); return true;
  case Tok::Minus: out = intText(a - b); return true;
  case Tok::Star:  out = intText(a * b); return true;
  case Tok::Slash:
    if (b == 0)
      return false;
    out = intText(a / b);
    return true;
  case Tok::Percent:
    if (b == 0)
      return false;
    out = intText(a % b);
    return true;
  case Tok::Lt: out = boolText(a < b); return true;
  case Tok::Le: out = boolText(a <= b); return true;
  case Tok::Gt: out = boolText(a > b); return true;
  case Tok::Ge: out = boolText(a >= b); return true;
  case Tok::Eq: out = boolText(a == b); return true;
  case Tok::Ne: out = boolText(a != b); return true;
  case Tok::AndAnd: out = boolText(a != 0 && b != 0); return true;
  case Tok::OrOr:   out = boolText(a != 0 || b != 0); return true;
  default: return false;
  }
}

} // namespace

// ===========================================================================
// 常量折叠
// ===========================================================================

bool ConstantFoldPass::run(IRFunction &fn) {
  bool changed = false;

  // 块内常量传播：把"值已知是常数"的寄存器，在后续使用处直接换成那个常数。
  // 只在基本块内传播（遇到 Label 清空）——因为我们跑在非 SSA 的 IR 上，
  // 变量可能被重新赋值，跨块传播不安全。
  std::map<std::string, std::string> constOf;

  auto subst = [&](std::string &op) {
    if (!isReg(op))
      return;
    auto it = constOf.find(op);
    if (it != constOf.end())
      op = it->second;
  };

  for (Instr &in : fn.code) {
    if (in.op == IROp::Label) {
      constOf.clear(); // 新块，之前推出的常量不算数了
      continue;
    }

    // 先把"已知是常量"的操作数换成字面量
    subst(in.a);
    subst(in.b);
    for (std::string &g : in.args)
      subst(g);

    // ---- 二元运算：两边都是字面量 ----
    // 类型是 Bool 的不折叠：我们的 IR 里布尔常量没有独立表示（只有 0/1），
    // 折叠后会被当成整数，print 出来是 0 而不是 false。
    if (in.op == IROp::Binary && isLit(in.a) && isLit(in.b) &&
        typeOf(fn, in.dst) != Type::Bool) {
      std::string result;
      if (foldBinary(in, result)) {
        in.op = IROp::Assign;
        in.a = result;
        in.b.clear();
        changed = true;
      }
    }
    // ---- 一元运算 ----
    else if (in.op == IROp::Unary && isLit(in.a) &&
             typeOf(fn, in.dst) != Type::Bool) {
      if (in.binOp == Tok::Not) {
        in.a = boolText(in.a == "0");
      } else if (isFloatLit(in.a)) {
        in.a = floatText(-std::strtod(in.a.c_str(), nullptr));
      } else {
        in.a = intText(-std::strtoll(in.a.c_str(), nullptr, 10));
      }
      in.op = IROp::Assign;
      changed = true;
    }
    // ---- 条件跳转：条件是常量时退化成无条件跳转 ----
    else if (in.op == IROp::Br && isLit(in.a)) {
      const bool taken = (in.a != "0");
      in.op = IROp::Jmp;
      in.target = taken ? in.target : in.target2;
      in.target2.clear();
      in.a.clear();
      changed = true;
      continue;
    }

    // 更新常量表
    if (in.op == IROp::Assign && isReg(in.dst)) {
      if (isLit(in.a))
        constOf[in.dst] = in.a;
      else
        constOf.erase(in.dst);
    } else if (isReg(in.dst)) {
      constOf.erase(in.dst); // 重新定义了，旧常量作废
    }
  }

  return changed;
}

// ===========================================================================
// 死代码消除
// ===========================================================================

namespace {

// 这条指令"只产生值"，删掉它不影响程序行为
bool isPure(const Instr &in) {
  switch (in.op) {
  case IROp::Assign:
  case IROp::Binary:
  case IROp::Unary:
  case IROp::Load:
  case IROp::Phi:
    return true;
  default:
    return false;
  }
}

} // namespace

bool DCEPass::run(IRFunction &fn) {
  // 1) 收集所有"被用到"的名字
  std::set<std::string> used;
  auto use = [&](const std::string &op) {
    if (isReg(op))
      used.insert(op);
  };

  for (const Instr &in : fn.code) {
    use(in.a);
    use(in.b);
    for (const std::string &g : in.args)
      use(g);
  }

  // 2) 删掉"定义了但没人用、且没有副作用"的指令
  std::vector<Instr> kept;
  kept.reserve(fn.code.size());
  bool changed = false;

  for (const Instr &in : fn.code) {
    const bool removable = isPure(in) && isReg(in.dst) && !used.count(in.dst);
    if (removable) {
      changed = true;
      continue;
    }
    kept.push_back(in);
  }

  fn.code = std::move(kept);
  return changed;
}

// ===========================================================================
// PassManager
// ===========================================================================

bool PassManager::run(IRFunction &fn) {
  bool any = false;

  // 跑到不动点：删掉一条指令可能让另一条也变成死代码
  for (int round = 0; round < 16; ++round) {
    bool roundChanged = false;
    for (auto &p : passes_)
      if (p->run(fn))
        roundChanged = true;

    if (!roundChanged)
      break;
    any = true;
  }
  return any;
}

PassManager defaultPasses() {
  PassManager pm;
  pm.add(std::make_unique<ConstantFoldPass>());
  pm.add(std::make_unique<DCEPass>());
  return pm;
}

bool optimize(IRProgram &prog) {
  bool any = false;
  for (auto &fn : prog.funcs) {
    PassManager pm = defaultPasses();
    if (pm.run(fn))
      any = true;
  }
  return any;
}

} // namespace mc