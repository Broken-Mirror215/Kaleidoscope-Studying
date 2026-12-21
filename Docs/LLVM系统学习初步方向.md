# LLVM系统学习初步方向

**学习路线**　Kaleidoscope 前端与交叉编译 → 编写第一个 LLVM Pass → LLVM IR Lab → MLIR Toy → 编译器优化专题

**当前进度（2026-12-15）**　已完成第 1～7 章。接下来学[手册第 8 章 · 生成目标文件与交叉编译](./Kaleidoscope-LLVM前端动手学习手册.md#第-8-章-生成目标文件与交叉编译)。第一步改造 [main.cpp](../main.cpp) 的顶层驱动，让 [sum.ks](../llvm%20ir%20tests/sum.ks) 的两个函数定义在读到 EOF 时仍留在同一个模块里。

## 一、Kaleidoscope · 从源码到 LLVM IR 和目标文件

以[本地动手学习手册](./Kaleidoscope-LLVM前端动手学习手册.md)为主线，按 [LLVM 官方教程](https://llvm.org/docs/tutorial/index.html) 的顺序分段手写。每次用一个小程序验证改动，保留输入和关键 IR。

- [x] 第 1～6 章。完成词法分析、解析与 AST、IR 生成、优化与 JIT、控制流和自定义运算符。用 [mandel.ks](../llvm%20ir%20tests/mandel.ks) 验证递归和嵌套循环。
- [x] 第 7 章预备实验。对照 [choose.ll](../llvm%20ir%20tests/choose.ll) 和 [choose.ssa.ll](../llvm%20ir%20tests/choose.ssa.ll)，看两条分支上的 `store` 如何变成汇合块里的一条 `phi`。
- [x] 第 7 章。完成可变变量、赋值、`var ... in` 和 `PromotePass`。`sumto(4)` 得到 10。对照 [sum.before.ll](../llvm%20ir%20tests/sum.before.ll) 和 [sum.ssa.ll](../llvm%20ir%20tests/sum.ssa.ll)，追踪 `i` 和 `total` 的两条 PHI。

### 第 8 章 · 在 x86-64 上交叉编译到 RISC-V

[官方第 8 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) 用宿主目标演示生成对象文件。这里用同一个 `weigh(x y)` 贯穿本机编译和交叉编译。先用 `llc` 做对照，再让自己手写的编译器生成两种目标文件。

- [ ] **8.1 从 JIT 到 AOT**　调整 `HandleDefinition` 和 `HandleTopLevelExpression`，在 EOF 检查完整模块。
- [ ] **8.2 选择目标**　区分宿主与目标，注册 X86 和 RISCV 后端，用 `TargetRegistry` 查找两个 triple 对应的目标。
- [ ] **8.3 创建 TargetMachine**　比较 CPU、指令集扩展和 ABI。用 `weigh` 观察浮点运算怎样实现、参数怎样传递。
- [ ] **8.4 配置模块**　按所选目标设置 triple 和 `DataLayout`，检查 RISC-V 模块是否还沿用本机 JIT 的布局。
- [ ] **8.5 生成目标文件**　跟踪 `addPassesToEmitFile` 和代码生成管线，写出 `output.o`，检查架构和 `weigh` 符号。
- [ ] **8.6 本机链接**　用 C 调用 x86-64 版本的 `weigh(3, 4)`，验证输出为 11。
- [ ] **交叉编译验收**　给编译器加入 `--target`，默认使用宿主。用同一份源码分别生成 `EM_X86_64` 和 `EM_RISCV` 目标文件，核对 RISC-V 的 `lp64d` ABI。
- [ ] **后端对照**　从同一份 IR 出发，对照两种架构指令选择后的 MIR 与反汇编，解释 `y * 2` 在哪里变成了加法。

### 第 9～10 章 · 调试与语言扩展

- [ ] 第 9 章。沿用第 8 章的本机 C 调用方，用调试器在 `weigh` 的乘加表达式处停下，查看 `x = 3` 和 `y = 4`。
- [ ] 第 10 章选做。按手册独立实现全局变量，检查同名形参能否遮蔽全局变量。

## 二、Writing an LLVM Pass · 从使用 Pass 到编写 Pass

第 4 章在前端调用了 `InstCombinePass` 和 `GVNPass`。接下来沿着 [Writing an LLVM Pass](https://llvm.org/docs/WritingAnLLVMNewPMPass.html) 学习 `run()` 接口，再读 [Using the New Pass Manager](https://llvm.org/docs/NewPassManager.html)，弄清 Pass 的注册、调度和分析结果的有效期。

- [ ] 手写只读的 `HelloWorld` Function Pass，编译成插件，用 `opt` 加载并运行。
- [ ] 把两份 `choose` IR 分别作为输入。两次都应报告函数名 `choose` 和 1 个形参，并验证 Pass 保持输入程序的 IR 不变。

## 三、LLVM IR Lab · 分析和修改已有 IR

LLVM IR Lab 是参考带教的学习安排组织的独立实验项目，章节顺序由项目自行设计。参考 [llvm-tutor](https://github.com/banach-space/llvm-tutor) 的示例和测试，逐个实现下列练习。每完成一个 Pass，就用 [lit 和 LLVM 测试指南](https://llvm.org/docs/TestingGuide.html) 组织回归用例，用 [FileCheck](https://llvm.org/docs/CommandGuide/FileCheck.html) 核对输出。

| 顺序 | 练习 | 如何验收 |
| --- | --- | --- |
| 1 | HelloWorld | 将上一阶段的插件接入自动测试，检查函数名和形参数量 |
| 2 | OpcodeCounter | 将分析与打印分开。对两份 `choose` 统计指令，确认 `store` 从 2 条变为 0 条，`phi` 从 0 条变为 1 条 |
| 3 | FunctionStats、CFGReport（独立练习） | 统计基本块和指令，列出前驱、后继和可达性。对照手画的控制流图，检查 `merge` 的两个前驱 |
| 4 | StaticCallCounter | 按被调函数统计模块内的直接调用点，用循环中的一次调用区分静态调用点数和运行时执行次数 |
| 5 | InjectFuncCall | 在函数入口插入日志调用。用 `opt -passes=verify` 检查 IR，再运行程序核对日志和原有返回值 |
| 选做 | RIV、DuplicateBB、MergeBB | 先用支配树判断可用的整数值，再练习复制和合并基本块，检查 PHI 的前驱和值是否匹配 |

查阅指令语义时用 [LLVM Language Reference](https://llvm.org/docs/LangRef.html)。保留第 7 章生成的 `sumto` IR，作为分支之外的循环测试用例。

## 四、MLIR Toy · 跟踪程序如何逐层降低

跟随 [MLIR Toy Tutorial](https://mlir.llvm.org/docs/Tutorials/Toy/)，用一个包含矩阵转置和逐元素乘法的例子贯穿各阶段。

- [ ] 从 AST 生成 Toy IR，定义自己的 Dialect 和 Operation。
- [ ] 观察规范化、函数内联和形状推断前后的 IR，说明哪些操作被消除，哪些张量形状变得已知。
- [ ] 跟踪同一个表达式从 Toy 操作到 Affine 循环，再到 LLVM 方言与 LLVM IR，核对最终计算结果。

## 五、编译器优化专题 · 从实验结果追到实现原理

| 从哪个实验出发 | 深入方向 | 要回答的问题 |
| --- | --- | --- |
| `choose`、`sumto` | SSA 构造、支配树、支配边界、`mem2reg` | 为什么这里需要 PHI，另一个汇合点却不需要？ |
| OpcodeCounter、InjectFuncCall | New Pass Manager、分析缓存与失效 | 插入一条调用后，哪些已计算的分析结果还能复用？ |
| 两次读取之间插入一次写入 | Alias Analysis、MemorySSA、GVN | 在什么条件下，第二次读取可以复用第一次的值？ |
| Toy 的逐元素计算 | 循环优化、向量化 | 哪些数据依赖会阻止迭代并行执行？怎样从 IR 和汇编中确认优化效果？ |

每次实验记录输入、预测、实际输出和解释。遇到差异时，留下能复现问题的最小用例，下一次改动后重新运行。
