# Kaleidoscope · 从手写前端到 ESP32-C6

跟着 [LLVM 官方教程](https://llvm.org/docs/tutorial/index.html) 用 C++ 手写了 Kaleidoscope 前端，完成了第 1～9 章。整个实验里用得最多的是 [`weigh`](./lab/demo.ks) 这个小函数。

```text
def weigh(x y)
    x + y * 2;
```

[前端](./main.cpp) 把这两行代码变成 [LLVM IR](./lab/demo.ll)。LLVM 的 RISC-V 后端生成 `weigh.o`，ESP-IDF 把它和 [C 调用方](./riscv-lab/weigh_c6/main/main.c) 链接进同一份固件。ESP32-C6 上的 `app_main()` 调用 `weigh(3.5, 4.5)`，串口记录了这次运行。

```text
I (220) main_task: Calling app_main()
result is 12.5
I (220) main_task: Returned from app_main()
```

## 从哪里开始

| 想看什么 | 阅读入口 |
| --- | --- |
| 按章节手写编译器 | [动手学习手册](./Docs/Kaleidoscope-LLVM前端动手学习手册.md) · [当前源码](./main.cpp) · [第 3～8 章的本机可执行文件](./kaleidoscope-ch/) |
| 回顾做过的实验 | [学习进度和复现记录](./Docs/Progress.md) · [与北大 SysY 实践的对照](./Docs/Kaleidoscope%20学习指导%28个人版%29.md) |
| 看可变变量如何变成 SSA | [llvm-ir-tests/](./llvm-ir-tests/) 中的 [sum.ks](./llvm-ir-tests/sum.ks) · [提升前](./llvm-ir-tests/sum.before.ll) · [提升后](./llvm-ir-tests/sum.ssa.ll) |
| 追踪一条指令如何使用寄存器和栈 | [lab/](./lab/) 中的 [keep 源码](./lab/keep.ks) · [机器 IR](./lab/keep-O3-spill.mir) · [最终汇编](./lab/keep-O3-spill.s) |
| 在开发板上调用 Kaleidoscope 函数 | [riscv-lab/](./riscv-lab/) · [ESP-IDF 工程](./riscv-lab/weigh_c6/) · [实机记录](./Docs/Progress.md#首次实机验证) |
| 了解后续选题 | [LLVM 学习路线](./Docs/LLVM系统学习初步方向.md) |

## 在本机运行 weigh

以下命令从仓库根目录执行，验证环境为 x86-64 Linux 和 Clang/LLVM 23.1.4。当前 `main.cpp` 保留第 9 章的调试信息，向标准错误输出 IR，因此用 `2>` 保存。第 8 章直接生成目标文件的版本见[复现步骤](./Docs/Progress.md#第-8-章实验复现)。

```bash
mkdir -p build/host
clang++ $(llvm-config --cxxflags) -O0 -g main.cpp \
  $(llvm-config --ldflags --libs all --system-libs) -o build/host/kaleidoscope
build/host/kaleidoscope < lab/demo.ks 2> build/host/weigh.ll
opt -passes=verify -disable-output build/host/weigh.ll
llc -O0 -filetype=obj build/host/weigh.ll -o build/host/weigh.o
clang lab/call.c build/host/weigh.o -o build/host/call
build/host/call
```

[本机调用方](./lab/call.c) 传入 `3` 和 `4`，预期输出 `11`。要在本机复现板上的 `12.5`，把实参改为 `3.5` 和 `4.5`，同时把 `printf` 的格式从 `%.0f` 改为 `%.1f`，再重新编译调用方。

## 构建 ESP32-C6 固件

实机实验使用第 8 章保存的 [demo.ll](./lab/demo.ll) 和 RV32 软浮点 ABI。仓库已保留 [weigh.o](./riscv-lab/weigh.o)，可以直接构建。要从 IR 重新生成它，见[实机实验步骤](./Docs/Progress.md#从-ir-到固件)。

下面使用 ESP-IDF v6.1.1，按本机安装位置调整第一行。构建和符号检查都可以在未连接开发板时完成。

```bash
source "$HOME/esp/esp-idf/export.sh"
idf.py -C riscv-lab/weigh_c6 -B "$PWD/build/esp32c6" -D IDF_TARGET=esp32c6 build
llvm-nm build/esp32c6/weight_c6.elf | grep -E ' (app_main|weigh|__adddf3)$'
```

工程目录名是 `weigh_c6`，[CMake 项目名](./riscv-lab/weigh_c6/CMakeLists.txt) 是 `weight_c6`，所以固件文件名为 `build/esp32c6/weight_c6.bin`。连接开发板后，按[烧录和串口验证步骤](./Docs/Progress.md#从-ir-到固件)检查输出。
