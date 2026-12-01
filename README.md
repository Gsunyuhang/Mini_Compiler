# mini-compiler

一个从零手写的编译器：**词法 → 语法 → 语义 → 三地址 IR → 优化 → SSA → LLVM IR**。

目标语言是 C 的一个小子集（`int`/`float`/`void`、`if`/`else`/`while`、一维数组、递归函数），
另有一个可选的 CUDA 子集后端（`__global__`、`threadIdx`、`__shared__`、`__syncthreads()`）。

**不依赖任何编译器框架**：前端、三地址 IR、SSA 构造、优化 pass 全部手写。
LLVM 只用在最后一步——把生成的 LLVM IR 编译成机器码。

约 3700 行 C++17，69 个自动化测试。

## 它能做什么

| 能力 | 命令 |
|---|---|
| 打印 token 流 | `mc --tokens file.mc` |
| 解析表达式 / 程序，打印 AST | `mc --expr` / `mc --ast` |
| 类型检查（报错带行号列号） | `mc --check file.mc` |
| 直接解释执行 | `mc --run file.mc` |
| 生成三地址 IR / 执行 IR | `mc --emit-ir` / `mc --run-ir` |
| 转成 SSA / 执行 SSA | `mc --emit-ssa` / `mc --run-ssa` |
| 优化（常量折叠 + 死代码消除） | 任意 `emit/run` 命令加 `--opt` |
| 生成 LLVM IR | `mc --emit-llvm file.mc` |

## 演示

```powershell
$ .\build\Release\mc.exe --run-ir test\run\run_03.mc
55

$ .\build\Release\mc.exe --emit-ir --opt test\opt\fold_01.mc
func main() -> int:
  print 26
  ret 0

$ .\build\Release\mc.exe --emit-llvm test\run\run_01.mc
define i32 @main() {
B0:
  %t0 = mul i32 2, 3
  %t1 = add i32 1, %t0
  call i32 (ptr, ...) @printf(ptr @.fmt.i, i32 %t1)
  ret i32 0
}
```

## 构建与测试

需要 **C++17 编译器 + CMake ≥ 3.20**。LLVM 和 CUDA 只有后端相关测试才需要。

```powershell
cmake -S . -B build
cmake --build build --config Release
.\run.ps1
```

`run.ps1` 会自己探测 LLVM 和 CUDA，找不到就跳过对应测试段：

- **LLVM**：设环境变量 `LLVM_ROOT`（默认 `D:\LLVM-23.1.6\llvm`）
- **CUDA**：设 `CUDA_ROOT`（默认 `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v11.8`）

> 测试脚本是 PowerShell，主要面向 Windows。编译器本体是标准 C++17，
> Linux/macOS 也能用 CMake 构建，只是要手动跑 `mc` 的各个模式。

## 测试策略：四个后端互相印证

同一批程序用不同方式执行，输出必须完全一致。任何一层改错，总有一个会红。

| 后端 | 路径 |
|---|---|
| AST 解释器 | 直接遍历语法树求值 |
| IR 解释器 | AST → 三地址 IR → 执行 |
| SSA 解释器 | AST → IR → SSA → 执行 |
| LLVM 后端 | AST → IR → SSA → LLVM IR → clang 编译成 exe → 运行 |

```
==> W4 interpreter          ✅ 7
==> W5 IR interpreter       ✅ 7
==> W6 SSA interpreter      ✅ 7
==> W7 LLVM backend         ✅ 7
==> W9 optimizer            ✅ 7
==> GPU kernels             ✅ 3
...
All 69 test(s) passed.
```

## 目录结构

```
mini-compiler/
├── include/ · src/          编译器本体
├── test/                    #   cases/ ast/ sema/ run/ opt/ gpu/
├── tools/                   GPU kernel 的主机端启动器 + 构建脚本
├── docs/IMPLEMENTATION.md   分阶段实现笔记（踩坑记录 + 验收方式）
├── run.ps1 / run.cmd        一键构建 + 全量测试
└── README.md
```

## 几个能聊的点

- **SSA 构造**：支配树 + 支配边界插 phi + 活性分析剪枝（pruned SSA）
- **优化 pass 框架**：pass 返回 `bool`，跑到不动点
- **踩过的坑**：`Store` 的 dst 不是变量定义、自然下落边没有前驱信息、
  未剪枝 SSA 在嵌套循环上失效……都记在 [docs/IMPLEMENTATION.md](docs/IMPLEMENTATION.md)

## License

MIT