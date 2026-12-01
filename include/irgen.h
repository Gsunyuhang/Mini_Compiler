#pragma once

#include "ast.h"
#include "ir.h"

#include <string>

namespace mc {

// AST -> 三地址码。
// 核心思路：
//   - 每个表达式求值后"落下"一个操作数（寄存器名或字面量）
//   - 语句按顺序追加指令
//   - 控制流用标签 + 跳转展开成一维指令流
class IRGen {
public:
  IRProgram run(Program &prog);

private:
  void genFunction(FuncDecl &f, IRFunction &out);
  void genBlock(Block &b, IRFunction &out);
  void genStmt(Stmt &s, IRFunction &out);

  void genVarDecl(VarDecl &d, IRFunction &out);
  void genIf(If &s, IRFunction &out);
  void genWhile(While &s, IRFunction &out);
  void genReturn(Return &s, IRFunction &out);
  void genPrint(Print &s, IRFunction &out);
  void genExprStmt(ExprStmt &s, IRFunction &out);

  std::string genExpr(Expr &e, IRFunction &out);
  std::string genBinary(Binary &e, IRFunction &out);
  std::string genUnary(Unary &e, IRFunction &out);
  std::string genCall(Call &e, IRFunction &out);
  std::string genIndex(Index &e, IRFunction &out);
  std::string genAssign(Assign &e, IRFunction &out);

  std::string newTemp();
  std::string newLabel();

  int tempCount_ = 0;
  int labelCount_ = 0;
};

} // namespace mc