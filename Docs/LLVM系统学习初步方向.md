# LLVM 系统学习路线

**学习路线**　Kaleidoscope 前端与交叉编译 → 编写第一个 LLVM Pass → LLVM IR Lab → MLIR Toy → 编译器优化专题

**阶段总结（2026-12-21）**　已完成 Kaleidoscope 第 1～9 章和 [ESP32-C6 实机实验](./Progress.md#首次实机验证)。这一阶段以串口输出 `result is 12.5` 收尾。第 10 章的全局变量练习保留为选做题，第二至第五部分是后续可选方向。

## 一、Kaleidoscope · 从源码到 LLVM IR 和目标文件

以[本地动手学习手册](./Kaleidoscope-LLVM前端动手学习手册.md)为主线，按 [LLVM 官方教程](https://llvm.org/docs/tutorial/index.html) 的顺序分段手写。每次用一个小程序验证改动，保留输入和关键 IR。

- [x] 第 1～6 章。完成词法分析、解析与 AST、IR 生成、优化与 JIT、控制流和自定义运算符。用 [mandel.ks](../llvm-ir-tests/mandel.ks) 验证递归和嵌套循环。
- [x] 第 7 章预备实验。对照 [choose.ll](../llvm-ir-tests/choose.ll) 和 [choose.ssa.ll](../llvm-ir-tests/choose.ssa.ll)，看两条分支上的 `store` 如何变成汇合块里的一条 `phi`。
- [x] 第 7 章。完成可变变量、赋值、`var ... in` 和 `PromotePass`。`sumto(4)` 得到 10。对照 [sum.before.ll](../llvm-ir-tests/sum.before.ll) 和 [sum.ssa.ll](../llvm-ir-tests/sum.ssa.ll)，追踪 `i` 和 `total` 的两条 PHI。

### 第 8 章 · 在 x86-64 上交叉编译到 RISC-V

[手册第 8 章](./Kaleidoscope-LLVM前端动手学习手册.md#第-8-章-生成目标文件与交叉编译)用同一个 `weigh(x y)` 贯穿本机编译和交叉编译。本章为 RV64 Linux 生成目标文件，核对了 ELF 文件头和反汇编。后来上板运行的是单独生成的 RV32 固件。第 8 章的代码可从[实验复现记录](./Progress.md#第-8-章实验复现)找回。

- [x] **8.1 从 JIT 到 AOT**　调整顶层驱动，[sum.ks](../llvm-ir-tests/sum.ks) 的两个函数定义在 EOF 时仍保留在同一个模块中。
- [x] **8.2 选择目标**　注册后端，用 `TargetRegistry` 查找两个 triple 对应的目标。
- [x] **8.3 创建 TargetMachine**　区分 CPU、指令集扩展和 ABI。比较 `lp64` 和 `lp64d` 的浮点参数传递方式。
- [x] **8.4 配置模块**　在函数优化前设置所选目标的 triple 和 `DataLayout`。
- [x] **8.5 生成目标文件**　用 `addPassesToEmitFile` 配置代码生成流程，检查 `output.o` 的架构和 `weigh` 符号。
- [x] **8.6 本机链接**　从 [C 程序](../lab/call.c) 调用 x86-64 版本的 `weigh(3, 4)`，输出 `11`。
- [x] **交叉编译验收**　用 `--target` 选择目标，同一份源码生成了 `EM_X86_64` 和 `EM_RISCV` 目标文件。
- [x] **后端对照**　从 [demo.ll](../lab/demo.ll) 出发，对照两种架构的 MIR 和反汇编。在 `-O2` 下，指令选择结束时已能看到 `y + y`。

### 第 9 章与 ESP32-C6 实验

- [x] **源码级调试**　在 [main.cpp](../main.cpp#L1152) 中记录函数、形参和指令位置。用 LLDB 在 `weigh` 的乘加表达式处读到 `x = 3` 和 `y = 4`，并验证行号随源码移动。
- [x] **RV32 交叉编译**　用 `llc` 和 `ilp32` ABI 生成 [weigh.o](../riscv-lab/weigh.o)。从两次 `__adddf3` 调用追踪软件浮点加法，在固件中确认调用目标为芯片 ROM。
- [x] **实机验证**　把目标文件链接进 [ESP-IDF 工程](../riscv-lab/weigh_c6/)。[app_main](../riscv-lab/weigh_c6/main/main.c#L7) 调用 `weigh(3.5, 4.5)`，ESP32-C6 的串口输出 `result is 12.5`。

### 第 10 章选做

- [ ] 按[手册第 10 章](./Kaleidoscope-LLVM前端动手学习手册.md#第-10-章-独立加一个全局变量)独立实现全局变量，检查同名形参能否遮蔽全局变量。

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
