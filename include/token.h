#pragma once

#include <string>
#include <string_view>

namespace mc {

// 所有 token 的种类。
// 加新关键字时，这里加枚举值、token.cpp 里加名字和关键字映射。
enum class Tok {
  // ---- 字面量与标识符 ----
  IntLit,   // 42
  FloatLit, // 3.14
  Ident,    // fib

  // ---- 关键字 ----
  KwInt,
  KwFloat,
  KwVoid,
  KwIf,
  KwElse,
  KwWhile,
  KwFor,
  KwReturn,
  KwPrint,
  KwBreak,
  KwContinue,

  // ---- CUDA 关键字（项目 A）----
  KwGlobal,      // __global__
  KwShared,      // __shared__
  KwSync,        // __syncthreads

  // ---- 运算符 ----
  Plus,     // +
  Minus,    // -
  Star,     // *
  Slash,    // /
  Percent,  // %
  Assign,   // =
  Eq,       // ==
  Ne,       // !=
  Lt,       // <
  Le,       // <=
  Gt,       // >
  Ge,       // >=
  AndAnd,   // &&
  OrOr,     // ||
  Not,      // !

  // ---- 分隔符 ----
  LParen,   // (
  RParen,   // )
  LBrace,   // {
  RBrace,   // }
  LBracket, // [
  RBracket, // ]
  Semi,     // ;
  Comma,    // ,
  Dot,      // .   （threadIdx.x 用）

  // ---- 其他 ----
  Eof,      // 输入结束
  Unknown
};

struct Token {
  Tok kind = Tok::Unknown;
  std::string text; // 原始词素；Eof 时为空
  int line = 1;     // 从 1 开始
  int col = 1;      // 从 1 开始，按字符计
};

// 枚举转名字。打印和测试比对都靠它，别随便改。
const char *tokName(Tok k);

// 关键字查表：不是关键字就返回 Tok::Ident
Tok keywordOrIdent(std::string_view s);

// 运算符枚举还原成符号：Tok::Plus -> "+"
const char *opSymbol(Tok k);

} // namespace mc