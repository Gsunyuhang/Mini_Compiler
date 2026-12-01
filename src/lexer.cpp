#include "lexer.h"

#include <cctype>
#include <stdexcept>
#include <utility>

namespace mc {

Lexer::Lexer(std::string source) : src_(std::move(source)) {}

char Lexer::peek(std::size_t k) const {
  if (pos_ + k >= src_.size())
    return '\0';
  return src_[pos_ + k];
}

char Lexer::advance() {
  const char c = src_[pos_++];
  if (c == '\n') {
    ++line_;
    col_ = 1;
  } else {
    ++col_;
  }
  return c;
}

bool Lexer::match(char expected) {
  if (peek() == expected) {
    advance();
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// 主循环：跳过空白/注释 -> 判断下一个 token 种类 -> 分工给专门的扫描函数
// 这一部分是给你写好的，不用改（除非你想重构）。
// ---------------------------------------------------------------------------
std::vector<Token> Lexer::tokenize() {
  std::vector<Token> out;

  for (;;) {
    skipSpaceAndComments();

    if (atEnd()) {
      Token eof;
      eof.kind = Tok::Eof;
      eof.line = line_;
      eof.col = col_;
      out.push_back(eof);
      return out;
    }

    const unsigned char c = static_cast<unsigned char>(peek());

    // 数字开头 -> 数字字面量
    if (std::isdigit(c)) {
      out.push_back(scanNumber());
      continue;
    }

    // 字母或下划线开头 -> 标识符 / 关键字
    if (std::isalpha(c) || c == '_') {
      out.push_back(scanIdentOrKeyword());
      continue;
    }

    // 剩下的都是单字符或双字符的运算符、分隔符
    Token t;
    t.line = line_;
    t.col = col_;

    switch (peek()) {
    case '+': advance(); t.kind = Tok::Plus;    t.text = "+"; break;
    case '-': advance(); t.kind = Tok::Minus;   t.text = "-"; break;
    case '*': advance(); t.kind = Tok::Star;    t.text = "*"; break;
    case '/': advance(); t.kind = Tok::Slash;   t.text = "/"; break;
    case '%': advance(); t.kind = Tok::Percent; t.text = "%"; break;

    case '(': advance(); t.kind = Tok::LParen;   t.text = "("; break;
    case ')': advance(); t.kind = Tok::RParen;   t.text = ")"; break;
    case '{': advance(); t.kind = Tok::LBrace;   t.text = "{"; break;
    case '}': advance(); t.kind = Tok::RBrace;   t.text = "}"; break;
    case '[': advance(); t.kind = Tok::LBracket; t.text = "["; break;
    case ']': advance(); t.kind = Tok::RBracket; t.text = "]"; break;
    case ';': advance(); t.kind = Tok::Semi;     t.text = ";"; break;
    case ',': advance(); t.kind = Tok::Comma;    t.text = ","; break;
    case '.': advance(); t.kind = Tok::Dot;      t.text = "."; break;

    case '=':
      advance();
      if (match('=')) { t.kind = Tok::Eq;     t.text = "=="; }
      else            { t.kind = Tok::Assign; t.text = "=";  }
      break;

    case '!':
      advance();
      if (match('=')) { t.kind = Tok::Ne;  t.text = "!="; }
      else            { t.kind = Tok::Not; t.text = "!";  }
      break;

    case '<':
      advance();
      if (match('=')) { t.kind = Tok::Le; t.text = "<="; }
      else            { t.kind = Tok::Lt; t.text = "<";  }
      break;

    case '>':
      advance();
      if (match('=')) { t.kind = Tok::Ge; t.text = ">="; }
      else            { t.kind = Tok::Gt; t.text = ">";  }
      break;

    case '&':
      advance();
      if (match('&')) { t.kind = Tok::AndAnd; t.text = "&&"; }
      else throw LexError("单个 '&' 不支持，请用 '&&'", t.line, t.col);
      break;

    case '|':
      advance();
      if (match('|')) { t.kind = Tok::OrOr; t.text = "||"; }
      else throw LexError("单个 '|' 不支持，请用 '||'", t.line, t.col);
      break;

    default:
      throw LexError(std::string("非法字符 '") + peek() + "'", t.line, t.col);
    }

    out.push_back(t);
  }
}

// ---------------------------------------------------------------------------
// W1-1：跳过空白和注释
// 空白部分已经写好了，你只需要补注释部分。
// ---------------------------------------------------------------------------
void Lexer::skipSpaceAndComments() {
  for (;;) {
    // 1) 空白（空格、\t、\r、\n）—— 已给出
    while (!atEnd() && std::isspace(static_cast<unsigned char>(peek())))
      advance();

       // 2) 行注释  // ...
    if (peek() == '/' && peek(1) == '/') {
      advance();                                  // 吃第一个 '/'
      advance();                                  // 吃第二个 '/'
      while (!atEnd() && peek() != '\n')
        advance();                                // 一直吃到行尾，不吃 '\n'
      continue;                                   // 回到顶部，重新跳空白
    }

    // 3) 块注释  /* ... */
    if (peek() == '/' && peek(1) == '*') {
      const int startLine = line_;                // 记下起点，报错要用
      const int startCol  = col_;
      advance();                                  // 吃 '/'
      advance();                                  // 吃 '*'

      bool closed = false;
      while (!atEnd()) {
        if (peek() == '*' && peek(1) == '/') {    // 找到结束标记
          advance();
          advance();
          closed = true;
          break;
        }
        advance();                                // 跨行也没关系，advance 会更新行号
      }

      if (!closed)
        throw LexError("块注释没有闭合", startLine, startCol);

      continue;                                   // 回到顶部
    }

    // 4) 两个都不是，说明后面没有注释了
    break;
  }
}

// ---------------------------------------------------------------------------
// W1-2：扫描数字
// ---------------------------------------------------------------------------
Token Lexer::scanNumber() {
 Token t;
 t.line=line_;
 t.col=col_;
 const std::size_t begin=pos_;


 while(std::isdigit(static_cast<unsigned char>(peek())))
 advance();
 if(peek()=='.'){
if(!std::isdigit(static_cast<unsigned char>(peek(1))))
throw LexError("小数点后缺少数字", t.line, t.col);
advance();
while(std::isdigit(static_cast<unsigned char>(peek())))
advance();
t.kind=Tok::FloatLit;
 }else
 t.kind=Tok::IntLit;

t.text=src_.substr(begin,pos_-begin);
return t;}

// ---------------------------------------------------------------------------
// W1-3：扫描标识符或关键字
// ---------------------------------------------------------------------------
Token Lexer::scanIdentOrKeyword(){
Token t;
t.line=line_;
t.col=col_;
const std::size_t begin=pos_;

while(!atEnd()){
const unsigned char c=static_cast <unsigned char>(peek());
if(std::isalnum(c)||c=='_')
advance();
else
break;
}
t.text=src_.substr(begin,pos_-begin);
t.kind=keywordOrIdent(t.text);
return t;
}
} // namespace mc