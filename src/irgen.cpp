#include "irgen.h"

#include <cstdio>
#include <stdexcept>

namespace mc {

namespace {

Type toType(const std::string &s) {
  if (s == "int")
    return Type::Int;
  if (s == "float")
    return Type::Float;
  if (s == "void")
    return Type::Void;
  return Type::Unknown;
}

std::string literalText(double v) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%g", v);
  return buf;
}

} // namespace

// ===========================================================================
// 入口
// ===========================================================================

IRProgram IRGen::run(Program &prog) {
  IRProgram out;
  tempCount_ = 0;
  labelCount_ = 0;

  for (auto &f : prog.funcs) {
    out.funcs.emplace_back();
    genFunction(*f, out.funcs.back());
  }
  return out;
}

std::string IRGen::newTemp() { return "%t" + std::to_string(tempCount_++); }

std::string IRGen::newLabel() { return "L" + std::to_string(labelCount_++); }

// ===========================================================================
// 函数与语句
// ===========================================================================

void IRGen::genFunction(FuncDecl &f, IRFunction &out) {
  out.name = f.name;
  out.retType = toType(f.retType);
  out.isKernel = f.isKernel;
  for (const Param &p : f.params) {
    Type t = toType(p.type);
    if (p.isArray)
      t = (t == Type::Float) ? Type::FloatArray : Type::IntArray;
    out.params.push_back(IRParam{"%" + p.name, t});
    out.types["%" + p.name] = t;
  }

  genBlock(*f.body, out);
}

void IRGen::genBlock(Block &b, IRFunction &out) {
  for (auto &s : b.stmts)
    genStmt(*s, out);
}

void IRGen::genStmt(Stmt &s, IRFunction &out) {
  if (auto *p = dynamic_cast<VarDecl *>(&s))  { genVarDecl(*p, out); return; }
  if (auto *p = dynamic_cast<If *>(&s))       { genIf(*p, out);      return; }
  if (auto *p = dynamic_cast<While *>(&s))    { genWhile(*p, out);   return; }
  if (auto *p = dynamic_cast<Return *>(&s))   { genReturn(*p, out);  return; }
  if (auto *p = dynamic_cast<Print *>(&s))    { genPrint(*p, out);   return; }
  if (auto *p = dynamic_cast<Block *>(&s))    { genBlock(*p, out);   return; }
  if (auto *p = dynamic_cast<ExprStmt *>(&s)) { genExprStmt(*p, out); return; }
  if (dynamic_cast<Sync *>(&s)) {
    Instr in;
    in.op = IROp::BarSync;
    out.code.push_back(in);
    return;
  }
  throw std::runtime_error("IR: 未知的语句");
}

void IRGen::genVarDecl(VarDecl &d, IRFunction &out) {
  const Type base = toType(d.type);
  const std::string target = "%" + d.name;

  out.types[target] =
      (d.arraySize >= 0)
          ? (base == Type::Float ? Type::FloatArray : Type::IntArray)
          : base;

  if (d.arraySize >= 0) {
    Instr in;
    in.op = IROp::Alloca;
    in.dst = target;
    in.size = d.arraySize;
    in.elemType = base;
    in.isShared = d.isShared;
    out.code.push_back(in);
    return;
  }

  Instr in;
  in.op = IROp::Assign;
  in.dst = target;
  in.a = d.init ? genExpr(*d.init, out)
                : (base == Type::Float ? "0.0" : "0");
  out.code.push_back(in);
}

void IRGen::genReturn(Return &s, IRFunction &out) {
  Instr in;
  in.op = IROp::Ret;
  if (s.value)
    in.a = genExpr(*s.value, out);
  out.code.push_back(in);
}

void IRGen::genPrint(Print &s, IRFunction &out) {
  Instr in;
  in.op = IROp::Print;
  in.a = genExpr(*s.value, out);
  out.code.push_back(in);
}

void IRGen::genExprStmt(ExprStmt &s, IRFunction &out) {
  genExpr(*s.expr, out); // 结果丢弃，但副作用（赋值）留在指令流里
}

// ===========================================================================
// 表达式
// ===========================================================================

std::string IRGen::genExpr(Expr &e, IRFunction &out) {
  if (auto *p = dynamic_cast<IntLit *>(&e))
    return std::to_string(p->value);
  if (auto *p = dynamic_cast<FloatLit *>(&e))
    return literalText(p->value);
  if (auto *p = dynamic_cast<VarRef *>(&e))
    return "%" + p->name;
  if (auto *p = dynamic_cast<Binary *>(&e)) return genBinary(*p, out);
  if (auto *p = dynamic_cast<Unary *>(&e))  return genUnary(*p, out);
  if (auto *p = dynamic_cast<Assign *>(&e)) return genAssign(*p, out);
  if (auto *p = dynamic_cast<Index *>(&e))  return genIndex(*p, out);
  if (auto *p = dynamic_cast<Call *>(&e))   return genCall(*p, out);
  if (auto *p = dynamic_cast<Builtin *>(&e)) {
    // threadIdx.x -> PTX 里的 %tid.x
    const std::string sreg = (p->group == "threadIdx")
                                 ? "tid." + p->comp
                                 : (p->group == "blockIdx" ? "ctaid." + p->comp
                                                           : "ntid." + p->comp);
    Instr in;
    in.op = IROp::Special;
    in.dst = newTemp();
    in.a = sreg;
    out.types[in.dst] = Type::Int;
    out.code.push_back(in);
    return in.dst;
  }
  throw std::runtime_error("IR: 未知的表达式");
}

std::string IRGen::genBinary(Binary &e, IRFunction &out) {
  const std::string l = genExpr(*e.lhs, out);
  const std::string r = genExpr(*e.rhs, out);

  Instr in;
  in.op = IROp::Binary;
  in.dst = newTemp();
  out.types[in.dst] = e.type;
  in.a = l;
  in.b = r;
  in.binOp = e.op;
  out.code.push_back(in);
  return in.dst;
}

std::string IRGen::genUnary(Unary &e, IRFunction &out) {
  const std::string v = genExpr(*e.operand, out);

  Instr in;
  in.op = IROp::Unary;
  in.dst = newTemp();
  out.types[in.dst] = e.type;
  in.a = v;
  in.binOp = e.op;
  out.code.push_back(in);
  return in.dst;
}

std::string IRGen::genCall(Call &e, IRFunction &out) {
  // 先算实参，再分配结果临时变量——这样临时变量的编号就是出现顺序，
  // 生成出来的 IR 读起来才不会跳号。
  std::vector<std::string> argOps;
  argOps.reserve(e.args.size());
  for (auto &a : e.args)
    argOps.push_back(genExpr(*a, out));

  Instr in;
  in.op = IROp::Call;
  in.dst = newTemp();
  out.types[in.dst] = e.type;
  in.a = e.callee;
  in.args = std::move(argOps);
  out.code.push_back(in);
  return in.dst;
}

std::string IRGen::genIndex(Index &e, IRFunction &out) {
  auto *base = dynamic_cast<VarRef *>(e.base.get());
  if (!base)
    throw std::runtime_error("IR: 只支持对变量数组做下标访问");

  const std::string idx = genExpr(*e.index, out);

  Instr in;
  in.op = IROp::Load;
  in.dst = newTemp();
  out.types[in.dst] = e.type;
  in.a = "%" + base->name;
  in.b = idx;
  out.code.push_back(in);
  return in.dst;
}

std::string IRGen::genAssign(Assign &e, IRFunction &out) {
  // a = expr
  if (auto *v = dynamic_cast<VarRef *>(e.target.get())) {
    const std::string val = genExpr(*e.value, out);

    Instr in;
    in.op = IROp::Assign;
    in.dst = "%" + v->name;
    in.a = val;
    out.code.push_back(in);
    return in.dst;
  }

  // a[i] = expr
  if (auto *ix = dynamic_cast<Index *>(e.target.get())) {
    auto *base = dynamic_cast<VarRef *>(ix->base.get());
    if (!base)
      throw std::runtime_error("IR: 只支持对变量数组做下标赋值");

    const std::string idx = genExpr(*ix->index, out);
    const std::string val = genExpr(*e.value, out);

    Instr in;
    in.op = IROp::Store;
    in.dst = "%" + base->name;
    in.a = idx;
    in.b = val;
    out.code.push_back(in);
    return val;
  }

  throw std::runtime_error("IR: 不支持的赋值目标");
}

// ===========================================================================
// 控制流
// ===========================================================================

void IRGen::genIf(If &s, IRFunction &out) {
  // 1) 先把条件算出来，拿到结果名（例如 "%t0"）
  const std::string c = genExpr(*s.cond, out);

  const std::string lThen = newLabel();
  const std::string lEnd = newLabel();

  Instr br;
  br.op = IROp::Br;
  br.a = c;

  if (s.els) {
    // 有 else：三分支，then 末尾必须 jmp 跳过 else
    const std::string lElse = newLabel();

    br.target = lThen;
    br.target2 = lElse;
    out.code.push_back(br);

    out.code.push_back(Instr{IROp::Label, lThen});
    genStmt(*s.then, out);

    Instr jmp;
    jmp.op = IROp::Jmp;
    jmp.target = lEnd;
    out.code.push_back(jmp);

    out.code.push_back(Instr{IROp::Label, lElse});
    genStmt(*s.els, out);
    out.code.push_back(Instr{IROp::Label, lEnd});
  } else {
    // 没有 else：条件为假就直接跳到 if 结束的位置
    br.target = lThen;
    br.target2 = lEnd;
    out.code.push_back(br);

    out.code.push_back(Instr{IROp::Label, lThen});
    genStmt(*s.then, out);
    out.code.push_back(Instr{IROp::Label, lEnd});
  }
}

void IRGen::genWhile(While &s, IRFunction &out) {
  const std::string lCond = newLabel();
  const std::string lBody = newLabel();
  const std::string lEnd = newLabel();

  // Lcond: 循环头，每轮都从这里重新判断
  out.code.push_back(Instr{IROp::Label, lCond});

  const std::string c = genExpr(*s.cond, out);

  Instr br;
  br.op = IROp::Br;
  br.a = c;
  br.target = lBody;
  br.target2 = lEnd;
  out.code.push_back(br);

  // Lbody: 循环体
  out.code.push_back(Instr{IROp::Label, lBody});
  genStmt(*s.body, out);

  // 关键：跑完循环体必须跳回循环头，否则执行流会掉进 Lend
  Instr jmp;
  jmp.op = IROp::Jmp;
  jmp.target = lCond;
  out.code.push_back(jmp);

  // Lend: 出口
  out.code.push_back(Instr{IROp::Label, lEnd});
}

} // namespace mc