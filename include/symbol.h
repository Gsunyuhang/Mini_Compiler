#pragma once

#include "type.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace mc {

// 符号表里的一条记录：一个变量、一个参数，或者一个函数。
struct Symbol {
  enum class Kind { Var, Func };

  Kind kind = Kind::Var;
  std::string name;

  // 变量 / 参数
  Type type = Type::Unknown;      // int / float / int[] ...
  long long arraySize = -1;       // 数组长度；非数组为 -1

  // 函数
  Type retType = Type::Unknown;
  std::vector<Type> params;
};

// 一个作用域。每个 { } 是一个新作用域，函数体也是。
class Scope {
public:
  explicit Scope(Scope *parent = nullptr) : parent_(parent) {}

  Scope *parent() const { return parent_; }

  // 只看本层
  Symbol *lookupLocal(const std::string &name);

  // 从本层开始，一层层往外找
  Symbol *lookup(const std::string &name);

  // 声明一个新符号。本层已存在同名则返回 false（重复定义）。
  bool declare(const Symbol &sym);

private:
  std::unordered_map<std::string, Symbol> names_;
  Scope *parent_;
};

} // namespace mc