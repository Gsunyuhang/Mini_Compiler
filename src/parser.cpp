#include "parser.h"

#include <stdexcept>
#include <utility>

namespace mc {

// ===========================================================================
// 基础设施 —— 已给你写好
// ===========================================================================

Parser::Parser(std::vector<Token> tokens) : toks_(std::move(tokens)) {}

const Token &Parser::peek(std::size_t k) const {
  const std::size_t i = pos_ + k;
  if (i >= toks_.size())
    return toks_.back(); // 最后一个永远是 Eof
  return toks_[i];
}

const Token &Parser::advance() {
  const Token &t = toks_[pos_];
  if (pos_ + 1 < toks_.size())
    ++pos_; // 永远不越过 Eof
  return t;
}

bool Parser::check(Tok k) const { return peek().kind == k; }

bool Parser::match(Tok k) {
  if (!check(k))
    return false;
  advance();
  return true;
}

const Token &Parser::expect(Tok k, const char *what) {
  if (!check(k))
    error(std::string("期望 ") + what + "，但遇到 '" + peek().text + "'");
  return advance();
}

void Parser::error(const std::string &msg) const {
  throw ParseError(msg, peek().line, peek().col);
}

// ===========================================================================
// 入口
// ===========================================================================

ExprPtr Parser::parseExpr() { return parseAssign(); }

void Parser::expectEof() {
  if (!check(Tok::Eof))
    error("表达式后面还有多余的内容 '" + peek().text + "'");
}

std::unique_ptr<Program> Parser::parseProgram() {
  auto p = std::make_unique<Program>();
  while (!check(Tok::Eof))
    p->funcs.push_back(parseFuncDecl());
  return p;
}

// ===========================================================================
// 模板 1：primary —— 处理「最底层、不再拆分」的东西
// ===========================================================================

ExprPtr Parser::parsePrimary() {
  // 整数字面量
  if (check(Tok::IntLit)) {
    const Token &t = advance();
    auto e = std::make_unique<IntLit>();
    e->value = std::stoll(t.text);
    return e;
  }

  // 浮点字面量
  if (check(Tok::FloatLit)) {
    const Token &t = advance();
    auto e = std::make_unique<FloatLit>();
    e->value = std::stod(t.text);
    return e;
  }

  // 标识符：可能是变量引用、函数调用、或 CUDA 内建变量
  if (check(Tok::Ident)) {
    const Token &t = advance();

    // threadIdx.x / blockIdx.x / blockDim.x
    if (match(Tok::Dot)) {
      if (!check(Tok::Ident))
        error("'.' 后面需要一个分量名，比如 x");
      const Token comp = advance();
      if (t.text != "threadIdx" && t.text != "blockIdx" &&
          t.text != "blockDim")
        error("未知的内建变量 '" + t.text + "'（只有 threadIdx/blockIdx/blockDim）");
      auto b = std::make_unique<Builtin>();
      b->group = t.text;
      b->comp = comp.text;
      return b;
    }

    if (match(Tok::LParen)) {
      auto c = std::make_unique<Call>();
      c->callee = t.text;
      if (!check(Tok::RParen)) {
        do {
          c->args.push_back(parseExpr());
        } while (match(Tok::Comma));
      }
      expect(Tok::RParen, "')'");
      return c;
    }

    auto v = std::make_unique<VarRef>();
    v->name = t.text;
    return v;
  }

  // 括号表达式：吃掉 '('，递归解析里面，再要求 ')'
  if (match(Tok::LParen)) {
    ExprPtr e = parseExpr();
    expect(Tok::RParen, "')'");
    return e;
  }

  error("这里需要一个表达式");
}

// ===========================================================================
// 模板 2：二元运算层级 —— 所有 + - * / 这类同级运算都长这个样子
//
// 注意 while 而不是 if：这样 1 - 2 - 3 才会解析成 ((1-2)-3)（左结合）。
// ===========================================================================

ExprPtr Parser::parseTerm() {
  ExprPtr lhs = parseFactor();

  while (check(Tok::Plus) || check(Tok::Minus)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseFactor();

    auto b = std::make_unique<Binary>();
    b->op = op;
    b->lhs = std::move(lhs);
    b->rhs = std::move(rhs);
    lhs = std::move(b); // 把刚建好的树当作下一轮的左操作数
  }

  return lhs;
}

// ===========================================================================
// 模板 3：语句块 —— 循环到 '}' 为止
// ===========================================================================

std::unique_ptr<Block> Parser::parseBlock() {
  expect(Tok::LBrace, "'{'");

  auto b = std::make_unique<Block>();
  while (!check(Tok::RBrace) && !check(Tok::Eof))
    b->stmts.push_back(parseStmt());

  expect(Tok::RBrace, "'}'");
  return b;
}

// ===========================================================================
// TODO(M1)：表达式。做完这些，--expr 的测试就能过。
// ===========================================================================

ExprPtr Parser::parseAssign() {
  ExprPtr lhs = parseLogicOr();

  if (match(Tok::Assign)) {
    auto a = std::make_unique<Assign>();
    a->target = std::move(lhs);
    a->value  = parseAssign();     // 递归！
    return a;
  }
  return lhs;
}
ExprPtr Parser::parseLogicOr() {
  ExprPtr lhs = parseLogicAnd();
  while (check(Tok::OrOr)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseLogicAnd();
    auto b = std::make_unique<Binary>();
    b->op = op; b->lhs = std::move(lhs); b->rhs = std::move(rhs);
    lhs = std::move(b);
  }
  return lhs;
}

ExprPtr Parser::parseLogicAnd() {
  ExprPtr lhs = parseEquality();
  while (check(Tok::AndAnd)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseEquality();
    auto b = std::make_unique<Binary>();
    b->op = op; b->lhs = std::move(lhs); b->rhs = std::move(rhs);
    lhs = std::move(b);
  }
  return lhs;
}

ExprPtr Parser::parseEquality() {
  ExprPtr lhs = parseComparison();
  while (check(Tok::Eq) || check(Tok::Ne)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseComparison();
    auto b = std::make_unique<Binary>();
    b->op = op; b->lhs = std::move(lhs); b->rhs = std::move(rhs);
    lhs = std::move(b);
  }
  return lhs;
}

ExprPtr Parser::parseComparison() {
  ExprPtr lhs = parseTerm();
  while (check(Tok::Lt) || check(Tok::Le) || check(Tok::Gt) || check(Tok::Ge)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseTerm();
    auto b = std::make_unique<Binary>();
    b->op = op; b->lhs = std::move(lhs); b->rhs = std::move(rhs);
    lhs = std::move(b);
  }
  return lhs;
}

ExprPtr Parser::parseFactor() {
  ExprPtr lhs = parseUnary();

  while (check(Tok::Star) || check(Tok::Slash) || check(Tok::Percent)) {
    const Tok op = advance().kind;
    ExprPtr rhs = parseUnary();

    auto b = std::make_unique<Binary>();
    b->op = op;
    b->lhs = std::move(lhs);
    b->rhs = std::move(rhs);
    lhs = std::move(b);
  }

  return lhs;
}
ExprPtr Parser::parseUnary() {
  if (check(Tok::Not) || check(Tok::Minus)) {
    const Tok op = advance().kind;
    auto u = std::make_unique<Unary>();
    u->op = op;
    u->operand = parseUnary();   // 递归调自己
    return u;
  }
  return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
  ExprPtr e = parsePrimary();

  while (match(Tok::LBracket)) {
    ExprPtr idx = parseExpr();              // 空 1：方括号里是任意表达式
    expect(Tok::RBracket, "']'");           // 空 2：右方括号

    auto ix = std::make_unique<Index>();
    ix->base  = std::move(e);
    ix->index = std::move(idx);
    e = std::move(ix);
  }

  return e;
}

// ===========================================================================
// TODO(M2)：语句 + 函数。做完这些，--ast 的测试就能过。
// ===========================================================================

StmtPtr Parser::parseStmt() {
  // 看当前 token 决定这是哪种语句。这就是文法里 stmt 那一行的分派。
  if (check(Tok::KwInt) || check(Tok::KwFloat) || check(Tok::KwVoid) ||
      check(Tok::KwShared))
    return parseVarDecl();

  // __syncthreads();
  if (check(Tok::KwSync)) {
    advance();
    expect(Tok::LParen, "'('");
    expect(Tok::RParen, "')'");
    expect(Tok::Semi, "';'");
    return std::make_unique<Sync>();
  }

  if (check(Tok::LBrace))
    return parseBlock();

  if (check(Tok::KwIf))
    return parseIf();

  if (check(Tok::KwWhile))
    return parseWhile();

  if (check(Tok::KwReturn))
    return parseReturn();

  if (check(Tok::KwPrint))
    return parsePrint();

  return parseExprStmt();
}

StmtPtr Parser::parseVarDecl() {
  // 文法：varDecl := '__shared__'? type IDENT ('[' INT ']')? ('=' expr)? ';'
  const bool shared = match(Tok::KwShared);
  const std::string type = parseType();
  const Token &name = expect(Tok::Ident, "变量名");

  auto d = std::make_unique<VarDecl>();
  d->type = type;
  d->name = name.text;
  d->isShared = shared;

  // 数组：int a[10];
  if (match(Tok::LBracket)) {
    const Token &size = expect(Tok::IntLit, "数组长度");
    d->arraySize = std::stoll(size.text);
    expect(Tok::RBracket, "']'");
  }

  // 初始化：int x = 42;
  if (match(Tok::Assign))
    d->init = parseExpr();

  expect(Tok::Semi, "';'");
  return d;
}

StmtPtr Parser::parseIf() {
  // 文法：ifStmt := 'if' '(' expr ')' stmt ('else' stmt)?
  expect(Tok::KwIf, "'if'");
  expect(Tok::LParen, "'('");

  auto s = std::make_unique<If>();
  s->cond = parseExpr();
  expect(Tok::RParen, "')'");

  s->then = parseStmt();
  if (match(Tok::KwElse))
    s->els = parseStmt();

  return s;
}

StmtPtr Parser::parseWhile() {
  // 文法：whileStmt := 'while' '(' expr ')' stmt
  expect(Tok::KwWhile, "'while'");
  expect(Tok::LParen, "'('");

  auto s = std::make_unique<While>();
  s->cond = parseExpr();
  expect(Tok::RParen, "')'");

  s->body = parseStmt();
  return s;
}

StmtPtr Parser::parseReturn() {
  // 文法：returnStmt := 'return' expr? ';'
  expect(Tok::KwReturn, "'return'");

  auto s = std::make_unique<Return>();
  // void 函数里可以写裸的 return;，所以值是可选的
  if (!check(Tok::Semi))
    s->value = parseExpr();

  expect(Tok::Semi, "';'");
  return s;
}

StmtPtr Parser::parsePrint() {
  // 文法：printStmt := 'print' '(' expr ')' ';'
  expect(Tok::KwPrint, "'print'");
  expect(Tok::LParen, "'('");

  auto s = std::make_unique<Print>();
  s->value = parseExpr();

  expect(Tok::RParen, "')'");
  expect(Tok::Semi, "';'");
  return s;
}

StmtPtr Parser::parseExprStmt() {
  // 文法：exprStmt := expr ';'
  auto s = std::make_unique<ExprStmt>();
  s->expr = parseExpr();
  expect(Tok::Semi, "';'");
  return s;
}

std::string Parser::parseType() {
  // 文法：type := 'int' | 'float' | 'void'
  // 注意关键字 token 吃掉后，返回的是类型名字符串，不是 token
  if (match(Tok::KwInt))
    return "int";
  if (match(Tok::KwFloat))
    return "float";
  if (match(Tok::KwVoid))
    return "void";
  error("这里需要一个类型（int / float / void）");
}

std::unique_ptr<FuncDecl> Parser::parseFuncDecl() {
  // 文法：funcDecl := '__global__'? type IDENT '(' paramList? ')' block
  auto f = std::make_unique<FuncDecl>();
  f->isKernel = match(Tok::KwGlobal);
  f->retType = parseType();
  f->name = expect(Tok::Ident, "函数名").text;

  expect(Tok::LParen, "'('");

  // 参数列表：和函数调用的实参列表套路完全一样
  if (!check(Tok::RParen)) {
    do {
      Param p;
      p.type = parseType();
      p.name = expect(Tok::Ident, "参数名").text;
      // int a[]：收到的是一个全局内存指针
      if (match(Tok::LBracket)) {
        expect(Tok::RBracket, "']'");
        p.isArray = true;
      }
      f->params.push_back(std::move(p));
    } while (match(Tok::Comma));
  }

  expect(Tok::RParen, "')'");

  f->body = parseBlock();
  return f;
}

} // namespace mc