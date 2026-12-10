# 2026-12-10：从 if/then/else 到嵌套 PHI

根据当天「阅读笔记并继续目标」对话、当前手写的 `main.cpp` 和本次实际运行结果整理。衔接 Obsidian `LLVM学习/Kaleidoscope教程` 中已记录的第 4 章 JIT 学习，主线是项目手册第 5 章「从一条分支找到 PHI 的前驱」。本次记录条件表达式，`for` 循环留作下一步。

## 上一段对话走到了哪里

前半段完成了 JIT：修正 `TheJIT` 尚未创建就被使用的问题，把匿名表达式编译、查找地址、调用机器码的路径接起来，再用 `FunctionsProtos` 和不同的资源跟踪器支持命名函数的连续调用。这部分收获已经写入原 Obsidian 笔记。

后半段进入 `if/then/else`。先手写关键字、AST 和解析器，接着实现 `IfExprAST::codegen()`。看到整段代码时，我说“有点没太看懂”，于是用 `maybeinc` 把每次调用对应的 IR、Builder 插入位置和返回值逐一拆开。随后手写版本运行成功，再用 `nested` 确认嵌套 PHI 的前驱，最后完成 IR 验证。

本次两条主线示例：

```text
def maybeinc(c x) if c then x + 1 else x;
def nested(a b) if a then (if b then 10 else 20) else 30;
```

## 把一个新语法接进整个前端

| 层次 | 当前手写实现 | 在整条流程中的作用 |
| --- | --- | --- |
| 词法器 | `tok_if`、`tok_then`、`tok_else`；在 `gettok()` 中识别完整单词 | 把这三个单词作为关键字交给解析器 |
| AST | `IfExprAST` 拥有 `Cond`、`Then`、`Else` 三棵子树 | 保存条件与两条分支的表达式结构 |
| 解析器 | `ParseIfExpr()`，以及 `ParsePrimary()` 的 `case tok_if` | 识别语法并创建节点，让普通表达式入口能进入 if 的解析 |
| IR 生成 | `IfExprAST::codegen()` | 创建比较、基本块、分支和 PHI，交回整个 if 的结果值 |
| 执行 | 现有函数生成、优化与 JIT 流程 | 把包含 if 的函数编译成可调用的机器码 |

`if` 本身是表达式，所以可以作为函数体，也可以嵌套在另一个表达式里。当前语言的数值类型是 `double`，条件判断则需要转换为 `i1`。

`ParseIfExpr()` 的阅读顺序是：消耗 `if`，解析条件，确认并消耗 `then`，解析真分支，确认并消耗 `else`，解析假分支，最后把三棵子树移动进 `IfExprAST`。`std::move` 在这里转移子树的所有权。

写好这个函数之后，还要接上 `ParsePrimary()` 的入口；否则解析器遇到 `tok_if` 时仍然走默认报错分支。条件解析遇到 `then` 会停止，是因为它不属于可继续结合的二元运算符；分支表达式同样可以递归解析内层 if。

## 用 maybeinc 逐步看懂 codegen()

进入 `IfExprAST::codegen()` 时，外层 `FunctionAST::codegen()` 已经创建 `entry`，把形参 `%c`、`%x` 登记到 `NamedValues`，并设置了 Builder 的插入位置。

### 条件表达式先交回一个 LLVM 值

```cpp
auto* condValue = Cond->codegen();
```

在 `maybeinc` 中，`Cond` 实际指向变量 `c` 的节点。通过虚函数调用进入 `VariableExprAST::codegen()`，查表得到代表形参 `%c` 的 `llvm::Value*`。接着 `CreateFCmpONE` 比较它与浮点零，生成：

```llvm
%ifcond = fcmp one double %c, 0.000000e+00
```

这条比较的结果是 `i1`。赋值后的 `condValue` 指向比较结果 `%ifcond`，随后供条件分支使用。对普通数值，零走假分支，非零走真分支；当前 `one` 是有序不等比较，NaN 也会得到假。

### 创建基本块，再建立控制流边

当前实现用 `Builder->GetInsertBlock()->getParent()` 找到正在构造的函数，创建并挂入 `then`、`else`、`ifcont` 三个块，再生成：

```llvm
br i1 %ifcond, label %then, label %else
```

`BasicBlock::Create` 建立 IR 中的块对象；`SetInsertPoint` 改变接下来写指令的位置；`CreateCondBr` 和 `CreateBr` 生成执行时决定去向的分支指令。

```mermaid
flowchart TD
    E["entry：比较 c 与 0"] -->|真| T["then：计算 x + 1"]
    E -->|假| F["else：使用 x"]
    T --> M["ifcont：PHI 汇合结果"]
    F --> M
    M --> R["返回结果"]
```

### 两条分支生成完之后，用 PHI 汇合结果

Builder 切到 `then`，`Then->codegen()` 递归生成 `x + 1`，交回加法结果。再生成跳往 `ifcont` 的指令，并记录当前块 `thenEndBB`。

Builder 切到 `else`，`Else->codegen()` 查表取得 `%x`，无需生成一条新的算术指令。随后同样跳往 `ifcont`，记录 `elseEndBB`。

最后切到汇合块，创建结果类型为 `double` 的 PHI，把每个值与带来它的前驱块配对。`CreatePHI(..., 2, ...)` 中的 `2` 为两个输入预留空间，实际的输入由两次 `addIncoming` 添加。`return phi` 把整个 if 的结果交给外层 AST；本例中外层函数用它生成 `ret`。

这里要区分两个时刻：C++ 的 `codegen()` 会遍历两条分支，生成它们的 IR；JIT 生成的程序真正运行时，只沿条件选中的那条分支执行。`llvm::Value*` 表示 IR 中的值，不能直接当成 C++ 已经算出的 `double`。

## 嵌套时，为什么 PHI 要记录分支的实际结束块

对下面的函数，外层真分支的子树本身又是一个 `IfExprAST`：

```text
def nested(a b) if a then (if b then 10 else 20) else 30;
```

外层调用 `Then->codegen()` 时，从外层的 `then` 开始生成内层 if。内层结束后，Builder 已经停在内层汇合块 `ifcont4`，返回值是内层 PHI `%iftmp`。因此，真正跳往外层汇合块的前驱是 `ifcont4`。

当前代码专门在递归生成之后取得块：

```cpp
Builder->CreateBr(mergeBB);
auto* thenEndBB = Builder->GetInsertBlock();
```

`CreateBr` 把跳转写进当前块，不会把 Builder 移到目标块，所以此时读取的仍是分支的实际结束块。假分支也用相同方式记录 `elseEndBB`，因此假分支内部嵌套 if 时也适用。

本次重新运行当前 `main.cpp`，实际得到的两条 PHI 是：

```llvm
; 内层汇合块 ifcont4
%iftmp = phi double [ 1.000000e+01, %then2 ], [ 2.000000e+01, %else3 ]

; 外层汇合块 ifcont
%iftmp5 = phi double [ %iftmp, %ifcont4 ], [ 3.000000e+01, %else ]
```

每一组输入都是“值、前驱块”。PHI 根据控制流从哪个前驱进入当前块来选择对应的值。

```mermaid
flowchart TD
    E["entry：判断 a"] -->|真| T["then：判断 b"]
    E -->|假| F["else：30"]
    T -->|真| IT["then2：10"]
    T -->|假| IF["else3：20"]
    IT --> IM["ifcont4：内层 PHI"]
    IF --> IM
    IM --> OM["ifcont：外层 PHI"]
    F --> OM
```

以 `nested(1, 0)` 为例，执行路径为：

```text
entry → then → else3 → ifcont4 → ifcont
```

内层从 `else3` 取得 `20`；外层从 `ifcont4` 取得内层结果，最终返回 `20`。如果错误地把外层最初的 `then` 填进 PHI，它并没有直接跳到外层的 `ifcont`，输入块就与实际控制流不匹配。

本例文本中外层 `ifcont` 可以排在内层块前面。基本块在文件中的排列顺序不等于运行顺序，要沿 `br` 的目标读 CFG。

## 优化前后的观察与验收

本次用本机 LLVM **23.1.4** 重新编译了现有 `main.cpp`，没有改写手写源码。实际执行结果如下：

| 调用 | 预期值 | 实测值 |
| --- | ---: | ---: |
| `maybeinc(0, 4)` | 4 | 4 |
| `maybeinc(2, 4)` | 5 | 5 |
| `nested(1, 0)` | 20 | 20 |
| `nested(1, 1)` | 10 | 10 |
| `nested(0, 1)` | 30 | 30 |
| `reuse(3)` | 25 | 25 |
| `reuse(4)` | 36 | 36 |

最后两次沿用前面的 `def reuse(x) (x + 2) * (x + 2);`，在同一进程内验证旧的 JIT 连续调用仍可工作。

单独生成的 `nested` 优化前 IR 含两个 PHI，经过 `opt -passes=verify -disable-output` 检查，退出码为 0。当前函数优化流水线是 `InstCombine → Reassociate → GVN → SimplifyCFG`；本次优化后的 `nested` 中，两层分支和 PHI 被化简成了两个 `select`。所以追踪前端创建的块与 PHI 时，需要观察运行 Pass 之前的 IR。

## 今天要带走的理解

- 新语法要贯通词法、AST、解析入口、IR 生成和执行，漏掉任一入口都会断开流程。
- 父节点统一调用子节点的 `codegen()`；实际对象的类型决定进入变量、二元表达式还是 if 的实现。
- `codegen()` 构造 IR，Builder 管理插入位置，分支指令决定生成程序的执行路径。
- PHI 把结果值与实际前驱配对；递归生成可能改变 Builder 所在块，所以嵌套分支必须记录结束位置。
- 验收既看计算结果，也看优化前 CFG 与 PHI 是否匹配，并运行 IR 验证器。

下一步按手册继续第 5 章 `for/in`，重点观察初值、循环变量 PHI、步长和回边。本次尚未实现循环。

参考：[项目手册第 5 章](../Kaleidoscope-LLVM前端动手学习手册.md#第-5-章-从一条分支找到-phi-的前驱)；[当前手写代码](../main.cpp)；[LLVM 官方教程 §5.2](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html#if-then-else)。以上代码片段与运行观察以当前手写实现为准，未导入 LLVM 仓库的教程源码。
