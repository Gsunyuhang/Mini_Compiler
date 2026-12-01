#include "type.h"

namespace mc {

const char *typeName(Type t) {
  switch (t) {
  case Type::Unknown:    return "unknown";
  case Type::Error:      return "<error>";
  case Type::Void:       return "void";
  case Type::Bool:       return "bool";
  case Type::Int:        return "int";
  case Type::Float:      return "float";
  case Type::IntArray:   return "int[]";
  case Type::FloatArray: return "float[]";
  }
  return "unknown";
}

bool isNumeric(Type t) { return t == Type::Int || t == Type::Float; }

bool isArray(Type t) { return t == Type::IntArray || t == Type::FloatArray; }

bool isError(Type t) { return t == Type::Error || t == Type::Unknown; }

Type elemType(Type t) {
  if (t == Type::IntArray)
    return Type::Int;
  if (t == Type::FloatArray)
    return Type::Float;
  return Type::Unknown;
}

bool assignable(Type target, Type value) {
  if (isError(target) || isError(value))
    return true; // 已经报过错，别再连环报
  if (target == value)
    return true;
  if (target == Type::Float && value == Type::Int)
    return true; // int 可以隐式转 float
  return false;
}

Type promote(Type a, Type b) {
  if (isError(a) || isError(b))
    return Type::Error;
  if (a == Type::Float || b == Type::Float)
    return Type::Float;
  if (a == Type::Int && b == Type::Int)
    return Type::Int;
  return Type::Unknown;
}

} // namespace mc