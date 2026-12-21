# Kaleidoscope 学习进度

**2026-12-21**　完成第 9 章的本机调试实验。首次在 [ESP32-C6](#esp32-c6-实验) 上运行用 Kaleidoscope 编写的 `weigh` 函数。C 端调用 `weigh(3.5, 4.5)`，串口输出 `result is 12.5`。

## 第 1～7 章 · 从字符到 SSA

| 章节 | 已完成的工作 | 回看位置 |
| --- | --- | --- |
| 1 · 词法分析 | 识别关键字、数值、注释和标识符，允许名字包含下划线 | [gettok](../main.cpp#L104) |
| 2 · 解析与 AST | 用递归下降和运算符优先级建树。`x + y * 2` 的根是 `+`，右子树是 `y * 2` | [表达式解析](../main.cpp#L621) |
| 3 · LLVM IR | 用 `IRBuilder` 生成函数、调用和算术指令，沿 `fmul → fadd → ret` 追踪结果 | [BinaryExprAST](../main.cpp#L932) · [demo.ll](../lab/demo.ll) |
| 4 · 优化与 JIT | 运行函数优化流水线，用 ORC JIT 执行顶层表达式。`reuse(3) = 25` | [JIT 实验](../llvm-ir-tests/reuse-jit-demo.ll) |
| 5 · 控制流 | 为 `if` 和 `for` 建立基本块，按实际前驱为分支结果构造 PHI | [条件分支](../main.cpp#L983) · [循环](../main.cpp#L1025) |
| 6 · 自定义运算符 | 实现一元、二元运算符和自定义优先级，用 Mandelbrot 示例组合递归与循环 | [mandel.ks](../llvm-ir-tests/mandel.ks) |
| 7 · 可变变量 | 支持赋值、`var … in` 和作用域恢复。`sumto(4) = 10` | [sum.ks](../llvm-ir-tests/sum.ks) · [提升前](../llvm-ir-tests/sum.before.ll) · [提升后](../llvm-ir-tests/sum.ssa.ll) |

**两种 PHI 的来源。** 第 5 章的 `IfExprAST::codegen()` 为表达式结果直接创建 PHI。第 7 章先用 `alloca / load / store` 表示可变变量，再由 `mem2reg` 在循环头为 `i` 和 `total` 插入 PHI。更小的分支对照见 [choose.ll](../llvm-ir-tests/choose.ll) 和 [choose.ssa.ll](../llvm-ir-tests/choose.ssa.ll)。

## 第 8 章 · 从 JIT 到目标文件

[官方第 8 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) 演示本机编译。[手册的交叉编译实验](./Kaleidoscope-LLVM前端动手学习手册.md#第-8-章-生成目标文件与交叉编译) 用同一个 `weigh(x y)` 对比两个后端。

- [x] **8.1 保留完整模块。** 从 JIT 切换到 AOT 后，编译 `llvm-ir-tests/sum.ks` 时，`MainLoop()` 读到 EOF 后的模块同时包含 `binary:` 和 `sumto` 的定义。
- [x] **8.2～8.3 选择后端。** [驱动](../main.cpp#L1290) 注册后端，解析 `--target=<triple>`，用 `lookupTarget` 查找后端，再用 `createTargetMachine` 创建目标机器。省略参数时使用宿主，`--target=` 和未知架构均以状态码 1 退出。
- [x] **8.4 配置模块。** 在 [InitializeModuleAndManagers](../main.cpp#L884) 中设置 Triple 和 DataLayout，再进入解析循环。这样每个函数的优化 Pass 都能看到目标布局。
- [x] **8.5 写出目标文件。** [函数优化](../main.cpp#L902) 使用 New Pass Manager。[文件输出](../main.cpp#L1391) 这条路径用 `addPassesToEmitFile` 配置 Legacy Pass Manager，再对完整模块调用 `run`，把 `output.o` 写到进程工作目录。
- [x] **8.6 链接与交叉编译。** [call.c](../lab/call.c) 引用 `weigh`，目标文件定义 `weigh`。两种架构生成的 `.text` 分别与 `llc` 参考产物逐字节一致。

| 目标 | ELF 与调用约定 | 两个 `double` 实参 → 返回值 | 验收 |
| --- | --- | --- | --- |
| `x86_64-pc-linux-gnu` | `EM_X86_64`，System V AMD64 | `xmm0, xmm1 → xmm0` | C 调用 `weigh(3, 4)` 返回 `11` |
| `riscv64-unknown-linux-gnu` | `EM_RISCV`，`lp64d`，`EF_RISCV_FLOAT_ABI_DOUBLE` | `fa0, fa1 → fa0` | 已核对 ELF、符号和反汇编，尚未在 RISC-V 上执行 |

`+f,+d` 允许 RISC-V 后端使用单、双精度浮点指令。保持这两个扩展，只把 ABI 换成 `lp64`，同一个函数就会用 `a0, a1` 接收参数、用 `a0` 返回结果。

## 后端实验 · 限制寄存器后，为什么只有 keep 要访问栈？

### 1. 乘法在哪里消失

[demo.ll](../lab/demo.ll) 保留了 `fmul double %y, 2.0`。在本机 LLVM 23.1.4 上，`-O2` 的两个后端在指令选择结束时都已经算出了 `y + y`。观察 MIR 时要看 `body:`，文件顶部嵌入的 LLVM IR 仍会显示 `fmul`。

| 同一份输入 | x86-64 | RISC-V 64 |
| --- | --- | --- |
| `llc -O0` | `MULSDrr`、`ADDSDrr` | 两条 `FADD_D` |
| `llc -O2` | 两条 `ADDSDrr` | 两条 `FADD_D` |

固定 x86-64 和 `-O0`，只关掉 FastISel，乘加也变成了两次加法。`weigh` 在 x86-64 的 `-O3` 和 `-O2` 下得到相同的指令选择结果。下面的实验固定使用 `llc -O3`。

### 2. 活跃性、寄存器合并与分配

| 输入 | 刚算出 `y + y` 时仍要保留的值 | 默认 x86-64 结果 |
| --- | --- | --- |
| [weigh](../lab/demo.ks) · `x + y * 2` | `x`、`2y` | `xmm1` 可覆盖原来的 `y`，共用两个 XMM 寄存器 |
| [keep](../lab/keep.ks) · `(x + y * 2) + y` | `x`、`y`、`2y` | `xmm1` 保留 `y`，`xmm2` 保存 `2y`，共用三个 XMM 寄存器 |

- [weigh 分配前](../lab/x86-O3.mir#L74) → [分配后](../lab/x86-O3-regalloc.mir#L70)。双地址指令改写、寄存器合并、虚拟寄存器重写依次使 `COPY` 数量从 3 变成 5、3、0。Greedy 分配器先决定映射，`virtregrewriter` 再把它写入指令。
- [keep 分配前](../lab/keep-O3.mir#L76) → [分配后](../lab/keep-O3-regalloc.mir#L71)。原始 `y` 和 `2y` 的活跃区间重叠。默认的双地址 `addsd` 需要一次复制。开启 `+avx` 后，`vaddsd` 能把结果直接写入第三个寄存器，复制消失，仍需三个寄存器。

### 3. Spill、Reload 与红区（Red Zone）

用 `-stress-regalloc=2` 模拟寄存器紧张的情况。`weigh` 用两个 XMM 寄存器就够了，`keep` 要把原始 `y` 暂存到 [8 字节的栈槽 `%stack.0`](../lab/keep-O3-spill.mir#L64)。在 [keep.ll](../lab/keep.ll) 中，`mem2reg` 已经消去了形参 `x` 和 `y` 的 `alloca`。这个新栈槽由后端在寄存器分配时引入，到 `prolog-epilog` 阶段才确定最终寻址方式。

以 `keep(3, 4)` 为例，按顺序读[最终汇编](../lab/keep-O3-spill.s#L10)。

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

## 第 9 章 · 从机器地址找回源代码行

按[手册第 9 章](./Kaleidoscope-LLVM前端动手学习手册.md#第-9-章-把机器地址找回源代码行)完成了两个实验。

- [x] **生成调试信息。** [词法器](../main.cpp#L80)记录行列，AST 保存位置。[DIBuilder](../main.cpp#L1152) 描述函数和形参，[DILocation](../main.cpp#L789) 把指令关联到源码位置。用 [fib.ks](../lab/fib.ks) 验证递归调用的 IR，`opt -passes=verify` 通过。
- [x] **用断点验证行号和参数。** 驱动将[调试文件名固定为 `fib.ks`](../main.cpp#L1366)，因此在临时目录把 [demo.ks](../lab/demo.ks) 复制为 `fib.ks`。用 `llc -O0` 生成目标文件，`llvm-dwarfdump --verify` 通过。插入一个空行后，LLDB 的断点从第 2 行移到第 3 行，仍对应 `weigh + 12`。实际停下时读到 `x = 3`、`y = 4`，继续运行后 [C 调用方](../lab/call.c) 输出 `11`。

当前 [main.cpp](../main.cpp#L1388) 调用 `finalize()` 后向标准错误输出带调试信息的 IR。函数优化和直接写出 `output.o` 的代码暂时停用。下面的 RV32 实验直接使用第 8 章保留的 [demo.ll](../lab/demo.ll)。

## ESP32-C6 实验

### 开发板与工具链

| 检查项 | 实测结果 |
| --- | --- |
| 开发板 | `esptool flash-id` 识别到 ESP32-C6，修订版 v0.2，160 MHz，Flash 16 MB |
| 连接 | 本次 USB Serial/JTAG 端口为 `/dev/ttyACM1`。串口权限为临时授权，拔插后需重新确认端口和权限 |
| 主机与工具 | Arch Linux，`x86_64-pc-linux-gnu`。已激活 ESP-IDF v6.1.1，交叉编译器为 `riscv32-esp-elf-gcc` 15.2.0 |
| 编译目标 | ESP-IDF 的 `-march=rv32imac_zicsr_zifencei_zaamo_zalrsc`，ABI 为 `ilp32`。用 LLVM 的 `riscv32-unknown-elf` 目标生成 ELF32 目标文件 |

### 从 weigh 到软件浮点加法

[weigh(x y)](../lab/demo.ks) 计算 `x + y * 2`。这块板子的指令集没有 F、D 扩展。对 [demo.ll](../lab/demo.ll) 运行 `llc -O2` 后，汇编中出现两次 `call __adddf3`。按 `weigh(3, 4)` 手算，第一次算 `4 + 4 = 8`，第二次算 `3 + 8 = 11`。

- **传参和栈帧。** 每个 `double` 占两个 32 位寄存器。按低位、高位的顺序，`x` 在 `(a0, a1)`，`y` 在 `(a2, a3)`，结果在 `(a0, a1)`。第一次调用前将 `x` 存入 `(s1, s0)`。函数用 16 字节栈帧保存 `ra`、`s0` 和 `s1` 的原值。
- **查找实现。** `nm` 在 `weigh.o` 中显示 `U __adddf3`（待解析的引用），在匹配当前指令集和 ABI 的 `libgcc.a` 中找到 `adddf3.o:00000000 T __adddf3`（函数定义）。用 `ar` 提取到 `riscv-lab/adddf3.o`。这里的零是节内偏移，最终地址要等链接后才能确定。
- **对阶和舍入。** 从 IEEE 754 的符号、指数和尾数字段追踪 `3.0 + 8.0`。指数差为 `1024 - 1026 = -2`，沿 `.L3 → .L18` 恢复 `3.0` 的隐藏位，将有效数右移 2 位对阶。运算中为舍入预留保护位、舍入位和粘滞位（G、R、S）。
- **用 32 位指令处理 64 位数据。** `sll / srl / or` 完成跨寄存器移位，`snez / or` 将移出部分是否含有 1 记入粘滞位。读到 `.L25` 时，用 `sltu` 比较低 32 位的和与原加数，若和更小，就向高 32 位进 1。

### 首次实机验证

- [x] **编译和链接。** 用 `llc` 将 [demo.ll](../lab/demo.ll) 编译成 `riscv-lab/weigh.o`。[main 组件](../riscv-lab/weigh_c6/main/CMakeLists.txt) 将它和 `main.c.obj` 一起打包进 `libmain.a`。第一次链接报 `undefined reference to weigh`，将误写的 `WEIGHT_OBJ` 改回 `WEIGH_OBJ` 后通过。
- [x] **核对调用路径。** [ESP-IDF 工程](../riscv-lab/weigh_c6/CMakeLists.txt) 生成了 `weight_c6.elf` 和 `weight_c6.bin`。本次 ELF 中，`app_main` 调用 `weigh`（`0x42007d1e`），两次 `__adddf3` 调用都指向芯片 ROM 的 `0x400009f4`。前面提取的 `adddf3.o` 用于反汇编学习。
- [x] **烧录和运行。** [app_main](../riscv-lab/weigh_c6/main/main.c#L7) 使用实参 `3.5` 和 `4.5`。串口结果与 `3.5 + 4.5 × 2 = 12.5` 一致，函数正常返回。

```text
I (220) main_task: Calling app_main()
result is 12.5
I (220) main_task: Returned from app_main()
```

启动时检测到 16 MB Flash，固件镜像头配置为 2 MB。系统按 2 MB 使用，容量提示未影响本次运行。

### 从 IR 到固件

从仓库根目录运行。[main 组件](../riscv-lab/weigh_c6/main/CMakeLists.txt) 直接链接仓库中的 `riscv-lab/weigh.o`。要验证它的来源，可以用 LLVM 23.1.4 从 [demo.ll](../lab/demo.ll) 重新生成一份，放在 `build/` 下比较。两份文件相同时，`cmp` 成功退出且没有输出。

```bash
mkdir -p build
llc -O2 -mtriple=riscv32-unknown-elf -mattr=+m,+a,+c,+zicsr,+zifencei \
    -target-abi=ilp32 -filetype=obj lab/demo.ll -o build/weigh-rv32.o
cmp build/weigh-rv32.o riscv-lab/weigh.o
```

修改 IR 后，若要让固件使用新实现，将上面 `llc` 的输出路径改为 `riscv-lab/weigh.o`，再按 [README 的构建步骤](../README.md#构建-esp32-c6-固件)生成固件。CMake 会记录源码的绝对路径，目录改名后使用新的 `build/esp32c6/`，避免复用旧缓存。

**烧录会覆盖板上的引导程序、分区表和应用。** 确认可以覆盖，且端口与本次连接的开发板匹配后，在已激活 ESP-IDF 的同一个终端里执行。下面使用首次实验的端口，按 `Ctrl + ]` 退出串口监视器。

```bash
idf.py -C riscv-lab/weigh_c6 -B "$PWD/build/esp32c6" -p /dev/ttyACM1 flash monitor
```

<details>
<summary>复查 RV32 汇编、库符号和进位指令</summary>

从项目根目录运行。先查看 `weigh` 的汇编和目标文件中的符号，再定位对应的运行时库，查看其中的加法指令。

```bash
source "$HOME/esp/esp-idf/export.sh"
llc -O2 -mtriple=riscv32-unknown-elf -mattr=+m,+a,+c,+zicsr,+zifencei \
    -target-abi=ilp32 lab/demo.ll -o -
llc -O2 -mtriple=riscv32-unknown-elf -mattr=+m,+a,+c,+zicsr,+zifencei \
    -target-abi=ilp32 -filetype=obj lab/demo.ll -o - | llvm-nm -

march=rv32imac_zicsr_zifencei_zaamo_zalrsc
libgcc=$(riscv32-esp-elf-gcc -march="$march" -mabi=ilp32 -print-libgcc-file-name)
riscv32-esp-elf-nm -A --defined-only "$libgcc" | grep -w __adddf3
fpdir="$PWD/riscv-lab"
mkdir -p "$fpdir"
if [ ! -f "$fpdir/adddf3.o" ]; then
    (cd "$fpdir" && riscv32-esp-elf-ar x "$libgcc" adddf3.o)
fi
riscv32-esp-elf-objdump -dr --start-address=0x178 --stop-address=0x188 "$fpdir/adddf3.o"
```

这里的反汇编偏移对应本次使用的 GCC 15.2.0 工具链。

</details>

## 第 8 章实验复现

从项目根目录运行。记录时使用 Clang/LLVM 23.1.4，宿主为 `x86_64-pc-linux-gnu`。下面从提交 `54c0c8b` 取出第 8 章的源码，在临时目录编译，保留当前的 `main.cpp` 和 `lab/output.o`。

<details>
<summary>从 main.cpp 编译两个目标，检查符号并运行本机版本</summary>

```bash
work=$(mktemp -d)
host=$(llvm-config --host-target)
rv=riscv64-unknown-linux-gnu
git show 54c0c8b:main.cpp > "$work/main.cpp"
clang++ $(llvm-config --cxxflags) -O0 -g "$work/main.cpp" \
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
