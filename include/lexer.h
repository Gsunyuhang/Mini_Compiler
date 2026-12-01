#pragma once

#include "token.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace mc {

// 词法错误，带位置信息。main 会打印成 "lex error at 1:5: ..."
struct LexError : std::runtime_error {
  int line;
  int col;
  LexError(const std::string &msg, int l, int c)
      : std::runtime_error(msg), line(l), col(c) {}
};

class Lexer {
public:
  explicit Lexer(std::string source);

  // 扫描整个输入，返回 token 序列，最后一个一定是 Tok::Eof。
  // 遇到非法字符抛 LexError。
  std::vector<Token> tokenize();

private:
  // ---------- 基础设施（已给你实现好） ----------
  bool atEnd() const { return pos_ >= src_.size(); }

  // 看第 k 个字符，不移动位置。越界返回 '\0'。
  char peek(std::size_t k = 0) const;

  // 吃掉当前字符并返回它。遇到 '\n' 会自动更新 line_ / col_。
  char advance();

  // 如果下一个字符是 expected，就吃掉它并返回 true，否则不动、返回 false。
  bool match(char expected);

  // ---------- W1 要你实现的部分 ----------
  void skipSpaceAndComments(); // 空白已经写好，注释部分留给你
  Token scanNumber();          // 数字：整数 / 浮点
  Token scanIdentOrKeyword();  // 标识符或关键字

  std::string src_;
  std::size_t pos_ = 0;
  int line_ = 1;
  int col_ = 1;
};

} // namespace mc