#include "ssa.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <stdexcept>

namespace mc {

namespace {

bool isBranch(const Instr &in) {
  return in.op == IROp::Br || in.op == IROp::Jmp;
}

bool isTerminator(const Instr &in) {
  return isBranch(in) || in.op == IROp::Ret;
}

// 临时变量（%t0、%t1...）天生只定义一次，不需要 SSA 化
bool isTemp(const std::string &name) {
  if (name.size() < 3 || name[0] != '%' || name[1] != 't')
    return false;
  for (std::size_t k = 2; k < name.size(); ++k)
    if (!std::isdigit(static_cast<unsigned char>(name[k])))
      return false;
  return true;
}

bool isReg(const std::string &s) { return !s.empty() && s[0] == '%'; }

} // namespace

// ===========================================================================
// 1. 建 CFG
// ===========================================================================

CFG buildCFG(const IRFunction &f) {
  CFG cfg;
  const std::vector<Instr> &code = f.code;
  if (code.empty())
    return cfg;

  // ---- 找"块首"：函数开头、标签、以及跳转之后的那条 ----
  std::vector<bool> leader(code.size(), false);
  leader[0] = true;
  for (std::size_t k = 0; k < code.size(); ++k) {
    if (code[k].op == IROp::Label)
      leader[k] = true;
    if (k > 0 && isTerminator(code[k - 1]))
      leader[k] = true;
  }

  // ---- 切块 ----
  std::map<std::string, int> labelToBlock;
  for (std::size_t k = 0; k < code.size(); ++k) {
    if (!leader[k])
      continue;

    BasicBlock b;
    if (code[k].op == IROp::Label) {
      b.label = code[k].dst;
      ++k;
      // 连续的标签（空块）也要占位
      while (k < code.size() && code[k].op == IROp::Label) {
        b.label = code[k].dst;
        ++k;
      }
      --k;
    } else {
      b.label = "B" + std::to_string(cfg.blocks.size());
    }
    labelToBlock[b.label] = static_cast<int>(cfg.blocks.size());
    cfg.blocks.push_back(std::move(b));
  }

  // ---- 把指令填进块里 ----
  int cur = -1;
  for (std::size_t k = 0; k < code.size(); ++k) {
    if (leader[k]) {
      ++cur;
      if (code[k].op == IROp::Label)
        continue;
    }
    if (cur >= 0 && code[k].op != IROp::Label)
      cfg.blocks[static_cast<std::size_t>(cur)].instrs.push_back(code[k]);
  }

  // ---- 连边 ----
  for (std::size_t b = 0; b < cfg.blocks.size(); ++b) {
    BasicBlock &bb = cfg.blocks[b];
    if (bb.instrs.empty())
      continue;
    const Instr &last = bb.instrs.back();

    if (last.op == IROp::Br) {
      if (labelToBlock.count(last.target))
        bb.succs.push_back(labelToBlock[last.target]);
      if (labelToBlock.count(last.target2))
        bb.succs.push_back(labelToBlock[last.target2]);
    } else if (last.op == IROp::Jmp) {
      if (labelToBlock.count(last.target))
        bb.succs.push_back(labelToBlock[last.target]);
    } else if (!isTerminator(last)) {
      // 自然下落
      if (b + 1 < cfg.blocks.size())
        bb.succs.push_back(static_cast<int>(b + 1));
    }
  }

  for (std::size_t b = 0; b < cfg.blocks.size(); ++b)
    for (int s : cfg.blocks[b].succs)
      cfg.blocks[static_cast<std::size_t>(s)].preds.push_back(static_cast<int>(b));

  cfg.entry = 0;
  return cfg;
}

// ===========================================================================
// 2. 支配树 + 支配边界
// ===========================================================================

DomInfo computeDominators(const CFG &cfg) {
  const std::size_t n = cfg.blocks.size();
  DomInfo info;
  info.dom.assign(n, {});
  info.idom.assign(n, -1);
  info.df.assign(n, {});
  info.children.assign(n, {});
  if (n == 0)
    return info;

  // 迭代求不动点：dom[b] = {b} ∪ (所有前驱的 dom 交集)
  std::set<int> all;
  for (std::size_t k = 0; k < n; ++k)
    all.insert(static_cast<int>(k));

  for (std::size_t k = 0; k < n; ++k)
    info.dom[k] = all;
  info.dom[static_cast<std::size_t>(cfg.entry)] = {cfg.entry};

  bool changed = true;
  while (changed) {
    changed = false;
    for (std::size_t b = 0; b < n; ++b) {
      if (static_cast<int>(b) == cfg.entry || cfg.blocks[b].preds.empty())
        continue;

      std::set<int> newSet = info.dom[static_cast<std::size_t>(cfg.blocks[b].preds[0])];
      for (std::size_t p = 1; p < cfg.blocks[b].preds.size(); ++p) {
        std::set<int> tmp;
        const std::set<int> &other =
            info.dom[static_cast<std::size_t>(cfg.blocks[b].preds[p])];
        std::set_intersection(newSet.begin(), newSet.end(), other.begin(),
                              other.end(), std::inserter(tmp, tmp.end()));
        newSet = std::move(tmp);
      }
      newSet.insert(static_cast<int>(b));

      if (newSet != info.dom[b]) {
        info.dom[b] = std::move(newSet);
        changed = true;
      }
    }
  }

  // 直接支配者：dom[b] 里除自己之外"最深"的那个
  for (std::size_t b = 0; b < n; ++b) {
    if (static_cast<int>(b) == cfg.entry)
      continue;
    int best = -1;
    for (int d : info.dom[b]) {
      if (d == static_cast<int>(b))
        continue;
      if (best < 0 || info.dom[static_cast<std::size_t>(d)].size() >
                          info.dom[static_cast<std::size_t>(best)].size())
        best = d;
    }
    info.idom[b] = best;
  }

  for (std::size_t b = 0; b < n; ++b)
    if (info.idom[b] >= 0)
      info.children[static_cast<std::size_t>(info.idom[b])].push_back(
          static_cast<int>(b));

  // 支配边界：对每个多前驱的块 b，从每个前驱往上走，直到 b 的直接支配者
  for (std::size_t b = 0; b < n; ++b) {
    if (cfg.blocks[b].preds.size() < 2)
      continue;
    for (int p : cfg.blocks[b].preds) {
      int runner = p;
      while (runner >= 0 && runner != info.idom[b]) {
        info.df[static_cast<std::size_t>(runner)].insert(static_cast<int>(b));
        runner = info.idom[static_cast<std::size_t>(runner)];
      }
    }
  }

  return info;
}

// ===========================================================================
// 3. SSA 化
// ===========================================================================

IRFunction toSSA(const IRFunction &f) {
  CFG cfg = buildCFG(f);
  if (cfg.blocks.empty())
    return f;

  const DomInfo dom = computeDominators(cfg);
  const std::size_t n = cfg.blocks.size();

  // ---- 统计每个变量定义在哪些块里 ----
  std::map<std::string, std::set<int>> defBlocks;
  for (std::size_t b = 0; b < n; ++b)
    for (const Instr &in : cfg.blocks[b].instrs) {
      // Store 的 dst 是数组名，不是"产生一个新值"，不能算作变量的定义
      if (in.op == IROp::Store)
        continue;
      if (!in.dst.empty() && isReg(in.dst) && !isTemp(in.dst))
        defBlocks[in.dst].insert(static_cast<int>(b));
    }

  // 参数在入口块定义
  for (const IRParam &p : f.params)
    if (isReg(p.name) && !isTemp(p.name))
      defBlocks[p.name].insert(cfg.entry);

  // ---- 活性分析：只在"变量活着"的块插 phi（pruned SSA）----
  // 没做这一步的话，循环体内声明的变量会被错误地在循环头插 phi，
  // 而它的某个前驱根本没有定义过它 —— 生成的 SSA 就是非法的。
  std::vector<std::set<std::string>> use(n), def(n), liveIn(n), liveOut(n);
  for (std::size_t b = 0; b < n; ++b) {
    for (const Instr &in : cfg.blocks[b].instrs) {
      auto addUse = [&](const std::string &op) {
        if (isReg(op) && !isTemp(op))
          use[b].insert(op);
      };
      addUse(in.a);
      addUse(in.b);
      for (const std::string &g : in.args)
        addUse(g);
      if (!in.dst.empty() && isReg(in.dst) && !isTemp(in.dst))
        def[b].insert(in.dst);
    }
  }

  {
    bool changed = true;
    while (changed) {
      changed = false;
      for (std::size_t b = n; b-- > 0;) {
        std::set<std::string> out;
        for (int s : cfg.blocks[b].succs)
          out.insert(liveIn[static_cast<std::size_t>(s)].begin(),
                     liveIn[static_cast<std::size_t>(s)].end());

        std::set<std::string> in = use[b];
        for (const std::string &v : out)
          if (!def[b].count(v))
            in.insert(v);

        if (out != liveOut[b] || in != liveIn[b]) {
          liveOut[b] = std::move(out);
          liveIn[b] = std::move(in);
          changed = true;
        }
      }
    }
  }

  // ---- 插 phi：沿支配边界传播 ----
  std::map<std::string, std::set<int>> hasPhi;
  for (auto &kv : defBlocks) {
    const std::string &v = kv.first;
    if (kv.second.size() < 2)
      continue; // 只定义一次，不用 phi

    std::vector<int> work(kv.second.begin(), kv.second.end());
    while (!work.empty()) {
      int b = work.back();
      work.pop_back();

      for (int d : dom.df[static_cast<std::size_t>(b)]) {
        if (hasPhi[v].count(d))
          continue;

        // pruned SSA：这个变量在那个块入口还得是"活的"，否则插了也没人用
        if (!liveIn[static_cast<std::size_t>(d)].count(v))
          continue;

        Instr phi;
        phi.op = IROp::Phi;
        phi.dst = v;
        for (int p : cfg.blocks[static_cast<std::size_t>(d)].preds)
          phi.phiPreds.push_back(cfg.blocks[static_cast<std::size_t>(p)].label);
        phi.args.assign(phi.phiPreds.size(), ""); // 先占位，重命名时再填

        cfg.blocks[static_cast<std::size_t>(d)].instrs.insert(
            cfg.blocks[static_cast<std::size_t>(d)].instrs.begin(), phi);
        hasPhi[v].insert(d);

        if (!defBlocks[v].count(d))
          work.push_back(d);
      }
    }
  }

  // ---- 重命名：沿支配树 DFS，每遇到一次定义就换一个新名字 ----
  std::map<std::string, std::vector<std::string>> stacks;
  std::map<std::string, int> counter;
  // 记录"离开某个块时，每个变量当前的名字"，供 phi 填操作数
  std::vector<std::map<std::string, std::string>> outValue(n);

  for (const IRParam &p : f.params)
    if (defBlocks.count(p.name) && defBlocks[p.name].size() >= 2)
      stacks[p.name].push_back(p.name);

  auto newName = [&](const std::string &v) {
    return v + "." + std::to_string(++counter[v]);
  };
  auto lookupUse = [&](const std::string &op) -> std::string {
    auto it = stacks.find(op);
    if (it != stacks.end() && !it->second.empty())
      return it->second.back();
    return op;
  };

  std::vector<std::string> paramNames;
  for (const IRParam &p : f.params)
    paramNames.push_back(p.name);

  // 递归函数用 std::function 包一层
  std::function<void(int)> renameBlock = [&](int b) {
    BasicBlock &bb = cfg.blocks[static_cast<std::size_t>(b)];
    std::vector<std::string> pushed; // 本块推入了哪些变量，退出时要弹掉

    // phi 先定义
    for (Instr &in : bb.instrs) {
      if (in.op != IROp::Phi)
        continue;
      const std::string nn = newName(in.dst);
      stacks[in.dst].push_back(nn);
      pushed.push_back(in.dst);
      in.dst = nn;
    }

    // 普通指令：先改用途，再改定义
    for (Instr &in : bb.instrs) {
      if (in.op == IROp::Phi)
        continue;

      // Load 的 a 是数组名，不是普通变量，不能重命名
      if (isReg(in.a) && in.op != IROp::Load)
        in.a = lookupUse(in.a);
      if (isReg(in.b))
        in.b = lookupUse(in.b);
      for (std::string &arg : in.args)
        if (isReg(arg))
          arg = lookupUse(arg);

      // Store 的 dst 是数组名，同样不能重命名
      if (in.op != IROp::Store && !in.dst.empty() && isReg(in.dst) &&
          !isTemp(in.dst) && defBlocks.count(in.dst) &&
          defBlocks[in.dst].size() >= 2) {
        const std::string nn = newName(in.dst);
        stacks[in.dst].push_back(nn);
        pushed.push_back(in.dst);
        in.dst = nn;
      }
    }

    // 记下离开本块时每个变量的名字
    for (auto &kv : stacks)
      if (!kv.second.empty())
        outValue[static_cast<std::size_t>(b)][kv.first] = kv.second.back();

    for (int c : dom.children[static_cast<std::size_t>(b)])
      renameBlock(c);

    // 退出：弹掉本块推入的名字
    for (auto it = pushed.rbegin(); it != pushed.rend(); ++it)
      stacks[*it].pop_back();
  };

  renameBlock(cfg.entry);

  // ---- 回填 phi 的操作数：第 i 个操作数来自第 i 个前驱 ----
  for (std::size_t b = 0; b < n; ++b) {
    BasicBlock &bb = cfg.blocks[b];

    // 重新找回每个 phi 对应的原变量名（去掉 .N 后缀）
    for (Instr &in : bb.instrs) {
      if (in.op != IROp::Phi)
        continue;
      const std::string base = in.dst.substr(0, in.dst.find('.'));

      for (std::size_t k = 0; k < in.phiPreds.size(); ++k) {
        const std::string &predLabel = in.phiPreds[k];
        int pred = -1;
        for (std::size_t q = 0; q < n; ++q)
          if (cfg.blocks[q].label == predLabel) {
            pred = static_cast<int>(q);
            break;
          }

        if (pred >= 0 && outValue[static_cast<std::size_t>(pred)].count(base))
          in.args[k] = outValue[static_cast<std::size_t>(pred)][base];
        else
          in.args[k] = base; // 兜底：没有定义时用原名字
      }
    }
  }

  // ---- 拼回一维指令流 ----
  IRFunction out;
  out.name = f.name;
  out.retType = f.retType;
  out.isKernel = f.isKernel;
  out.types = f.types; // 类型信息要带过去，LLVM 生成时要用

  for (const IRParam &p : f.params) {
    const std::string use = lookupUse(p.name); // 参数名本身不换，保持签名
    (void)use;
    out.params.push_back(p);
  }

  for (std::size_t b = 0; b < n; ++b) {
    Instr lb;
    lb.op = IROp::Label;
    lb.dst = cfg.blocks[b].label;
    out.code.push_back(lb);
    for (const Instr &in : cfg.blocks[b].instrs)
      out.code.push_back(in);
  }

  return out;
}

} // namespace mc