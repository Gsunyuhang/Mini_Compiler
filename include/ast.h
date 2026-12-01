#pragma once

#include "token.h"
#include "type.h"

#include <memory>
#include <ostream>
#include <string>
#include <vector>

namespace mc {

// 打印一行：缩进 + 文本
inline void dumpLine(std::ostream &os, int ind, const std::string &s) {
  os << std::string(static_cast<std::size_t>(ind), ' ') << s << '\n';
}

// ===========================================================================
// 表达式节点
// ===========================================================================
struct Expr {
  virtual ~Expr() = default;
  virtual void dump(std::ostream &os, int ind) const = 0;

  // W3：语义分析推导出来的类型。语法分析阶段是 Unknown。
  Type type = Type::Unknown;
};
using ExprPtr = std::unique_ptr<Expr>;

struct IntLit : Expr {
  long long value = 0;
  void dump(std::ostream &os, int ind) const override;
};

struct FloatLit : Expr {
  double value = 0.0;
  void dump(std::ostream &os, int ind) const override;
};

struct VarRef : Expr {
  std::string name;
  void dump(std::ostream &os, int ind) const override;
};

struct Binary : Expr {
  Tok op = Tok::Unknown;
  ExprPtr lhs;
  ExprPtr rhs;
  void dump(std::ostream &os, int ind) const override;
};

struct Unary : Expr {
  Tok op = Tok::Unknown;
  ExprPtr operand;
  void dump(std::ostream &os, int ind) const override;
};

// target = value，target 一般是 VarRef 或 Index
struct Assign : Expr {
  ExprPtr target;
  ExprPtr value;
  void dump(std::ostream &os, int ind) const override;
};

// base[index]
struct Index : Expr {
  ExprPtr base;
  ExprPtr index;
  void dump(std::ostream &os, int ind) const override;
};

struct Call : Expr {
  std::string callee;
  std::vector<ExprPtr> args;
  void dump(std::ostream &os, int ind) const override;
};

// CUDA 内建变量：threadIdx.x / blockIdx.x / blockDim.x
struct Builtin : Expr {
  std::string group; // "threadIdx" / "blockIdx" / "blockDim"
  std::string comp;  // "x"
  void dump(std::ostream &os, int ind) const override;
};

// ===========================================================================
// 语句节点
// ===========================================================================
struct Stmt {
  virtual ~Stmt() = default;
  virtual void dump(std::ostream &os, int ind) const = 0;
};
using StmtPtr = std::unique_ptr<Stmt>;

struct Block : Stmt {
  std::vector<StmtPtr> stmts;
  void dump(std::ostream &os, int ind) const override;
};

struct VarDecl : Stmt {
  std::string type;
  std::string name;
  long long arraySize = -1; // -1 表示不是数组
  ExprPtr init;             // 可以为空
  bool isShared = false;    // __shared__ 数组
  void dump(std::ostream &os, int ind) const override;
};

struct If : Stmt {
  ExprPtr cond;
  StmtPtr then;
  StmtPtr els; // 可以为空
  void dump(std::ostream &os, int ind) const override;
};

struct While : Stmt {
  ExprPtr cond;
  StmtPtr body;
  void dump(std::ostream &os, int ind) const override;
};

struct Return : Stmt {
  ExprPtr value; // 可以为空
  void dump(std::ostream &os, int ind) const override;
};

struct Print : Stmt {
  ExprPtr value;
  void dump(std::ostream &os, int ind) const override;
};

struct ExprStmt : Stmt {
  ExprPtr expr;
  void dump(std::ostream &os, int ind) const override;
};

// __syncthreads();
struct Sync : Stmt {
  void dump(std::ostream &os, int ind) const override;
};

// ===========================================================================
// 顶层
// ===========================================================================
struct Param {
  std::string type;
  std::string name;
  bool isArray = false; // 形如 int a[]：收到的是一个全局内存指针
};

struct FuncDecl {
  std::string retType;
  std::string name;
  std::vector<Param> params;
  std::unique_ptr<Block> body;
  bool isKernel = false; // __global__
  void dump(std::ostream &os, int ind) const;
};

struct Program {
  std::vector<std::unique_ptr<FuncDecl>> funcs;
  void dump(std::ostream &os, int ind = 0) const;
};

} // namespace mc