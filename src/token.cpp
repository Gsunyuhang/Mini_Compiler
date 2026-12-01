#include "token.h"

namespace mc {

const char *tokName(Tok k) {
  switch (k) {
  case Tok::IntLit:     return "IntLit";
  case Tok::FloatLit:   return "FloatLit";
  case Tok::Ident:      return "Ident";

  case Tok::KwInt:      return "KwInt";
  case Tok::KwFloat:    return "KwFloat";
  case Tok::KwVoid:     return "KwVoid";
  case Tok::KwIf:       return "KwIf";
  case Tok::KwElse:     return "KwElse";
  case Tok::KwWhile:    return "KwWhile";
  case Tok::KwFor:      return "KwFor";
  case Tok::KwReturn:   return "KwReturn";
  case Tok::KwPrint:    return "KwPrint";
  case Tok::KwBreak:    return "KwBreak";
  case Tok::KwContinue: return "KwContinue";

  case Tok::Plus:       return "Plus";
  case Tok::Minus:      return "Minus";
  case Tok::Star:       return "Star";
  case Tok::Slash:      return "Slash";
  case Tok::Percent:    return "Percent";
  case Tok::Assign:     return "Assign";
  case Tok::Eq:         return "Eq";
  case Tok::Ne:         return "Ne";
  case Tok::Lt:         return "Lt";
  case Tok::Le:         return "Le";
  case Tok::Gt:         return "Gt";
  case Tok::Ge:         return "Ge";
  case Tok::AndAnd:     return "AndAnd";
  case Tok::OrOr:       return "OrOr";
  case Tok::Not:        return "Not";

  case Tok::LParen:     return "LParen";
  case Tok::RParen:     return "RParen";
  case Tok::LBrace:     return "LBrace";
  case Tok::RBrace:     return "RBrace";
  case Tok::LBracket:   return "LBracket";
  case Tok::RBracket:   return "RBracket";
  case Tok::Semi:       return "Semi";
  case Tok::Comma:      return "Comma";
  case Tok::Dot:        return "Dot";

  case Tok::KwGlobal:   return "KwGlobal";
  case Tok::KwShared:   return "KwShared";
  case Tok::KwSync:     return "KwSync";

  case Tok::Eof:        return "Eof";
  case Tok::Unknown:    return "Unknown";
  }
  return "Unknown";
}

const char *opSymbol(Tok k) {
  switch (k) {
  case Tok::Plus:    return "+";
  case Tok::Minus:   return "-";
  case Tok::Star:    return "*";
  case Tok::Slash:   return "/";
  case Tok::Percent: return "%";
  case Tok::Eq:      return "==";
  case Tok::Ne:      return "!=";
  case Tok::Lt:      return "<";
  case Tok::Le:      return "<=";
  case Tok::Gt:      return ">";
  case Tok::Ge:      return ">=";
  case Tok::AndAnd:  return "&&";
  case Tok::OrOr:    return "||";
  case Tok::Not:     return "!";
  default:           return "?";
  }
}

Tok keywordOrIdent(std::string_view s) {
  if (s == "__global__")    return Tok::KwGlobal;
  if (s == "__shared__")    return Tok::KwShared;
  if (s == "__syncthreads") return Tok::KwSync;
  if (s == "int")      return Tok::KwInt;
  if (s == "float")    return Tok::KwFloat;
  if (s == "void")     return Tok::KwVoid;
  if (s == "if")       return Tok::KwIf;
  if (s == "else")     return Tok::KwElse;
  if (s == "while")    return Tok::KwWhile;
  if (s == "for")      return Tok::KwFor;
  if (s == "return")   return Tok::KwReturn;
  if (s == "print")    return Tok::KwPrint;
  if (s == "break")    return Tok::KwBreak;
  if (s == "continue") return Tok::KwContinue;
  return Tok::Ident;
}

} // namespace mc