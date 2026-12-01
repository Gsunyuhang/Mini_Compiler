#pragma once

#include "ir.h"

#include <memory>
#include <string>
#include <vector>

namespace mc {

// 一个 pass 就是"遍历一遍 IR，可能改写它"，并报告自己有没有改东西。
// 返回 true 表示 IR 变了——上层据此决定要不要再跑一遍。
class Pass {
public:
  virtual ~Pass() = default;
  virtual std::string name() const = 0;
  virtual bool run(IRFunction &fn) = 0;
};

// 常量折叠：两个操作数都是字面量时，编译期直接算出来
class ConstantFoldPass : public Pass {
public:
  std::string name() const override { return "constant-fold"; }
  bool run(IRFunction &fn) override;
};

// 死代码消除：结果从没被用过、又没有副作用的指令，删掉
class DCEPass : public Pass {
public:
  std::string name() const override { return "dce"; }
  bool run(IRFunction &fn) override;
};

class PassManager {
public:
  void add(std::unique_ptr<Pass> p) { passes_.push_back(std::move(p)); }

  // 反复跑所有 pass，直到某一轮没有人改动（不动点）
  bool run(IRFunction &fn);

  std::size_t size() const { return passes_.size(); }

private:
  std::vector<std::unique_ptr<Pass>> passes_;
};

// 按名字装配一套默认 pass：{"constant-fold", "dce"}
PassManager defaultPasses();

// 对一个程序里所有函数跑优化
bool optimize(IRProgram &prog);

} // namespace mc