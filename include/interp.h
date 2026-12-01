#pragma once

#include "ast.h"
#include "env.h"
#include "value.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace mc {

// 用异常把 return 从深层语句里"弹"出来。
// 比逐层返回状态码干净得多——这也是很多真实解释器的做法。
struct ReturnSignal {
  Value value;
};

class Interpreter {
public:
  // 找到 main 并执行，异常往外抛
  void run(Program &prog);

private:
  void execBlock(Block &b, Env &env);
  void execStmt(Stmt &s, Env &env);
  Value evalExpr(Expr &e, Env &env);

  void execVarDecl(VarDecl &d, Env &env);
  void execIf(If &s, Env &env);
  void execWhile(While &s, Env &env);
  void execReturn(Return &s, Env &env);
  void execPrint(Print &s, Env &env);

  Value evalBinary(Binary &e, Env &env);
  Value evalUnary(Unary &e, Env &env);
  Value evalAssign(Assign &e, Env &env);
  Value evalIndex(Index &e, Env &env);
  Value evalCall(Call &e, Env &env);
  Value evalVarRef(VarRef &e, Env &env);

  Value callFunction(FuncDecl &f, std::vector<Value> args);

  std::unordered_map<std::string, FuncDecl *> funcs_;
};

} // namespace mc