#include "value.h"

#include <cstdio>

namespace mc {

Value Value::fromInt(long long v) {
  Value r;
  r.type = Type::Int;
  r.i = v;
  return r;
}

Value Value::fromFloat(double v) {
  Value r;
  r.type = Type::Float;
  r.f = v;
  return r;
}

Value Value::fromBool(bool v) {
  Value r;
  r.type = Type::Bool;
  r.b = v;
  return r;
}

Value Value::arrayOf(Type elemType, long long size) {
  Value r;
  r.type = (elemType == Type::Float) ? Type::FloatArray : Type::IntArray;
  r.elems.assign(static_cast<std::size_t>(size),
                 elemType == Type::Float ? Value::fromFloat(0.0)
                                         : Value::fromInt(0));
  return r;
}

double Value::asDouble() const {
  if (type == Type::Float)
    return f;
  return static_cast<double>(i);
}

std::string Value::toString() const {
  char buf[64];
  switch (type) {
  case Type::Int:
    return std::to_string(i);
  case Type::Float:
    std::snprintf(buf, sizeof(buf), "%g", f);
    return buf;
  case Type::Bool:
    return b ? "true" : "false";
  case Type::IntArray:
  case Type::FloatArray:
    return "<array[" + std::to_string(elems.size()) + "]>";
  default:
    return "<void>";
  }
}

} // namespace mc