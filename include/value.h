#pragma once

#include "type.h"

#include <string>
#include <vector>

namespace mc {

// 运行时的值。
// 用"标签 + 各类型字段"的写法，直白好懂；
// 真实实现常用 std::variant 或 NaN-boxing，原理一样。
struct Value {
  Type type = Type::Void;

  long long i = 0;          // Int
  double f = 0.0;           // Float
  bool b = false;           // Bool
  std::vector<Value> elems; // 数组

  static Value fromInt(long long v);
  static Value fromFloat(double v);
  static Value fromBool(bool v);
  static Value arrayOf(Type elemType, long long size);

  double asDouble() const; // Int/Float -> double
  std::string toString() const;
};

} // namespace mc