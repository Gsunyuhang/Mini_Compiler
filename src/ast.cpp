#include "ast.h"

#include <cstdio>

namespace mc {

// ---------------- 表达式 ----------------

void IntLit::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Int " + std::to_string(value));
}

void FloatLit::dump(std::ostream &os, int ind) const {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%g", value);
  dumpLine(os, ind, std::string("Float ") + buf);
}

void VarRef::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Var " + name);
}

void Binary::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, std::string("Binary ") + opSymbol(op));
  lhs->dump(os, ind + 2);
  rhs->dump(os, ind + 2);
}

void Unary::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, std::string("Unary ") + opSymbol(op));
  operand->dump(os, ind + 2);
}

void Assign::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Assign");
  target->dump(os, ind + 2);
  value->dump(os, ind + 2);
}

void Index::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Index");
  base->dump(os, ind + 2);
  index->dump(os, ind + 2);
}

void Call::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Call " + callee);
  for (const ExprPtr &a : args)
    a->dump(os, ind + 2);
}

void Builtin::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Builtin " + group + "." + comp);
}

// ---------------- 语句 ----------------

void Block::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Block");
  for (const StmtPtr &s : stmts)
    s->dump(os, ind + 2);
}

void VarDecl::dump(std::ostream &os, int ind) const {
  std::string label = "VarDecl " + type + " " + name;
  if (arraySize >= 0)
    label += "[" + std::to_string(arraySize) + "]";
  if (isShared)
    label += " __shared__";
  dumpLine(os, ind, label);
  if (init)
    init->dump(os, ind + 2);
}

void If::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "If");
  cond->dump(os, ind + 2);
  then->dump(os, ind + 2);
  if (els)
    els->dump(os, ind + 2);
}

void While::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "While");
  cond->dump(os, ind + 2);
  body->dump(os, ind + 2);
}

void Return::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Return");
  if (value)
    value->dump(os, ind + 2);
}

void Print::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Print");
  value->dump(os, ind + 2);
}

void ExprStmt::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "ExprStmt");
  expr->dump(os, ind + 2);
}

void Sync::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Sync");
}

// ---------------- 顶层 ----------------

void FuncDecl::dump(std::ostream &os, int ind) const {
  std::string label = "FuncDecl " + retType + " " + name;
  if (isKernel)
    label += " __global__";
  dumpLine(os, ind, label);
  for (const Param &p : params)
    dumpLine(os, ind + 2,
             "Param " + p.type + " " + p.name + (p.isArray ? "[]" : ""));
  body->dump(os, ind + 2);
}

void Program::dump(std::ostream &os, int ind) const {
  dumpLine(os, ind, "Program");
  for (const auto &f : funcs)
    f->dump(os, ind + 2);
}

} // namespace mc