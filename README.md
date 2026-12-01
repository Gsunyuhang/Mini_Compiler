# mini-compiler

一个从零手写的编译器：**词法 → 语法 → 语义 → 三地址 IR → 优化 → SSA → LLVM IR**。

目标语言是 C 的一个小子集（`int`/`float`/`void`、`if`/`else`/`while`、一维数组、递归函数），
另有一个可选的 CUDA 子集后端（`__global__`、`threadIdx`、`__shared__`、`__syncthreads()`）。

**不依赖任何编译器框架**：前端、三地址 IR、SSA 构造、优化 pass 全部手写。
LLVM 只用在最后一步——把生成的 LLVM IR 编译成机器码。

## 它现在能做什么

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

> 测试脚本是 PowerShell（`run.ps1` / `run.cmd`），主要面向 Windows。
> 编译器本体是标准 C++17，Linux/macOS 也能用 CMake 构建，只是要手动跑 `mc` 的各个模式。

`run.ps1` 会自己探测 LLVM 和 CUDA，找不到就跳过对应测试段：

- **LLVM**：设环境变量 `LLVM_ROOT`（默认 `D:\LLVM-23.1.6\llvm`）
- **CUDA**：设 `CUDA_ROOT`（默认 `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v11.8`）

## 测试策略：四个后端互相印证

同一批程序用不同方式执行，输出必须完全一致。任何一层改错，总有一个会红。

| 后端 | 路径 |
|---|---|
| AST 解释器 | 直接遍历语法树求值 |
| IR 解释器 | AST → 三地址 IR → 执行 |
| SSA 解释器 | AST → IR → SSA → 执行 |
| LLVM 后端 | AST → IR → SSA → LLVM IR → clang 编译成 exe → 运行 |

```
==> W4 interpreter                 ✅ 7
==> W5 IR interpreter              ✅ 7
==> W6 SSA interpreter             ✅ 7
==> W7 LLVM backend                ✅ 7
==> W9 optimizer                   ✅ 7
==> GPU kernels                    ✅ 3
...
All 69 test(s) passed.
```

---

## 目录结构

```
mini-compiler/
├── include/ · src/          编译器本体（33 个文件，约 3700 行）
├── test/
│   ├── cases/               W1 词法
│   ├── ast/expr · ast/prog  W2 语法
│   ├── sema/ok · sema/err   W3 语义（错误用例首行标注期望关键字）
│   ├── run/                 W4-W7 端到端程序（.mc + .expected）
│   ├── opt/                 W9 优化
│   └── gpu/                 W10 CUDA kernel（.mc + .expect）
├── tools/
│   ├── gpu_host.cpp         CUDA driver API 启动 vecadd
│   ├── gpu_matmul.cpp       启动 matmul 并与 CPU 结果对拍
│   └── build-gpu.ps1        一键：mc → llc → ptxas → 运行
├── run.ps1 / run.cmd        一键构建 + 全量测试
├── INTERVIEW.md             项目讲解稿（个人准备用）
└── README.md                各阶段的实现笔记（下面开始）
```

---

下面按阶段记录每一步的**实现思路、踩过的坑和验收方式**。

> 这一部分是边做边记的笔记，用第二人称写成（"你要写的"），可以当分步教程读。

---

# W2：语法分析

## 目标

把 token 流变成**抽象语法树（AST）**。

```
int fib(int n) { if (n < 2) { return n; } ... }
        ↓ 词法（W1 已完成）
KwInt Ident LParen KwInt Ident RParen LBrace ...
        ↓ 语法（W2 你要做的）
Program
  FuncDecl int fib
    Param int n
    Block
      If
        Binary <
          Var n
          Int 2
        ...
```

## 核心思想：文法规则 = 函数

递归下降解析器的全部秘密就一句话：

> **文法里每一条规则，对应一个函数。函数负责吃掉这条规则对应的 token，返回一个 AST 节点。**

看这段文法：

```
term     := factor (('+'|'-') factor)*
```

翻译成函数就是：

```cpp
ExprPtr Parser::parseTerm() {
  ExprPtr lhs = parseFactor();                 // 规则里的 factor
  while (check(Tok::Plus) || check(Tok::Minus)) {
    Tok op = advance().kind;                   // 规则里的 '+'|'-'
    ExprPtr rhs = parseFactor();               // 规则里的第二个 factor
    lhs = makeBinary(op, lhs, rhs);
  }
  return lhs;
}
```

一条规则一行代码，就是这么机械。**难点不在写代码，在于看懂文法。**

## 完整文法

```
program      := funcDecl* EOF
funcDecl     := type IDENT '(' paramList? ')' block
paramList    := param (',' param)*
param        := type IDENT
type         := 'int' | 'float' | 'void'

block        := '{' stmt* '}'
stmt         := varDecl | ifStmt | whileStmt | returnStmt
              | printStmt | block | exprStmt

varDecl      := type IDENT ('[' INT ']')? ('=' expr)? ';'
ifStmt       := 'if' '(' expr ')' stmt ('else' stmt)?
whileStmt    := 'while' '(' expr ')' stmt
returnStmt   := 'return' expr? ';'
printStmt    := 'print' '(' expr ')' ';'
exprStmt     := expr ';'

expr         := assign
assign       := logicOr ('=' assign)?              -- 右结合
logicOr      := logicAnd ('||' logicAnd)*
logicAnd     := equality ('&&' equality)*
equality     := comparison (('=='|'!=') comparison)*
comparison   := term (('<'|'<='|'>'|'>=') term)*
term         := factor (('+'|'-') factor)*
factor       := unary (('*'|'/'|'%') unary)*
unary        := ('!'|'-') unary | postfix
postfix      := primary ('[' expr ']')*
primary      := INT | FLOAT
              | IDENT ('(' argList? ')')?
              | '(' expr ')'
```

## 规则 ↔ 函数对照表

| 文法规则 | 函数 | 状态 |
|---|---|---|
| `program` | `parseProgram` | ✅ 已给 |
| `expr` | `parseExpr` | ✅ 已给 |
| `primary` | `parsePrimary` | ✅ 已给（模板 1） |
| `term` | `parseTerm` | ✅ 已给（模板 2） |
| `block` | `parseBlock` | ✅ 已给（模板 3） |
| `assign` | `parseAssign` | ⬜ M1-1 |
| `logicOr` | `parseLogicOr` | ⬜ M1-2 |
| `logicAnd` | `parseLogicAnd` | ⬜ M1-3 |
| `equality` | `parseEquality` | ⬜ M1-4 |
| `comparison` | `parseComparison` | ⬜ M1-5 |
| `factor` | `parseFactor` | ⬜ M1-6 |
| `unary` | `parseUnary` | ⬜ M1-7 |
| `postfix` | `parsePostfix` | ⬜ M1-8 |
| `stmt` | `parseStmt` | ⬜ M2-1 |
| `varDecl` | `parseVarDecl` | ⬜ M2-2 |
| `ifStmt` | `parseIf` | ⬜ M2-3 |
| `whileStmt` | `parseWhile` | ⬜ M2-4 |
| `returnStmt` | `parseReturn` | ⬜ M2-5 |
| `printStmt` | `parsePrint` | ⬜ M2-6 |
| `exprStmt` | `parseExprStmt` | ⬜ M2-7 |
| `type` | `parseType` | ⬜ M2-8 |
| `funcDecl` | `parseFuncDecl` | ⬜ M2-9 |

---

## Parser 工具箱（写代码时对照查）

### 操作 token

| 函数 | 作用 | 例子 |
|---|---|---|
| `peek()` | 看当前 token，**不移动** | `peek().kind == Tok::LParen` |
| `peek(k)` | 再往后看第 k 个，不移动 | `peek(1).kind == Tok::Slash` |
| `advance()` | **吃掉**当前 token 并返回它 | `Tok op = advance().kind;` |
| `check(kind)` | 当前是不是某类 token（不移动） | `if (check(Tok::Semi))` |
| `match(kind)` | 是就吃掉返回 `true`；不是就不动返回 `false` | `if (match(Tok::Comma)) ...` |
| `expect(kind, "描述")` | 必须是这类 token，否则抛错 | `expect(Tok::RParen, "')'")` |
| `error("信息")` | 直接抛语法错误（带位置） | `error("这里需要一个表达式");` |

### 递归解析

| 想解析 | 调哪个 | 典型用处 |
|---|---|---|
| 任意表达式 | `parseExpr()` | 函数实参、数组下标、`return` 的值、`if` 的条件 |
| 任意语句 | `parseStmt()` | `if` 的分支、`while` 的循环体 |
| 语句块 `{...}` | `parseBlock()` | 函数体 |
| 类型名 | `parseType()` | 变量声明、返回类型、参数 |

### 建 AST 节点

统一套路：`auto p = std::make_unique<节点名>(); p->字段 = ...; return p;`

| 节点 | 字段 | 说明 |
|---|---|---|
| `IntLit` | `value` | `std::stoll(t.text)` |
| `FloatLit` | `value` | `std::stod(t.text)` |
| `VarRef` | `name` | |
| `Binary` | `op`, `lhs`, `rhs` | 二元运算 |
| `Unary` | `op`, `operand` | 一元运算 |
| `Index` | `base`, `index` | 数组下标 |
| `Call` | `callee`, `args` | 函数调用 |
| `Assign` | `target`, `value` | 赋值 |

---

## 里程碑 M1：表达式（8 个函数）

做完这 8 个，`--expr` 的 8 个测试就全绿。

### 最容易的 6 个：照抄 `parseTerm`

`parseLogicOr`、`parseLogicAnd`、`parseEquality`、`parseComparison`、`parseFactor`
全都和 `parseTerm` 一个样子，只是：

1. 调用的下一层函数不同
2. 判断的 token 不同

| 函数 | 调下一层 | 判断的 token |
|---|---|---|
| `parseLogicOr` | `parseLogicAnd` | `OrOr` |
| `parseLogicAnd` | `parseEquality` | `AndAnd` |
| `parseEquality` | `parseComparison` | `Eq`, `Ne` |
| `parseComparison` | `parseTerm` | `Lt`, `Le`, `Gt`, `Ge` |
| `parseFactor` | `parseUnary` | `Star`, `Slash`, `Percent` |
| `parseTerm`（已给） | `parseFactor` | `Plus`, `Minus` |

**抄第一个的时候对照着看，抄到第三个你就会发现：这六段代码只有 token 名字不一样。**

### `parseUnary`：递归

```
unary := ('!'|'-') unary | postfix
```

看到 `!` 或 `-` 就吃掉，然后**递归调用自己**（不是调 postfix！），这样才能处理 `!!a`。

### `parsePostfix`：循环 + 左结合

```
postfix := primary ('[' expr ']')*
```

因为 `*` 表示"零次或多次"，所以用 `while`。

### `parseAssign`：右结合（唯一特殊的一个）

```
assign := logicOr ('=' assign)?
```

注意右边是 **`parseAssign`（自己）**，不是 `parseLogicOr`。

- 如果写成 `while (match(Assign))`（像 term 那样循环）→ `a = b = c` 会解析成 `(a = b) = c`，**错**
- 递归调自己 → 解析成 `a = (b = c)`，**对**

测试 `expr_08`（`a = b = c + 1`）专门抓这个。

---

## 里程碑 M2：语句 + 函数（9 个函数）

做完这 9 个，`--ast` 的 4 个测试全绿，W2 完成。

### `parseStmt`：分派器

看 `peek().kind` 决定调哪个函数，就是 `parsePrimary` 里那种 `if` 链的放大版。

### `parseVarDecl`：三种形态

```
int x;            → type, name
int a[10];        → type, name, arraySize
int x = 42;       → type, name, init
```

顺序很重要：先看 `[`，再看 `=`。

### `parseIf` / `parseWhile`：结构一样

都是 `expect(LParen)` → `parseExpr()` → `expect(RParen)` → 解析体。

`if` 多一个可选的 `else`。

### `parseReturn`：可选表达式

```cpp
if (!check(Tok::Semi)) value = parseExpr();   // void 函数可以裸 return;
```

### `parseFuncDecl`：参数列表

```
funcDecl := type IDENT '(' paramList? ')' block
```

参数列表的套路和 `parsePrimary` 里的实参列表完全一样（`do { ... } while (match(Comma))`），只是解析的是"类型 + 名字"而不是表达式。

---

## 测试怎么读

测试失败时只显示**第一处不同的行**：

```
  [FAIL] expr_01
         first diff at line 1
           expected: Binary +
           actual  : error: W2 TODO: parseAssign() 还没实现
```

期望值形如：

```
Binary +
  Int 1
  Binary *
    Int 2
    Int 3
```

读法：`Binary +` 有两个孩子（缩进 2 格），第一个是 `Int 1`，第二个是 `Binary *`。

## 调试方法

别一次写完 8 个再跑。**写一个，测一个**：

```powershell
.\build\Release\mc.exe --expr test\ast\expr\expr_01.mc
```

看输出和自己的预期对不对。5 秒一轮。

写 `parseLogicOr` 时，可以临时把它改成 `return parseLogicAnd();` 先让别的测试过，等写到它再补。

---

## 常见坑

| 现象 | 原因 |
|---|---|
| `1 + 2 * 3` 解析成 `(1+2)*3` | `parseTerm` 里调错了下层函数（应该调 `parseFactor`） |
| `1 - 2 - 3` 解析成 `1-(2-3)` | 用了 `if` 而不是 `while` |
| `a = b = c` 解析成 `(a=b)=c` | `parseAssign` 用了 `while`，应该递归 |
| `!a` 解析崩溃 | `parseUnary` 里递归调了 `parsePostfix` 而不是自己 |
| `a[0]` 只解析出 `a` | 忘了 `parsePostfix` 里的 while 循环 |
| 报"期望 ')' 但遇到 ';'" | 某处少调了一层，token 没吃干净 |

---

## 下一站：W3 语义分析

AST 只记录了程序的**形状**，不知道名字指什么、类型对不对。W3 补上这些。

```
include/type.h     类型枚举 + 兼容性规则      ✅ 已给
include/symbol.h   符号 + 作用域              ✅ 已给
include/sema.h     语义分析器声明             ✅ 已给
src/sema.cpp       ★ 你要写的
test/sema/ok/      必须通过的用例             ✅ 已给
test/sema/err/     必须报错的用例             ✅ 已给
```

命令行：

```powershell
.\build\Release\mc.exe --check test\sema\ok\ok_02.mc    # 输出 OK
.\build\Release\mc.exe --check test\sema\err\err_01.mc  # 输出 error: ...
```

### 三个核心概念

**① 作用域栈**

每进一个 `{ }` 就 push 一层，出去就 pop。`Scope::lookup` 从当前层开始往父层找，找到第一个就停——这就是"内层遮蔽外层"。

```c
int main() {
  int x = 1;          // 外层作用域的 x
  {
    int x = 2;        // 内层作用域的 x（ok_03 就是测这个）
    print(x);         // 2
  }
  print(x);           // 1
}
```

**② 名字查找：从内往外的第一次命中**

`Var n` 不是"有个叫 n 的东西"，而是"离我最近的那个 n 的声明"。

**③ 类型推导：自底向上**

父节点的类型由子节点决定，所以必须先递归算完孩子：

```
Binary +
  Var n      -> 查符号表 -> int
  Int 2      -> int
        结果 promote(int, int) = int
```

### 9 个 TODO，按这个顺序做

每做完一个就跑一次 `.\run.ps1`，看哪个 `ok_*` 变绿了。

| 顺序 | 函数 | 做完之后 |
|---|---|---|
| 1 | `checkReturn` | `ok_01` 变绿（最简单的程序） |
| 2 | `checkVarRef` | 能发现"未声明的变量"，`err_01` 变绿 |
| 3 | `checkIf`、`checkWhile` | 控制流能走通了 |
| 4 | `checkBinary` | `1 + 2` 能算类型了，`ok_02` 接近 |
| 5 | `checkCall` | 函数调用，`ok_02` 变绿 |
| 6 | `checkUnary`、`checkAssign` | `ok_03`、`ok_05` |
| 7 | `checkIndex` | `ok_04` 变绿 |

每个 TODO 的注释里都写清楚了：
- 该调哪个函数
- 该判什么条件
- 报错信息该长什么样（`err_*` 测试会检查关键字）

### 错误测试怎么写

`err_*.mc` 的第一行是约定：

```c
// expect-error: 未声明的变量
int main() { y = 1; return 0; }
```

测试框架会检查：**程序必须失败，且输出里必须包含这一行的关键字**。

所以你的报错信息只要带上"未声明的变量"这几个字就行，措辞可以自己定。

### 常见坑

| 现象 | 原因 |
|---|---|
| 内层变量查不到外层 | `Scope::lookup` 忘了往上走（已给，别改） |
| 函数内部报"未声明自己" | `analyze` 里必须先登记所有函数，再检查函数体（已给） |
| 一个错误引出十几个错误 | 出错时返回 `Type::Error`，后续看到 Error 就静默放过（`isError` 已给） |
| `ok_02` 一直红 | `fib` 里调用了 `fib` 自己，说明函数登记顺序有问题 |
| 条件判断总报错 | `1 < 2` 的结果是 `Bool`，不是 `Int`；`if` 要的是 `Bool` |

### 验收

```
==> W3 semantic analysis
  [PASS] ok_01 ... ok_05
  [PASS] err_01 ... err_09
```

14 个全绿，加上 W1/W2 的 16 个，一共 **30 个**。

---

# W4：解释器

## 目标

让程序**真的跑起来**：

```c
int fib(int n) {
  if (n < 2) { return n; }
  return fib(n - 1) + fib(n - 2);
}
int main() { print(fib(10)); return 0; }
```

```
$ .\build\Release\mc.exe --run test\run\run_03.mc
55
```

## 新增文件

```
include/value.h   运行时的值（int / float / bool / 数组）   ✅ 已给
include/env.h     运行时环境（名字 -> 值，带父指针）        ✅ 已给
include/interp.h  解释器声明                                ✅ 已给
src/interp.cpp    ★ 5 个函数待写
test/run/         6 个"跑起来看输出"的用例
```

## 三个关键设计

**① 值和类型是分开的**

`Type` 在编译期就知道（W3 算出来的），`Value` 是运行时的数据。`Value` 里用一个 `type` 标签 + 各类型字段：

```cpp
struct Value {
  Type type;
  long long i;              // Int
  double f;                 // Float
  bool b;                   // Bool
  std::vector<Value> elems; // 数组
};
```

**② 环境是链条，函数调用是"断链"**

`Env` 和 `Scope` 一样带父指针。但函数调用时，新环境的 `parent` 是 **nullptr**，不是调用者——我们的语言没有闭包，函数看不到调用者的局部变量。

```cpp
Value Interpreter::callFunction(FuncDecl &f, std::vector<Value> args) {
  Env callEnv(nullptr);           // ← 断链
  for (k...) callEnv.define(f.params[k].name, args[k]);
  try {
    execBlock(*f.body, callEnv);
  } catch (const ReturnSignal &r) {   // ← return 靠异常弹出来
    return r.value;
  }
  return Value{};
}
```

**③ `return` 用异常实现**

`return` 可能在深层嵌套的 `while`/`if` 里，逐层返回一个"是否该退出"的标志会很啰嗦。直接抛一个 `ReturnSignal`，在 `callFunction` 里接住——干净。

## 5 个 TODO

| 顺序 | 函数 | 做完之后 |
|---|---|---|
| 1 | `evalBinary` | `run_01` 绿（`1 + 2*3`） |
| 2 | `evalAssign` | `run_02` 绿（循环累加） |
| 3 | `evalCall` | `run_03`、`run_05` 绿（递归、浮点） |
| 4 | `evalIndex` | `run_04` 绿（数组） |
| 5 | `evalUnary` | `run_06` 绿（`-x`、`!`） |

`evalBinary` 最重：算术要区分 int/float 两条路径，比较和逻辑都返回 bool。

## 验收

```
==> W4 interpreter
  [PASS] run_01 ... run_06
```

36 个全绿（W1 4 + W2 12 + W3 14 + W4 6）。

---

# W5：三地址中间代码

## 目标

把 AST 翻译成**三地址码**——每条指令最多一个运算符，结果落在一个"寄存器"里。

```c
print(1 + 2 * 3);
```

```
%t0 = 2 * 3
%t1 = 1 + %t0
print %t1
```

## 新增文件

```
include/ir.h       指令 / 函数 / 程序的定义 + 打印器   ✅ 已给
include/irgen.h    AST -> IR 的翻译器                 ✅ 已给（2 个 TODO）
include/irinterp.h IR 解释器                          ✅ 已给
src/irgen.cpp      ★ 只剩 genIf / genWhile
```

命令行：

```powershell
.\build\Release\mc.exe --emit-ir test\run\run_01.mc   # 只打印 IR
.\build\Release\mc.exe --run-ir  test\run\run_01.mc   # 生成 IR 再执行
```

## 指令集

| 指令 | 含义 |
|---|---|
| `%t = %a` | 赋值 |
| `%t = %a + %b` | 二元运算 |
| `%t = -%a` | 一元运算 |
| `%t = alloca 10` | 分配数组 |
| `%t = %a[%i]` | 读数组元素 |
| `%a[%i] = %v` | 写数组元素 |
| `%t = call f(%a, %b)` | 函数调用 |
| `print %a` | 输出 |
| `ret %a` | 返回 |
| `br %c, L1, L2` | 条件跳转 |
| `jmp L` | 无条件跳转 |
| `L:` | 标签 |

操作数约定：`%` 开头是寄存器/变量，否则是字面量。

## 为什么测试不比对 IR 文本

很多编译器（包括 LLVM）确实用文本快照测 IR。但**同一段程序可以翻译出很多种都正确的 IR**（临时变量编号不同、求值顺序不同、标签分配不同）。

所以我们用**差分测试**：同一批程序，AST 解释一遍、IR 解释一遍，**输出必须一样**。

```
==> W4 interpreter            ← AST 直接解释
  [PASS] run_01 ... run_07

==> W5 IR interpreter         ← AST → IR → IR 解释器
  [PASS] run_01 ... run_07
```

IR 长什么样不重要，重要的是**它算出来的数和 AST 解释器一致**。

## 控制流怎么展开

**if（无 else）**

```c
if (n < 2) { return n; }
```

```
  %t0 = %n < 2
  br %t0, L0, L1
L0:
  ret %n
L1:
```

`ret` 直接结束函数，所以 then 分支末尾不需要 `jmp`。

**if / else**

```c
if (c) { A } else { B }
```

```
  br %c, L0, L1
L0:
  <A>
  jmp L2          ← 必须有，否则会掉进 else
L1:
  <B>
L2:
```

**while**

```c
while (i <= 100) { sum = sum + i; i = i + 1; }
```

```
L0:                      ← 循环头，每轮回来重新判条件
  %t0 = %i <= 100
  br %t0, L1, L2
L1:
  %t1 = %sum + %i
  %sum = %t1
  %t2 = %i + 1
  %i = %t2
  jmp L0                 ← 必须有，否则循环只跑一次
L2:
```

**共同点**：源码里的"嵌套"在 IR 里变成了"标签 + 跳转"。`br` 和 `jmp` 是唯一能改变执行顺序的东西。

## 验收

```
All 44 test(s) passed.
```

（W1 4 + W2 12 + W3 14 + W4 7 + W5 7）

---

# W6：SSA（静态单赋值）

## 目标

把 IR 改写成**每个变量只定义一次**的形式。循环里的变量用 `phi` 合并。

```c
int sum = 0;
int i = 1;
while (i <= 100) { sum = sum + i; i = i + 1; }
print(sum);
```

普通 IR（`%sum` 被赋值很多次，看不出"哪个版本"）：

```
  %sum = 0
  %i = 1
L0:
  %t0 = %i <= 100
  br %t0, L1, L2
L1:
  %t1 = %sum + %i
  %sum = %t1        ← 第几次？
  ...
```

SSA（每个名字唯一，`phi` 说明"从哪来"）：

```
B0:
  %sum.1 = 0
  %i.1 = 1
L0:
  %sum.2 = phi [%sum.1, B0], [%sum.3, L1]
  %i.2   = phi [%i.1, B0],   [%i.3, L1]
  %t0 = %i.2 <= 100
  br %t0, L1, L2
L1:
  %t1 = %sum.2 + %i.2
  %sum.3 = %t1
  %t2 = %i.2 + 1
  %i.3 = %t2
  jmp L0
L2:
  print %sum.2
```

## 三步

| 步骤 | 内容 |
|---|---|
| ① 建 CFG | 把一维指令流切成基本块，连前驱/后继（`buildCFG`） |
| ② 支配树 + 支配边界 | `dom` / `idom` / `DF`（`computeDominators`） |
| ③ 插 phi + 重命名 | 沿支配边界插 phi，沿支配树 DFS 换名（`toSSA`） |

**为什么 phi 要插在 `L0`？** 因为 `L0` 有两个前驱（`B0` 和 `L1`），`sum` 从这两条路来的值不同——这正是支配边界的定义。

## 命令

```powershell
.\build\Release\mc.exe --emit-ssa test\run\run_02.mc   # 看 SSA
.\build\Release\mc.exe --run-ssa  test\run\run_02.mc   # 执行 SSA
```

## 两个真实踩过的坑

**① "自然下落"的边没有前驱信息**

`B0` 块末尾没有跳转指令，是直接"掉"进 `L0` 的。解释器如果在 `Br`/`Jmp` 时记录前驱，就漏掉了这条边，phi 拿不到"从哪来"，报 `invalid stoll`。

修法：把 `incoming = curLabel` 放在**处理 Label 指令时**，而不是放在跳转指令里——这样跳转边和下落边都覆盖到了。

**② `Store` 的 dst 不是变量定义**

`%a[%i] = %t1` 这条指令的 `dst` 是**数组名**，不是"产生一个新值"。一开始把它当成了 `%a` 的又一次定义，导致数组名被重命名成 `%a.1`，运行时找不到。

修法：统计定义时跳过 `Store`；重命名时 `Load` 的 `a` 和 `Store` 的 `dst` 都是数组名，不动。

## 验收

```
All 51 test(s) passed.
```

（W1 4 + W2 12 + W3 14 + W4 7 + W5 7 + W6 7）

---

# W7：生成真正的 LLVM IR

## 目标

把 SSA 形式的 IR 翻译成 **LLVM IR 文本**，然后：

```
我们的编译器 ──→ .ll ──→ clang ──→ .exe ──→ 运行
                       └→ llc -march=nvptx64 ──→ .ptx（GPU 汇编）
```

```powershell
.\build\Release\mc.exe --emit-llvm test\run\run_01.mc
```

## 输出示例

```c
print(1 + 2 * 3);
```

```llvm
define i32 @main() {
B0:
  %t0 = mul i32 2, 3
  %t1 = add i32 1, %t0
  call i32 (ptr, ...) @printf(ptr @.fmt.i, i32 %t1)
  ret i32 0
}
```

和我们的 IR 比，只多了三样东西：**类型标注**、**指令名**（`mul`/`add`）、**`@` 前缀的全局符号**。

## 从 LLVM IR 到 PTX

把 `fib` 喂给 `llc -march=nvptx64 -mcpu=sm_80`：

```ptx
.visible .func  (.param .b32 func_retval0) fib(
	.param .b32 fib_param_0
)
{
	.reg .pred 	%p<2>;
	.reg .b32 	%r<7>;

	ld.param.b32 	%r1, [fib_param_0];
	setp.gt.s32 	%p1, %r1, 1;
	@%p1 bra 	$L__BB0_2;
	st.param.b32 	[func_retval0], %r1;
	ret;
$L__BB0_2:
	add.s32 	%r2, %r1, -1;
	{ // callseq 0, 0
	.param .b32 	param0;
	.param .b32 	retval0;
	st.param.b32 	[param0], %r2;
	call.uni (retval0), fib, (param0);
	ld.param.b32 	%r3, [retval0];
	}
	...
}
```

**这就是 GPU 真正执行的东西。** 从 `if (n < 2)` 到这里，中间只经过了 LLVM。

三个值得注意的点：

| 现象 | 解释 |
|---|---|
| `setp.gt.s32 %p1, %r1, 1` | 比较结果存进**谓词寄存器** `%p`，不是普通寄存器 |
| `@%p1 bra $L__BB0_2` | **谓词化跳转**：`@%p1` 表示"仅当 p1 为真才跳" |
| `st.param` / `ld.param` | GPU 的调用约定——参数走 `.param` 空间，不是栈 |

## 两个真实的坑

**① `toSSA` 把类型表丢了**

`IRFunction` 加了 `types` 映射后，`toSSA` 新建函数只复制了 `name`/`retType`/`params`/`code`，忘了 `types`。结果 LLVM 生成时所有值都被当成 `i32`，遇到浮点就报 `floating-point constant invalid for type`。

**② `Assign` 在 LLVM 里不产生指令**

LLVM 没有"把常量赋给一个名字"这种指令。所以 `%x.1 = 0` 这一类要变成**别名**（后面用到 `%x.1` 的地方直接写 `0`）。

坑在于：phi 可能引用一个"后面才定义"的名字，而那个名字正好被别名掉了。单遍生成时别名表里还没有它，就生成了一个 LLVM 里不存在的值，`opt -verify` 报 `use of undefined value`。

修法：生成之前先把所有 `Assign` 收进别名表并做传递闭包。

## 验收

```
==> W7 LLVM backend (emit .ll -> clang -> run)
  [PASS] run_01 ... run_07

All 58 test(s) passed.
```

每个程序都走完：**生成 .ll → opt 验证 → clang 编译 → 运行 → 与 .expected 比对**。

---

# W9：优化 pass

## 目标

给 IR 加一个 pass 框架，实现**常量折叠**和**死代码消除**。

```powershell
.\build\Release\mc.exe --emit-ir        test\opt\fold_01.mc   # 优化前
.\build\Release\mc.exe --emit-ir --opt  test\opt\fold_01.mc   # 优化后
```

```c
int a = 2 * 3 + 4 * 5;
int b = a * 0;
print(a + b);
```

**优化前（8 条）：**

```
%t0 = 2 * 3
%t1 = 4 * 5
%t2 = %t0 + %t1
%a = %t2
%t3 = %a * 0
%b = %t3
%t4 = %a + %b
print %t4
```

**优化后（2 条）：**

```
print 26
ret 0
```

## 框架设计

```cpp
class Pass {
  virtual bool run(IRFunction &fn) = 0;   // 返回 true = IR 变了
};

class PassManager {
  void add(std::unique_ptr<Pass> p);
  bool run(IRFunction &fn);               // 跑到不动点
};
```

**"返回 bool" 是关键设计**：一个 pass 删掉一条指令后，另一条可能也变成死代码。所以上层要反复跑，直到某一轮没人改动——这叫**不动点到不动点迭代**。

## 两个 pass

**常量折叠（`ConstantFoldPass`）**

- 两个操作数都是字面量 → 编译期算出来
- 顺带做**块内常量传播**：`%t = 6` 之后，后续用到 `%t` 的地方直接换成 `6`
- 条件是常量 → `br` 退化成 `jmp`

> 为什么只做块内传播？因为我们跑在非 SSA 的 IR 上，变量可能被重新赋值，跨块传播不安全。**这也是为什么真实编译器把优化放在 SSA 之后。**

**死代码消除（`DCEPass`）**

- 收集所有"被用到"的名字
- 删掉"定义了但没人用、且没有副作用"的指令
- 有副作用的（`Store`/`Call`/`Print`/`Ret`/`Br`/`Jmp`）一律不删

## 一个真实的坑

第一次跑测试，`run_06` 红了：

```
expected: false
actual  : 0
```

原因：`!(x > 0)` 被折叠成 `0`，但**我们的 IR 里布尔常量没有独立表示**（只有 0/1），解释器把它当整数打印了。

修法：**类型是 `Bool` 的运算不折叠**。

> 这印证了一条：优化必须保持**可观察行为**不变——包括打印出来的样子。

## 验收

```
==> W9 optimizer (same output, optimized IR)
  [PASS] run_01 ... run_07
==> W9 constant folding demo
  [PASS] fold_01

All 66 test(s) passed.
```

**判据是"输出不变，指令变少"**——所有优化 pass 的正确性都可以这么验。

---

# W10：GPU kernel（项目 A）

## 目标

让编译器生成**能真的在 GPU 上跑**的 CUDA kernel：

```
__global__ 函数 → .entry
threadIdx.x    → %tid.x
__shared__     → .shared（addrspace 3）
__syncthreads  → bar.sync 0
int a[] 形参   → .param .u64 .ptr
```

## 新增的语言特性

| 语法 | 含义 | 产出 |
|---|---|---|
| `__global__ void f(...)` | kernel 函数 | `.visible .entry` |
| `int a[]` 形参 | 全局内存指针 | `.param .u64 .ptr` |
| `threadIdx.x` / `blockIdx.x` / `blockDim.x` | 内建变量 | `%tid.x` / `%ctaid.x` / `%ntid.x` |
| `__shared__ int s[64];` | 共享内存数组 | `.shared .b8 __sh_f_s[256]` |
| `__syncthreads();` | 块内同步 | `bar.sync 0` |

## 实现要点

**① kernel 标注靠 LLVM 元数据**

```llvm
!nvvm.annotations = !{!0}
!0 = !{ptr @vecadd, !"kernel", i32 1}
```

没有这个，llc 生成的是 `.func`；有了它才是 `.entry`。

**② 线程索引是 intrinsic**

```llvm
%t0 = call i32 @llvm.nvvm.read.ptx.sreg.tid.x()
```

**③ 共享内存是模块级变量 + addrspace(3)**

```llvm
@__sh_reduce_As = internal addrspace(3) global [64 x i32] undef, align 4
```

函数里用 `getelementptr [64 x i32], ptr addrspace(3) @__sh_reduce_As, i64 0, i64 0`
取出首元素指针，之后所有访问都是 `ptr addrspace(3)`。

**④ 同步是 intrinsic**

```llvm
call void @llvm.nvvm.barrier0()
```

## 验证

`test/gpu/vecadd.mc`：

```c
__global__ void vecadd(int a[], int b[], int c[], int n) {
  int i = threadIdx.x;
  if (i < n) { c[i] = a[i] + b[i]; }
}
```

生成的 PTX（`llc -march=nvptx64 -mcpu=sm_89`）：

```ptx
.visible .entry vecadd(
	.param .u64 .ptr .align 1 vecadd_param_0,
	...
)
{
	mov.u32 	%r2, %tid.x;
	setp.ge.s32 	%p1, %r2, %r1;
	@%p1 bra 	$L__BB0_2;
	mul.wide.u32 	%rd10, %r2, 4;
	ld.global.b32 	%r3, [%rd1];
	ld.global.b32 	%r4, [%rd2];
	add.s32 	%r5, %r3, %r4;
	st.global.b32 	[%rd3], %r5;
```

`test/gpu/reduce.mc` 生成：

```ptx
.shared .align 4 .b8 __sh_reduce_As[256];
st.shared.b32 	[%rd8], %r3;
bar.sync 	0;
ld.shared.b32 	%r5, [%rd8];
```

## 真的在 GPU 上跑

```powershell
mc --emit-llvm test\gpu\vecadd.mc > v.ll
llc -march=nvptx64 -mcpu=sm_89 v.ll -o v.ptx
ptxas -arch=sm_89 v.ptx -o v.cubin
tools\gpu_host.exe v.cubin        # CUDA driver API 加载并启动
```

```
N=256  wrong=0
c[0..4] = 0 3 6 9 12
PASS
```

**这是整个项目最重要的一条验证**：自己写的编译器 → LLVM IR → PTX → cubin → 在 RTX 4060 上执行 → 结果正确。

## 分块 GEMM：项目 A 的终点

`test/gpu/matmul.mc` 是一个真正的 16×16 分块矩阵乘：

```c
__global__ void matmul(int A[], int B[], int C[], int N) {
  __shared__ int As[256];
  __shared__ int Bs[256];

  int tid  = threadIdx.x;
  int trow = tid / 16;
  int tcol = tid % 16;

  int nb   = N / 16;
  int brow = blockIdx.x / nb;   // 本块负责哪一行块
  int bcol = blockIdx.x % nb;   // 本块负责哪一列块
  ...
}
```

它用到了全部五个 CUDA 特性，而且**只用 `blockIdx.x`**（我们的语言没有 `.y`），
二维块号靠除法和取模算出来。

一键构建并运行：

```powershell
.\tools\build-gpu.ps1 matmul -Run
```

```
==> matmul
  emit LLVM IR
  llc -> PTX
  ptxas -> cubin
  run on GPU
N=32 blocks=4 threads=256
C[0..3]  = 171 176 191 176
ref[0..3]= 171 176 191 176
mismatches = 0
PASS
```

## 这一步暴露的 bug：未剪枝的 SSA

写 matmul 时第一次跑 `opt -verify` 直接报错：

```
error: use of undefined value '%kk'
  %kk.1 = phi i32 [ %kk, %B0 ], [ %kk.3, %L5 ]
```

`%kk` 是**在循环体里声明的**变量。我们在循环头 `L0` 给它插了一个 phi，
但 `L0` 的一个前驱 `B0` 里根本没有 `kk` —— 生成的 SSA 非法。

**原因**：我们用的是**未剪枝的 SSA**——只按支配边界插 phi，没检查变量在那个块
是不是"活着"。按支配边界的定义，`L0` 确实在 `%kk` 某个定义块的支配边界里，
但 `%kk` 在 `L0` 入口是**死的**（dead）。

**修法**：加活性分析（pruned SSA）。先算每个基本块的 `use` / `def`，
迭代出 `liveIn` / `liveOut`，然后**只在 `liveIn[B]` 包含该变量时才在 B 插 phi**。

```cpp
// 只在这个变量"活着"的块插 phi
if (!liveIn[d].count(v))
  continue;
```

这一个改动让 matmul 通过了 verify，而且**不影响任何已有测试**（69 个全绿）。

> 这就是"先写小测试，再用真实程序压"的价值——前面 7 个测试程序都是单层循环，
> 永远不会触发这个 bug。分块 GEMM 一上来就撞上了。

## 验收

```
==> GPU kernels (emit .ll -> PTX -> ptxas -> check)
  [PASS] matmul
  [PASS] reduce
  [PASS] vecadd

All 69 test(s) passed.
```