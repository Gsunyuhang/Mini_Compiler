#pragma once

#include "ast.h"
#include "symbol.h"
#include "type.h"

#include <memory>
#include <string>
#include <vector>

namespace mc {

// 语义分析器：遍历 AST，建符号表、做名称解析、做类型检查。
class Sema {
public:
  // 返回 true 表示没有语义错误。
  // 所有错误累积在 errors() 里，不会遇到第一个就停。
  bool analyze(Program &prog);

  const std::vector<std::string> &errors() const { return errors_; }

private:
  // ---- 作用域 ----
  void enterScope();
  void leaveScope();
  Symbol *lookup(const std::string &name);

  // ---- 声明 ----
  void declareFunc(FuncDecl &f); // 只登记签名，不检查函数体
  void checkFunc(FuncDecl &f);   // 检查函数体

  // ---- 语句 ----
  void checkBlock(Block &b);
  void checkStmt(Stmt &s);
  void checkVarDecl(VarDecl &d);
  void checkIf(If &s);
  void checkWhile(While &s);
  void checkReturn(Return &s);
  void checkPrint(Print &s);
  void checkExprStmt(ExprStmt &s);

  // ---- 表达式（返回类型，并写回 e.type）----
  Type checkExpr(Expr &e);
  Type checkBinary(Binary &e);
  Type checkUnary(Unary &e);
  Type checkAssign(Assign &e);
  Type checkIndex(Index &e);
  Type checkCall(Call &e);
  Type checkVarRef(VarRef &e);

  void error(const std::string &msg);

  std::vector<std::string> errors_;
  std::vector<std::unique_ptr<Scope>> scopes_; // 所有作用域的生命周期池
  Scope *scope_ = nullptr;
  FuncDecl *curFunc_ = nullptr; // 当前正在检查的函数，报错时带上名字
};

} // namespace mc