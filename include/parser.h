#pragma once

#include "ast.h"
#include "token.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace mc {

// 语法错误，带位置信息
struct ParseError : std::runtime_error {
  int line;
  int col;
  ParseError(const std::string &msg, int l, int c)
      : std::runtime_error(msg), line(l), col(c) {}
};

// 递归下降解析器。
// 规则：文法里每个非终结符对应这里的一个函数。
class Parser {
public:
  explicit Parser(std::vector<Token> tokens);

  // 整个文件：一条条函数定义
  std::unique_ptr<Program> parseProgram();

  // 单个表达式，供 --expr 模式使用
  ExprPtr parseExpr();

  // --expr 模式下确认整个文件都被吃完了（后面没有多余 token）
  void expectEof();

private:
  // ---------- 基础设施（已给你实现） ----------
  const Token &peek(std::size_t k = 0) const;
  const Token &advance();
  bool check(Tok k) const;
  bool match(Tok k);
  const Token &expect(Tok k, const char *what);
  [[noreturn]] void error(const std::string &msg) const;

  // ---------- 表达式（按优先级从低到高） ----------
  ExprPtr parseAssign();
  ExprPtr parseLogicOr();
  ExprPtr parseLogicAnd();
  ExprPtr parseEquality();
  ExprPtr parseComparison();
  ExprPtr parseTerm();
  ExprPtr parseFactor();
  ExprPtr parseUnary();
  ExprPtr parsePostfix();
  ExprPtr parsePrimary();

  // ---------- 语句 ----------
  StmtPtr parseStmt();
  std::unique_ptr<Block> parseBlock();
  StmtPtr parseVarDecl();
  StmtPtr parseIf();
  StmtPtr parseWhile();
  StmtPtr parseReturn();
  StmtPtr parsePrint();
  StmtPtr parseExprStmt();

  // ---------- 顶层 ----------
  std::unique_ptr<FuncDecl> parseFuncDecl();
  std::string parseType();

  std::vector<Token> toks_;
  std::size_t pos_ = 0;
};

} // namespace mc