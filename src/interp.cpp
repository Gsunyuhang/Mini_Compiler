#include "interp.h"

#include <iostream>
#include <stdexcept>
#include <utility>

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

// int -> float 的隐式提升。语义分析已经保证类型兼容，
// 运行时必须真的把 int 转成 float，否则 3 * 0.5 会算错。
Value coerce(Value v, Type target) {
  if (target == Type::Float && v.type == Type::Int) {
    v.f = static_cast<double>(v.i);
    v.type = Type::Float;
  }
  return v;
}

} // namespace

// ===========================================================================
// 入口
// ===========================================================================

void Interpreter::run(Program &prog) {
  funcs_.clear();
  for (auto &f : prog.funcs)
    funcs_[f->name] = f.get();

  auto it = funcs_.find("main");
  if (it == funcs_.end())
    throw std::runtime_error("没有找到 main 函数");

  callFunction(*it->second, {});
}

// 函数调用：建一个全新的环境，绑定参数，执行函数体。
// 注意：新环境的 parent 是 nullptr，不是调用者的环境——
// 我们的语言没有闭包，函数看不到调用者的局部变量。
Value Interpreter::callFunction(FuncDecl &f, std::vector<Value> args) {
  Env callEnv(nullptr);

  for (std::size_t k = 0; k < f.params.size(); ++k)
    callEnv.define(f.params[k].name,
                   coerce(std::move(args[k]), toType(f.params[k].type)));

  try {
    execBlock(*f.body, callEnv);
  } catch (const ReturnSignal &r) {
    return r.value;
  }
  return Value{}; // void 函数走到底
}

// ===========================================================================
// 语句
// ===========================================================================

void Interpreter::execBlock(Block &b, Env &env) {
  Env inner(&env); // 每个 { } 一层新环境
  for (auto &s : b.stmts)
    execStmt(*s, inner);
}

void Interpreter::execStmt(Stmt &s, Env &env) {
  if (auto *p = dynamic_cast<VarDecl *>(&s))  { execVarDecl(*p, env); return; }
  if (auto *p = dynamic_cast<If *>(&s))       { execIf(*p, env);      return; }
  if (auto *p = dynamic_cast<While *>(&s))    { execWhile(*p, env);   return; }
  if (auto *p = dynamic_cast<Return *>(&s))   { execReturn(*p, env);  return; }
  if (auto *p = dynamic_cast<Print *>(&s))    { execPrint(*p, env);   return; }
  if (auto *p = dynamic_cast<Block *>(&s))    { execBlock(*p, env);   return; }
  if (auto *p = dynamic_cast<ExprStmt *>(&s)) { evalExpr(*p->expr, env); return; }
  throw std::runtime_error("未知的语句");
}

void Interpreter::execVarDecl(VarDecl &d, Env &env) {
  const Type base = toType(d.type);

  if (d.arraySize >= 0) {
    // 数组：全部初始化为 0
    env.define(d.name, Value::arrayOf(base, d.arraySize));
    return;
  }

  Value v;
  if (d.init) {
    v = coerce(evalExpr(*d.init, env), base);
  } else {
    // 没有初值：按类型给零值（int x; 之后 x 是 0，不是"空"）
    if (base == Type::Float)
      v = Value::fromFloat(0.0);
    else if (base == Type::Int)
      v = Value::fromInt(0);
  }
  env.define(d.name, std::move(v));
}

void Interpreter::execIf(If &s, Env &env) {
  if (evalExpr(*s.cond, env).b)
    execStmt(*s.then, env);
  else if (s.els)
    execStmt(*s.els, env);
}

void Interpreter::execWhile(While &s, Env &env) {
  while (evalExpr(*s.cond, env).b)
    execStmt(*s.body, env);
}

void Interpreter::execReturn(Return &s, Env &env) {
  throw ReturnSignal{s.value ? evalExpr(*s.value, env) : Value{}};
}

void Interpreter::execPrint(Print &s, Env &env) {
  std::cout << evalExpr(*s.value, env).toString() << "\n";
}

// ===========================================================================
// 表达式
// ===========================================================================

Value Interpreter::evalExpr(Expr &e, Env &env) {
  if (dynamic_cast<IntLit *>(&e))
    return Value::fromInt(static_cast<IntLit &>(e).value);
  if (dynamic_cast<FloatLit *>(&e))
    return Value::fromFloat(static_cast<FloatLit &>(e).value);
  if (auto *p = dynamic_cast<VarRef *>(&e))   return evalVarRef(*p, env);
  if (auto *p = dynamic_cast<Binary *>(&e))   return evalBinary(*p, env);
  if (auto *p = dynamic_cast<Unary *>(&e))    return evalUnary(*p, env);
  if (auto *p = dynamic_cast<Assign *>(&e))   return evalAssign(*p, env);
  if (auto *p = dynamic_cast<Index *>(&e))    return evalIndex(*p, env);
  if (auto *p = dynamic_cast<Call *>(&e))     return evalCall(*p, env);
  throw std::runtime_error("未知的表达式");
}

Value Interpreter::evalVarRef(VarRef &e, Env &env) {
  Value *slot = env.find(e.name);
  if (!slot)
    throw std::runtime_error("运行时找不到变量 '" + e.name + "'");
  return *slot;
}

Value Interpreter::evalBinary(Binary &e, Env &env) {
  const Value l = evalExpr(*e.lhs, env);
  const Value r = evalExpr(*e.rhs, env);

  switch (e.op) {
  // ---------- 算术：int 和 float 两条路径 ----------
  case Tok::Plus:
  case Tok::Minus:
  case Tok::Star:
  case Tok::Slash:
  case Tok::Percent: {
    const bool useFloat = (l.type == Type::Float || r.type == Type::Float);

    if (useFloat) {
      const double a = l.asDouble();
      const double b = r.asDouble();
      if (e.op == Tok::Plus)  return Value::fromFloat(a + b);
      if (e.op == Tok::Minus) return Value::fromFloat(a - b);
      if (e.op == Tok::Star)  return Value::fromFloat(a * b);
      if (e.op == Tok::Slash) {
        if (b == 0.0)
          throw std::runtime_error("除以零");
        return Value::fromFloat(a / b);
      }
      throw std::runtime_error("浮点数不支持取模");
    }

    const long long a = l.i;
    const long long b = r.i;
    if (e.op == Tok::Plus)  return Value::fromInt(a + b);
    if (e.op == Tok::Minus) return Value::fromInt(a - b);
    if (e.op == Tok::Star)  return Value::fromInt(a * b);
    if (e.op == Tok::Slash) {
      if (b == 0)
        throw std::runtime_error("除以零");
      return Value::fromInt(a / b);
    }
    if (b == 0)
      throw std::runtime_error("取模的除数为零");
    return Value::fromInt(a % b);
  }

  // ---------- 比较：统一用 double 比，结果是 bool ----------
  case Tok::Lt: return Value::fromBool(l.asDouble() < r.asDouble());
  case Tok::Le: return Value::fromBool(l.asDouble() <= r.asDouble());
  case Tok::Gt: return Value::fromBool(l.asDouble() > r.asDouble());
  case Tok::Ge: return Value::fromBool(l.asDouble() >= r.asDouble());
  case Tok::Eq: return Value::fromBool(l.asDouble() == r.asDouble());
  case Tok::Ne: return Value::fromBool(l.asDouble() != r.asDouble());

  // ---------- 逻辑 ----------
  case Tok::AndAnd: return Value::fromBool(l.b && r.b);
  case Tok::OrOr:   return Value::fromBool(l.b || r.b);

  default: break;
  }
  throw std::runtime_error("不支持的二元运算符");
}

Value Interpreter::evalUnary(Unary &e, Env &env) {
  const Value v = evalExpr(*e.operand, env);

  if (e.op == Tok::Not)
    return Value::fromBool(!v.b);

  // 取负：保持原类型
  if (v.type == Type::Float)
    return Value::fromFloat(-v.f);
  return Value::fromInt(-v.i);
}

// 赋值必须改"原值"，所以全程用指针操作。
// 写成 Value slot = ... 只会改副本，程序会静默出错。
Value Interpreter::evalAssign(Assign &e, Env &env) {
  // A) 左边是变量
  if (auto *v = dynamic_cast<VarRef *>(e.target.get())) {
    Value val = evalExpr(*e.value, env);
    Value *slot = env.find(v->name);
    if (!slot)
      throw std::runtime_error("未声明的变量 '" + v->name + "'");
    *slot = coerce(std::move(val), slot->type);
    return *slot;
  }

  // B) 左边是数组元素 a[i]
  if (auto *ix = dynamic_cast<Index *>(e.target.get())) {
    auto *base = dynamic_cast<VarRef *>(ix->base.get());
    if (!base)
      throw std::runtime_error("只支持对变量数组做下标赋值");

    Value *arr = env.find(base->name);
    if (!arr)
      throw std::runtime_error("未声明的变量 '" + base->name + "'");

    const long long k = evalExpr(*ix->index, env).i;
    if (k < 0 || static_cast<std::size_t>(k) >= arr->elems.size())
      throw std::runtime_error("数组下标越界: " + std::to_string(k));

    const std::size_t idx = static_cast<std::size_t>(k);
    Value val = evalExpr(*e.value, env);
    arr->elems[idx] = coerce(std::move(val), arr->elems[idx].type);
    return arr->elems[idx];
  }

  throw std::runtime_error("不支持的赋值目标");
}

Value Interpreter::evalIndex(Index &e, Env &env) {
  const Value base = evalExpr(*e.base, env);
  const long long k = evalExpr(*e.index, env).i;

  if (k < 0 || static_cast<std::size_t>(k) >= base.elems.size())
    throw std::runtime_error("数组下标越界: " + std::to_string(k));

  return base.elems[static_cast<std::size_t>(k)];
}

Value Interpreter::evalCall(Call &e, Env &env) {
  auto it = funcs_.find(e.callee);
  if (it == funcs_.end())
    throw std::runtime_error("未声明的函数 '" + e.callee + "'");

  std::vector<Value> args;
  args.reserve(e.args.size());
  for (auto &a : e.args)
    args.push_back(evalExpr(*a, env));

  return callFunction(*it->second, std::move(args));
}

} // namespace mc