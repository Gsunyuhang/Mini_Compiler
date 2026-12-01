#include "sema.h"

#include <stdexcept>
#include <utility>

namespace mc {

namespace {

// "int" -> Type::Int 之类
Type toType(const std::string &s) {
  if (s == "int")
    return Type::Int;
  if (s == "float")
    return Type::Float;
  if (s == "void")
    return Type::Void;
  return Type::Unknown;
}

} // namespace

// ===========================================================================
// 基础设施 —— 已给你写好
// ===========================================================================

bool Sema::analyze(Program &prog) {
  scopes_.clear();
  errors_.clear();
  curFunc_ = nullptr;

  // 全局作用域
  auto global = std::make_unique<Scope>(nullptr);
  scope_ = global.get();
  scopes_.push_back(std::move(global));

  // 第一步：把所有函数登记进全局作用域。
  // 必须先全部登记完再检查函数体，否则 fib 里调用 main 会报"未声明"。
  for (auto &f : prog.funcs)
    declareFunc(*f);

  // 第二步：逐个检查函数体
  for (auto &f : prog.funcs)
    checkFunc(*f);

  return errors_.empty();
}

void Sema::enterScope() {
  auto s = std::make_unique<Scope>(scope_);
  scope_ = s.get();
  scopes_.push_back(std::move(s));
}

void Sema::leaveScope() {
  if (scope_->parent())
    scope_ = scope_->parent();
}

Symbol *Sema::lookup(const std::string &name) { return scope_->lookup(name); }

void Sema::error(const std::string &msg) {
  if (curFunc_)
    errors_.push_back("函数 '" + curFunc_->name + "' 中: " + msg);
  else
    errors_.push_back(msg);
}

// 只登记签名，不碰函数体
void Sema::declareFunc(FuncDecl &f) {
  Symbol sym;
  sym.kind = Symbol::Kind::Func;
  sym.name = f.name;
  sym.retType = toType(f.retType);
  for (const Param &p : f.params) {
    Type t = toType(p.type);
    if (p.isArray)
      t = (t == Type::Float) ? Type::FloatArray : Type::IntArray;
    sym.params.push_back(t);
  }

  if (!scope_->declare(sym))
    error("重复定义的函数 '" + f.name + "'");
}

// ===========================================================================
// 已给你的三个遍历骨架
// ===========================================================================

void Sema::checkFunc(FuncDecl &f) {
  FuncDecl *saved = curFunc_;
  curFunc_ = &f;

  enterScope();
  // 参数声明在函数体外面那一层，这样参数和函数体里同名才是"遮蔽"
  for (const Param &p : f.params) {
    Symbol sym;
    sym.kind = Symbol::Kind::Var;
    sym.name = p.name;
    sym.type = toType(p.type);
    if (p.isArray)
      sym.type = (sym.type == Type::Float) ? Type::FloatArray : Type::IntArray;
    if (!scope_->declare(sym))
      error("重复定义的参数 '" + p.name + "'");
  }

  checkBlock(*f.body);

  leaveScope();
  curFunc_ = saved;
}

void Sema::checkBlock(Block &b) {
  enterScope();
  for (auto &s : b.stmts)
    checkStmt(*s);
  leaveScope();
}

void Sema::checkStmt(Stmt &s) {
  if (auto *p = dynamic_cast<VarDecl *>(&s)) { checkVarDecl(*p); return; }
  if (auto *p = dynamic_cast<If *>(&s))      { checkIf(*p);      return; }
  if (auto *p = dynamic_cast<While *>(&s))   { checkWhile(*p);   return; }
  if (auto *p = dynamic_cast<Return *>(&s))  { checkReturn(*p);  return; }
  if (auto *p = dynamic_cast<Print *>(&s))   { checkPrint(*p);   return; }
  if (auto *p = dynamic_cast<Block *>(&s))   { checkBlock(*p);   return; }
  if (auto *p = dynamic_cast<ExprStmt *>(&s)){ checkExprStmt(*p);return; }
  if (dynamic_cast<Sync *>(&s))              { return; } // __syncthreads() 无类型可查
  error("未知的语句类型");
}

void Sema::checkExprStmt(ExprStmt &s) { checkExpr(*s.expr); }

void Sema::checkPrint(Print &s) { checkExpr(*s.value); }

// 声明一个变量（含数组），并检查初值类型
void Sema::checkVarDecl(VarDecl &d) {
  const Type base = toType(d.type);

  Symbol sym;
  sym.kind = Symbol::Kind::Var;
  sym.name = d.name;
  sym.arraySize = d.arraySize;
  if (d.arraySize >= 0)
    sym.type = (base == Type::Float) ? Type::FloatArray : Type::IntArray;
  else
    sym.type = base;

  if (!scope_->declare(sym))
    error("重复定义的变量 '" + d.name + "'");

  if (d.init) {
    const Type it = checkExpr(*d.init);
    if (!assignable(sym.type, it))
      error("初始化类型不匹配: '" + d.name + "' 是 " + typeName(sym.type) +
            "，但初值是 " + typeName(it));
  }
}

// 表达式分派：先算出 e.type 再返回
Type Sema::checkExpr(Expr &e) {
  Type t = Type::Unknown;

  if (auto *p = dynamic_cast<IntLit *>(&e))       t = Type::Int;
  else if (auto *p = dynamic_cast<FloatLit *>(&e)) t = Type::Float;
  else if (auto *p = dynamic_cast<VarRef *>(&e))   t = checkVarRef(*p);
  else if (auto *p = dynamic_cast<Binary *>(&e))   t = checkBinary(*p);
  else if (auto *p = dynamic_cast<Unary *>(&e))    t = checkUnary(*p);
  else if (auto *p = dynamic_cast<Assign *>(&e))   t = checkAssign(*p);
  else if (auto *p = dynamic_cast<Index *>(&e))    t = checkIndex(*p);
  else if (auto *p = dynamic_cast<Call *>(&e))     t = checkCall(*p);
  else if (dynamic_cast<Builtin *>(&e))            t = Type::Int;
  else t = Type::Error;

  e.type = t;
  return t;
}

// ===========================================================================
// M1：名称解析
// ===========================================================================

Type Sema::checkVarRef(VarRef &e) {
  Symbol *sym = lookup(e.name);          // 从内往外找

  if (!sym) {
    error("未声明的变量 '" + e.name + "'");
    return Type::Error;                  // 返回 Error，上层就不再连环报错
  }

  if (sym->kind == Symbol::Kind::Func) {
    error("'" + e.name + "' 是函数，不能当变量用");
    return Type::Error;
  }

  return sym->type;                      // 正常变量，把类型交出去
}

// ===========================================================================
// M2：语句的类型检查
// ===========================================================================

void Sema::checkIf(If &s) {
  const Type t = checkExpr(*s.cond);

  // isError 时静默放过，避免一个错报两遍
  if (!isError(t) && t != Type::Bool)
    error("条件必须是 bool 类型，但这里是 " + std::string(typeName(t)));

  checkStmt(*s.then);
  if (s.els)
    checkStmt(*s.els);
}

void Sema::checkWhile(While &s) {
  const Type t = checkExpr(*s.cond);

  if (!isError(t) && t != Type::Bool)
    error("条件必须是 bool 类型，但这里是 " + std::string(typeName(t)));

  checkStmt(*s.body);
}

void Sema::checkReturn(Return &s) {
  const Type ret = toType(curFunc_->retType);   // toType 在本文件顶部

  if (!s.value) {                                // 裸 return;
    if (ret != Type::Void)
      error("不是 void 函数，必须返回一个值");
    return;
  }

  const Type t = checkExpr(*s.value);            // 递归算返回值的类型
  if (!assignable(ret, t))
    error("返回类型不匹配: 函数返回 " + std::string(typeName(ret)) +
          "，但这里给了 " + typeName(t));
}

// ===========================================================================
// M2：表达式的类型推导
// ===========================================================================

Type Sema::checkBinary(Binary &e) {
  const Type lt = checkExpr(*e.lhs);     // 先递归算两边
  const Type rt = checkExpr(*e.rhs);

  switch (e.op) {
  // ---------- A. 算术 ----------
  case Tok::Plus: case Tok::Minus: case Tok::Star:
  case Tok::Slash: case Tok::Percent:
    if (!isError(lt) && !isNumeric(lt))
      error("算术运算的操作数必须是数值，但左边是 " + std::string(typeName(lt)));
    if (!isError(rt) && !isNumeric(rt))
      error("算术运算的操作数必须是数值，但右边是 " + std::string(typeName(rt)));
    return promote(lt, rt);              // int + float -> float

  // ---------- B. 比较 ----------
  case Tok::Lt: case Tok::Le: case Tok::Gt:
  case Tok::Ge: case Tok::Eq: case Tok::Ne:
    if (!isError(lt) && !isNumeric(lt))
      error("比较运算的操作数必须是数值，但左边是 " + std::string(typeName(lt)));
    if (!isError(rt) && !isNumeric(rt))
      error("比较运算的操作数必须是数值，但右边是 " + std::string(typeName(rt)));
    return Type::Bool;                   // 比较的结果是 bool

  // ---------- C. 逻辑 ----------
  case Tok::AndAnd: case Tok::OrOr:
    if (!isError(lt) && lt != Type::Bool)
      error("逻辑运算的操作数必须是 bool，但左边是 " + std::string(typeName(lt)));
    if (!isError(rt) && rt != Type::Bool)
      error("逻辑运算的操作数必须是 bool，但右边是 " + std::string(typeName(rt)));
    return Type::Bool;

  default:
    error("不支持的二元运算符");
    return Type::Error;
  }
}

Type Sema::checkUnary(Unary &e) {
  const Type t = checkExpr(*e.operand);

  if (e.op == Tok::Not) {
    if (!isError(t) && t != Type::Bool)
      error("'!' 的操作数必须是 bool，但这里是 " + std::string(typeName(t)));
    return Type::Bool;
  }

  if (e.op == Tok::Minus) {
    if (!isError(t) && !isNumeric(t))
      error("'-' 的操作数必须是数值，但这里是 " + std::string(typeName(t)));
    return t;                            // -int 还是 int
  }

  error("不支持的一元运算符");
  return Type::Error;
}

Type Sema::checkAssign(Assign &e) {
  // 左边只能是变量或数组元素
  if (!dynamic_cast<VarRef *>(e.target.get()) &&
      !dynamic_cast<Index *>(e.target.get())) {
    error("只有变量或数组元素可以被赋值");
    return Type::Error;
  }

  const Type lt = checkExpr(*e.target);   // 顺带检查左边声明了没有
  const Type rt = checkExpr(*e.value);

  if (!assignable(lt, rt))
    error("赋值类型不匹配: 左边是 " + std::string(typeName(lt)) +
          "，右边是 " + std::string(typeName(rt)));

  return lt;
}

Type Sema::checkIndex(Index &e) {
  const Type bt = checkExpr(*e.base);
  const Type it = checkExpr(*e.index);

  if (!isError(bt) && !isArray(bt))
    error("下标操作的对象不是数组，而是 " + std::string(typeName(bt)));

  if (!isError(it) && it != Type::Int)
    error("下标必须是 int，但这里是 " + std::string(typeName(it)));

  return isArray(bt) ? elemType(bt) : Type::Error;
}

Type Sema::checkCall(Call &e) {
  Symbol *sym = lookup(e.callee);

  // 先把实参都算一遍，避免函数不存在时漏报实参里的错误
  std::vector<Type> args;
  for (auto &a : e.args)
    args.push_back(checkExpr(*a));

  if (!sym) {
    error("未声明的函数 '" + e.callee + "'");
    return Type::Error;
  }

  if (sym->kind != Symbol::Kind::Func) {
    error("'" + e.callee + "' 不是函数");
    return Type::Error;
  }

  if (args.size() != sym->params.size()) {
    error("函数 '" + e.callee + "' 需要 " + std::to_string(sym->params.size()) +
          " 个参数，但给了 " + std::to_string(args.size()) + " 个");
    return sym->retType;
  }

  for (std::size_t i = 0; i < args.size(); ++i) {
    if (!assignable(sym->params[i], args[i]))
      error("函数 '" + e.callee + "' 的第 " + std::to_string(i + 1) +
            " 个参数类型不匹配: 需要 " + std::string(typeName(sym->params[i])) +
            "，给的是 " + std::string(typeName(args[i])));
  }

  return sym->retType;
}

} // namespace mc