#pragma once

#include "value.h"

#include <string>
#include <unordered_map>

namespace mc {

// 运行时环境：一张"名字 -> 值"的表，带父指针。
// 和语义分析时的作用域是同一个思路，只不过这里存的是运行时的值。
class Env {
public:
  explicit Env(Env *parent = nullptr) : parent_(parent) {}

  // 从内往外找，返回指针是为了能改写（赋值的左边）
  Value *find(const std::string &name);

  // 在当前层定义一个新变量
  void define(const std::string &name, Value v);

private:
  std::unordered_map<std::string, Value> vars_;
  Env *parent_;
};

} // namespace mc