# Kaleidoscope 学习进度


## 第 1～7 章 · 从字符到 SSA

| 章节 | 已完成的工作 | 回看位置 |
| --- | --- | --- |
| 1 · 词法分析 | 识别关键字、数值、注释和标识符，允许名字包含下划线 | [gettok](./main.cpp#L78) |
| 2 · 解析与 AST | 用递归下降和运算符优先级建树。`x + y * 2` 的根是 `+`，右子树是 `y * 2` | [表达式解析](./main.cpp#L580) |
| 3 · LLVM IR | 用 `IRBuilder` 生成函数、调用和算术指令，沿 `fmul → fadd → ret` 追踪结果 | [BinaryExprAST](./main.cpp#L851) · [demo.ll](./lab/demo.ll) |
| 4 · 优化与 JIT | 运行函数优化流水线，用 ORC JIT 执行顶层表达式。`reuse(3) = 25` | [JIT 实验](./tests/reuse-jit-demo.ll) |
| 5 · 控制流 | 为 `if` 和 `for` 建立基本块，按实际前驱为分支结果构造 PHI | [条件分支](./main.cpp#L899) · [循环](./main.cpp#L937) |
| 6 · 自定义运算符 | 实现一元、二元运算符和自定义优先级，用 Mandelbrot 示例组合递归与循环 | [mandel.ks](./tests/mandel.ks) |
| 7 · 可变变量 | 支持赋值、`var … in` 和作用域恢复。`sumto(4) = 10` | [sum.ks](./tests/sum.ks) · [提升前](./tests/sum.before.ll) · [提升后](./tests/sum.ssa.ll) |

**两种 PHI 的来源。** 第 5 章的 `IfExprAST::codegen()` 为表达式结果直接创建 PHI。第 7 章先用 `alloca / load / store` 表示可变变量，再由 `mem2reg` 在循环头为 `i` 和 `total` 插入 PHI。更小的分支对照见 [choose.ll](./tests/choose.ll) 和 [choose.ssa.ll](./tests/choose.ssa.ll)。

## 第 8 章 · 从 JIT 到目标文件

[官方第 8 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) 演示本机编译。[手册的交叉编译实验](./Kaleidoscope-LLVM前端动手学习手册.md#第-8-章-生成目标文件与交叉编译) 用同一个 `weigh(x y)` 对比两个后端。

- [x] **8.1 保留完整模块。** 从 JIT 切换到 AOT 后，编译 `tests/sum.ks` 时，`MainLoop()` 读到 EOF 后的模块同时包含 `binary:` 和 `sumto` 的定义。
- [x] **8.2～8.3 选择后端。** [驱动](./main.cpp#L1174) 注册后端，解析 `--target=<triple>`，用 `lookupTarget` 查找后端，再用 `createTargetMachine` 创建目标机器。省略参数时使用宿主，`--target=` 和未知架构均以状态码 1 退出。
- [x] **8.4 配置模块。** 在 [InitializeModuleAndManagers](./main.cpp#L803) 中设置 Triple 和 DataLayout，再进入解析循环。这样每个函数的优化 Pass 都能看到目标布局。
- [x] **8.5 写出目标文件。** [函数优化](./main.cpp#L821) 使用 New Pass Manager。[文件输出](./main.cpp#L1251) 这条路径用 `addPassesToEmitFile` 配置 Legacy Pass Manager，再对完整模块调用 `run`，把 `output.o` 写到进程工作目录。
- [x] **8.6 链接与交叉编译。** [call.c](./lab/call.c) 引用 `weigh`，目标文件定义 `weigh`。两种架构生成的 `.text` 分别与 `llc` 参考产物逐字节一致。

| 目标 | ELF 与调用约定 | 两个 `double` 实参 → 返回值 | 验收 |
| --- | --- | --- | --- |
| `x86_64-pc-linux-gnu` | `EM_X86_64`，System V AMD64 | `xmm0, xmm1 → xmm0` | C 调用 `weigh(3, 4)` 返回 `11` |
| `riscv64-unknown-linux-gnu` | `EM_RISCV`，`lp64d`，`EF_RISCV_FLOAT_ABI_DOUBLE` | `fa0, fa1 → fa0` | 已核对 ELF、符号和反汇编，尚未在 RISC-V 上执行 |

`+f,+d` 允许 RISC-V 后端使用单、双精度浮点指令。保持这两个扩展，只把 ABI 换成 `lp64`，同一个函数就会用 `a0, a1` 接收参数、用 `a0` 返回结果。

## 后端实验 · 限制寄存器后，为什么只有 keep 要访问栈？

### 1. 乘法在哪里消失

[demo.ll](./lab/demo.ll) 保留了 `fmul double %y, 2.0`。在本机 LLVM 23.1.4 上，`-O2` 的两个后端在指令选择结束时都已经算出了 `y + y`。观察 MIR 时要看 `body:`，文件顶部嵌入的 LLVM IR 仍会显示 `fmul`。

| 同一份输入 | x86-64 | RISC-V 64 |
| --- | --- | --- |
| `llc -O0` | `MULSDrr`、`ADDSDrr` | 两条 `FADD_D` |
| `llc -O2` | 两条 `ADDSDrr` | 两条 `FADD_D` |

固定 x86-64 和 `-O0`，只关掉 FastISel，乘加也变成了两次加法。`weigh` 在 x86-64 的 `-O3` 和 `-O2` 下得到相同的指令选择结果。下面的实验固定使用 `llc -O3`。

### 2. 活跃性、寄存器合并与分配

| 输入 | 刚算出 `y + y` 时仍要保留的值 | 默认 x86-64 结果 |
| --- | --- | --- |
| [weigh](./lab/demo.ks) · `x + y * 2` | `x`、`2y` | `xmm1` 可覆盖原来的 `y`，共用两个 XMM 寄存器 |
| [keep](./lab/keep.ks) · `(x + y * 2) + y` | `x`、`y`、`2y` | `xmm1` 保留 `y`，`xmm2` 保存 `2y`，共用三个 XMM 寄存器 |

- [weigh 分配前](./lab/x86-O3.mir#L74) → [分配后](./lab/x86-O3-regalloc.mir#L70)。双地址指令改写、寄存器合并、虚拟寄存器重写依次使 `COPY` 数量从 3 变成 5、3、0。Greedy 分配器先决定映射，`virtregrewriter` 再把它写入指令。
- [keep 分配前](./lab/keep-O3.mir#L76) → [分配后](./lab/keep-O3-regalloc.mir#L71)。原始 `y` 和 `2y` 的活跃区间重叠。默认的双地址 `addsd` 需要一次复制。开启 `+avx` 后，`vaddsd` 能把结果直接写入第三个寄存器，复制消失，仍需三个寄存器。

### 3. Spill、Reload 与红区（Red Zone）

用 `-stress-regalloc=2` 模拟寄存器紧张的情况。`weigh` 用两个 XMM 寄存器就够了，`keep` 要把原始 `y` 暂存到 [8 字节的栈槽 `%stack.0`](./lab/keep-O3-spill.mir#L64)。在 [keep.ll](./lab/keep.ll) 中，`mem2reg` 已经消去了形参 `x` 和 `y` 的 `alloca`。这个新栈槽由后端在寄存器分配时引入，到 `prolog-epilog` 阶段才确定最终寻址方式。

以 `keep(3, 4)` 为例，按顺序读[最终汇编](./lab/keep-O3-spill.s#L10)。

| 指令 | 值的去向 |
| --- | --- |
| `movsd %xmm1, -8(%rsp)` | Spill，将原始的 `4` 写入栈槽 |
| `movsd -8(%rsp), %xmm1` | Reload，把 `4` 读回寄存器 |
| `addsd %xmm1, %xmm1` | `xmm1 = 8`，原始的 `4` 仍在栈上 |
| `addsd %xmm1, %xmm0` | `xmm0 = 3 + 8 = 11` |
| `addsd -8(%rsp), %xmm0` | Folded Reload，加法指令直接读栈，得到 `11 + 4 = 15` |

**为什么用了栈，却没看到 `subq`？** Linux x86-64 的 System V ABI 在当前 `%rsp` 下方保留 128 字节红区，信号处理程序会避开它。`keep` 是叶函数，不再调用别的函数。保存 `y` 所需的 8 字节正好位于红区内。

```text
高地址
  rsp      … rsp + 7     调用者留给 keep 的返回地址
  rsp - 8  … rsp - 1     暂存 y，占红区最上方的 8 字节
  rsp - 128 … rsp - 9    红区剩余 120 字节
低地址
```

若此时执行普通的 `call`，新返回地址就会占用原来的 `rsp - 8`。需要跨调用保留的值不能依赖这块空间。

**关闭红区的对照。** 只给 `keep` 加上 `noredzone` 后，LLVM 用 `pushq %rax` 让 `%rsp` 减少 8，再用 `(%rsp)` 访问同一地址。写入 `y` 时，栈上刚压入的旧值就被覆盖了。最后的 `popq %rax` 让 `%rsp` 回到入口位置。两版都返回 `15`。

## 复现实验

从项目根目录运行。记录时使用 Clang/LLVM 23.1.4，宿主为 `x86_64-pc-linux-gnu`。本地 `lab/kaleidoscope-ch8` 支持 `--target`，`kaleidoscope-ch/kaleidoscope-ch8` 还是旧版本。下面从当前源码重新构建，把产物写到临时目录，保留原有的 `lab/output.o`。

<details>
<summary>从 main.cpp 编译两个目标，检查符号并运行本机版本</summary>

```bash
work=$(mktemp -d)
host=$(llvm-config --host-target)
rv=riscv64-unknown-linux-gnu
clang++ $(llvm-config --cxxflags) -O0 -g main.cpp \
  $(llvm-config --ldflags --libs all --system-libs) -o "$work/ch8"

for triple in "$host" "$rv"; do
  mkdir -p "$work/$triple"
  (cd "$work/$triple" && ../ch8 --target="$triple") \
    < lab/demo.ks > "$work/$triple/before.ll" 2> "$work/$triple/build.log"
  obj="$work/$triple/output.o"
  llvm-readobj -h "$obj" | rg 'Machine:|EF_RISCV_FLOAT_ABI'
  llvm-nm --defined-only "$obj"
  llvm-objdump -d "$obj"
done

clang lab/call.c "$work/$host/output.o" -o "$work/call"
"$work/call"
```

</details>

<details>
<summary>固定 -O3 和两个可分配寄存器，只改变红区设置</summary>

```bash
work=$(mktemp -d)
sed '/^define double @keep(/s/) {/) noredzone {/' lab/keep.ll > "$work/off.ll"

for input in lab/keep.ll "$work/off.ll"; do
  echo "$input"
  llc -O3 -mtriple=x86_64-pc-linux-gnu -stress-regalloc=2 \
    -verify-machineinstrs "$input" -o "$work/keep.s"
  sed -n '/^keep:/,/retq/p' "$work/keep.s"
  clang -Dweigh=keep lab/call.c "$work/keep.s" -o "$work/check"
  "$work/check"
done
```

`-Dweigh=keep` 让 C 调用方在预处理时改用同签名的 `keep`，不用编辑 `call.c`。两次都应输出 `15`。

</details>
