# Kaleidoscope 学习指导（个人版）

做完北大的 SysY 编译实践后，我按[动手手册](./Kaleidoscope-LLVM前端动手学习手册.md)手写了 Kaleidoscope 第 1～9 章。最后，我让 ESP32-C6 上的 C 程序调用自己写的 `weigh(3.5, 4.5)`，串口输出了 `result is 12.5`。

这份笔记用来对照两次编译器实践。要找实验命令和输出，见[学习进度](./Progress.md)。第 10 章的全局变量练习仍为选做题，其他选题见[后续学习路线](./LLVM系统学习初步方向.md)。

## 用一个函数回顾整个过程

从 [demo.ks](../lab/demo.ks) 的 `x + y * 2` 出发，沿着同一个表达式检查每一层的结果。

| 复习问题 | 可以在哪里找到答案 |
| --- | --- |
| 为什么先算乘法？ | [解析器](../main.cpp#L621)先把 `y * 2` 组成子树，再把它交给加法节点。[demo.ll](../lab/demo.ll) 中的 `fadd` 直接使用 `fmul` 的结果。 |
| 同一个函数为什么有两个测试结果？ | [本机调用方](../lab/call.c) 传入 `3, 4`，返回 `11`。[板上的调用方](../riscv-lab/weigh_c6/main/main.c#L7) 传入 `3.5, 4.5`，返回 `12.5`。 |
| 调试器怎么知道正在执行哪一行？ | [第 9 章实验](./Kaleidoscope-LLVM前端动手学习手册.md#第-9-章-把机器地址找回源代码行)用调试信息将机器地址映射到源码。在函数体前插入一个空行后，断点跟着从第 2 行移到第 3 行。 |
| 板子没有双精度浮点指令，怎么算出结果？ | [RV32 汇编](./Progress.md#从-weigh-到软件浮点加法)里有两次 `__adddf3` 调用。查看[最终链接结果](./Progress.md#首次实机验证)，两次调用都指向 ESP32-C6 的 ROM。 |

## 两套教程在哪些地方重合

北大在 Lv1 就把一个 `main` 函数从源代码翻译到 Koopa IR，Lv2 开始输出 RISC-V 汇编，此后每加一个语言特性，就沿着前后端继续做。Kaleidoscope 先用两章完成词法、语法和 AST，第 3 章才生成 LLVM IR。LLVM 第 2 章同时用到了北大 Lv1 的 AST、Lv3 的表达式和 Lv8 的函数。[北大实践目录](https://pku-minic.github.io/online-doc/#/) · [LLVM 教程目录](https://llvm.org/docs/tutorial/index.html)

| 主题 | 北大实践做过什么 | 读 Kaleidoscope 时看什么 |
| --- | --- | --- |
| 词法、语法与优先级 | 用 Flex/Bison 从源代码建 AST，`MulExp` 和 `AddExp` 的文法层次使 `a+b*c` 建成 `a+(b*c)`。[Lv1.3 解析与 AST](https://pku-minic.github.io/online-doc/#/lv1-main/parsing-main) · [Lv3.2 算术表达式](https://pku-minic.github.io/online-doc/#/lv3-expr/arithmetic-exprs) | 第 1 章手写 `gettok()`，第 2 章用 `CurTok` 记住当前 token。跟着 `ParsePrimary()` 和 `ParseBinOpRHS()`，可以看清同一棵树为什么先合并 `b*c`。[§1.2 词法器](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html#the-lexer) · [§2.5 二元表达式](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html#binary-expression-parsing) |
| 函数声明、定义与调用 | 处理形参、实参和 `call`。SysY 源码可以直接调用 `getint()`，生成 Koopa IR 时要先给出对应的 `decl`。[Lv8.1 函数](https://pku-minic.github.io/online-doc/#/lv8-func-n-global/func-def-n-call) · [Lv8.2 库函数](https://pku-minic.github.io/online-doc/#/lv8-func-n-global/lib-funcs) | `extern sin(x)` 在源程序里给出函数原型。`def` 复用 `ParsePrototype()`，再把原型和函数体一起放进 `FunctionAST`。[§2.6 函数解析](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html#parsing-the-rest) |
| 从 AST 生成 IR | 遍历表达式树，把子表达式的结果用作下一条 Koopa IR 指令的操作数。[Lv1.4 IR 生成](https://pku-minic.github.io/online-doc/#/lv1-main/ir-gen) | 第 3 章沿用这个顺序。每个表达式节点的 `codegen()` 返回 `Value*`，父节点把它交给 `IRBuilder` 来构造指令。[第 3 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl03.html) |
| 分支、循环与基本块 | 用 `br`、`jump` 和基本块实现 `if/else`、`while`。Lv9+.4 还讲了怎样用基本块参数接收不同前驱传来的值。[Lv6.1 分支](https://pku-minic.github.io/online-doc/#/lv6-if/if-else) · [Lv7.1 循环](https://pku-minic.github.io/online-doc/#/lv7-while/while) · [Lv9+.4 SSA](https://pku-minic.github.io/online-doc/#/lv9p-reincarnation/ssa-form) | 第 5 章给 `if/then/else` 和 `for` 建基本块。Kaleidoscope 的 `if` 本身有值，在汇合块里用 `phi` 选出实际执行的分支所产生的值。可以把它和 Koopa 基本块参数并排看。[第 5 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html) |
| 变量、作用域与赋值 | 用符号表管理名字和作用域，用 `alloc`、`load`、`store` 表示变量的存储和读写。[Lv4.2 变量与赋值](https://pku-minic.github.io/online-doc/#/lv4-const-n-var/var-n-assign) · [Lv5.1 作用域](https://pku-minic.github.io/online-doc/#/lv5-block-n-scope/implementing) | 第 7 章先生成 `alloca`、`load`、`store`。重点是对照 `mem2reg` 前后的 IR，看哪些局部变量被提升为 SSA 值，哪些汇合点需要 `phi`。[第 7 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl07.html) |
| 目标代码 | 自己把 Koopa IR 翻译成 RISC-V 汇编，处理参数传递、栈帧和调用约定。[Lv2.2 目标代码](https://pku-minic.github.io/online-doc/#/lv2-code-gen/code-gen) · [Lv8.1 函数调用](https://pku-minic.github.io/online-doc/#/lv8-func-n-global/func-def-n-call) | 第 8 章用 `TargetRegistry` 选择后端，用 `TargetMachine` 生成目标文件。对照 x86-64 和 RISC-V 的参数寄存器、浮点运算和返回指令。[第 8 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) |

## 从第 7 章接到第 8 章

1. **从模块所有权开始。** 用 [sum.ks](../llvm-ir-tests/sum.ks) 跟踪第 7 章的 `std::move(TheModule)`。当第二个函数生成完毕时，第一个函数的定义在哪里？改成 AOT 后，再从 EOF 时的完整模块里找这两个定义。
2. **把 SysY 的传参经验带回来。** 以前看整数参数时常追踪 `a0`、`a1`。这次 `weigh` 的参数都是 `double`。保持 RISC-V 浮点扩展不变，在 `lp64` 和 `lp64d` 之间切换，标出参数进入函数和结果返回时经过的寄存器。
3. **从机器指令回看 IR。** 给 `weigh(3, 4)` 手算一遍寄存器里的值。若反汇编里找不到乘法，回到 [demo.ll](../lab/demo.ll) 和[指令选择后的 MIR](../lab/x86-O3.mir#L74)，判断在哪个观察点已经出现了 `y + y`。

## 回顾第 2 章到第 3 章

早期练习用 `net_sum` 从熟悉的 AST 找到新生成的 LLVM 指令。它和第 8 章的 `weigh` 使用相同的表达式。

```text
def net_sum(x y)
    x + y * 2;
```

1. **从第 2 章的树出发。** 函数原型保存 `net_sum` 和形参 `x`、`y`。函数体的根是 `+`，左孩子是变量 `x`，右孩子是 `y * 2` 这棵乘法子树。这棵树可以沿着 `ParsePrototype()`、`ParseExpression()` 和创建 `BinaryExprAST` 的位置核对。[main.cpp](../main.cpp)
2. **用北大的经验预测输出。** 假设在 SysY 里把参数和返回值都写成 `int`，Koopa IR 会先用 `mul` 得到乘积，再让 `add` 使用这个结果，最后 `ret` 返回和。
3. **第 3 章追同一个值。** Kaleidoscope 的数值类型是 `double`。乘法节点调用 `CreateFMul` 得到一个 `Value*`，加法节点拿它作为右操作数调用 `CreateFAdd`。读自己生成的 IR 时，圈出 `fmul` 的结果，再找它在 `fadd` 的哪个位置被使用。这就把熟悉的 AST 遍历和 LLVM 的 C++ 接口接起来了。[官方 §3.3 表达式代码生成](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl03.html#expression-code-generation)

## 值得放慢的章节

- **第 4 章，JIT 和优化。** 跟一条顶层表达式，看匿名函数怎样交给 JIT、怎样被调用并返回数值。再对照优化前后的 IR，观察 Pass 改掉了哪些指令。[第 4 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html)
- **第 6 章，用户自定义运算符。** 回想第 2 章给 `/` 设置优先级的那一行。这里更进一步，语言的使用者可以在源程序里声明运算符和优先级，改变解析器随后怎样建树。[第 6 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl06.html)
- **第 8 章，交叉编译。** 从 `--target` 跟到模块的 triple 和 `DataLayout`，再检查生成的 ELF 文件头。能把源程序、编译器选择的目标和机器指令对应起来，就能解释交叉编译发生在哪里。[官方 §8.2](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#choosing-a-target)
- **第 9 章，调试信息。** 从一次源码断点往回看，弄清前端如何记录函数、变量和源码位置，使调试器能把机器指令对应回源程序。[第 9 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl09.html)
