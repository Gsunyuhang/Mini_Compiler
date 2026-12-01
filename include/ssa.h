#pragma once

#include "ir.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace mc {

// 基本块：一段"从头到尾顺序执行、中间没有跳转进来"的指令。
// 指令流里，块的分界点是：函数开头、标签、以及任何跳转/返回之后。
struct BasicBlock {
  std::string label;
  std::vector<Instr> instrs; // 不含 Label 指令，标签存在 label 里
  std::vector<int> preds;
  std::vector<int> succs;
};

struct CFG {
  std::vector<BasicBlock> blocks;
  int entry = 0;
};

// 把一维指令流切成基本块，并连好前驱/后继。
CFG buildCFG(const IRFunction &f);

// 支配关系：dom[b] = 能到达 b 的所有路径都必须经过的块集合
struct DomInfo {
  std::vector<std::set<int>> dom;   // dom[b] 含 b 自己
  std::vector<int> idom;            // 直接支配者，entry 为 -1
  std::vector<std::set<int>> df;    // 支配边界
  std::vector<std::vector<int>> children; // 支配树的子节点
};

DomInfo computeDominators(const CFG &cfg);

// 把函数改写成 SSA 形式：每个变量只定义一次，循环处的变量用 phi 合并。
IRFunction toSSA(const IRFunction &f);

} // namespace mc