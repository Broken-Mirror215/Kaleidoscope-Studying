# Kaleidoscope LLVM 前端动手学习手册

官方教程从 `fib` 和外部函数开始介绍 Kaleidoscope。下面的 `weigh` 是手册选用的贯穿示例，函数体里只有乘法和加法。先预测 `weigh(3, 4)` 的结果，再画出函数体的表达式树。[官方第 1 章 §1.1](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html#the-kaleidoscope-language)

```text
def weigh(x y) x + y * 2;
```

你会让同一行代码经过解析器、LLVM IR、JIT 和目标文件，最后在调试器里找到它的源代码行。沿途要亲手加一个运算符、生成一个有分支的函数，再用 `opt` 看可变变量怎样变成 SSA。这样，等你回到熟悉的 LLVM Pass 和后端时，手里已经有了自己能解释来源的 IR。[LLVM 官方教程总览](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/index.html)

按官方顺序学习时，打开左列的原文，用中间列定位示例。做完一章后，可以选右列的练习，在自己的工作副本上试一次改动。

| 官方章节与阅读重点 | 原文中的例子或实现 | 本手册的动手练习 |
| --- | --- | --- |
| [1 · 语言与词法器](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html) | `fib`、`extern`、`gettok()`、多小数点的例子 | [追踪 token，给标识符加 `_`](#第-1-章-kaleidoscope-语言与词法器) |
| [2 · 解析器与 AST](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html) | 函数 `foo`、调用、优先级、顶层驱动 | [画 `weigh` 的树，添加 `/` 并打印归约顺序](#第-2-章-让解析器决定先算哪一项) |
| [3 · 生成 LLVM IR](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl03.html) | 表达式、函数声明和定义，调用 `cos` | [生成 `weigh.ll`，给 `quarter` 生成 `fdiv`](#第-3-章-把-ast-降为-llvm-ir) |
| [4 · 优化与 JIT](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html) | 常量折叠、`test` 的重复运算、JIT 执行 | [对 `reuse` 单跑 GVN 并验证 JIT 结果](#第-4-章-让-jit-算出结果再单独运行-pass) |
| [5 · 控制流](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html) | `fib` 的条件分支、`printstar` 的循环 | [画 `nested` 的 CFG，给 PHI 配对前驱](#第-5-章-从一条分支找到-phi-的前驱) |
| [6 · 自定义运算符](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl06.html) | 一元和二元运算符、Mandelbrot 集 | [定义 `@` 和 `~`，改变优先级](#第-6-章-用-kaleidoscope-定义运算符) |
| [7 · 可变变量](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl07.html) | 可提升的栈槽、赋值、`var`、迭代函数 `fibi` | [写 `sumto`，单跑 `mem2reg`](#第-7-章-用可变变量亲手做一次-mem2reg) |
| [8 · 生成目标文件](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) | 选择 target、生成 `output.o`、链接 `average` | [在 x86-64 上交叉编译到 RISC-V，对照 MIR 与反汇编](#第-8-章-生成目标文件与交叉编译) |
| [9 · 调试信息](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl09.html) | AOT 模式、`fib.ks`、DWARF、参数与源代码位置 | [在 `weigh` 上设断点、读取参数、移动源代码行](#第-9-章-把机器地址找回源代码行) |
| [10 · 总结与 LLVM IR](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl10.html) | 语言扩展方向、IR 性质、布局与栈帧技巧 | [从官方建议中选全局变量，自行设计 `global` 语法](#第-10-章-独立加一个全局变量) |

第 1 章的词法器完整代码见官方第 2 章。第 2～9 章的官方页面末尾都有 Full Code Listing，可与本机对应的章节快照对照。每次先读题，写下预测，再改工作副本。卡住时先看题旁指定的函数，再看对应官方章节。记下输入、预测和实际观察，最后用一行源码解释差异。做完再翻到[分级提示和核对结果](#分级提示和核对结果)。

## 准备实验目录

命令按 Linux 和 Bash 编写。本机验证环境为 Clang/LLVM **23.1.4**，目标为 **`x86_64-pc-linux-gnu`**。在线教程随 LLVM 主干更新，实验使用与本机库配套的发布标签。例如第 4 章的 `PassBuilder` 构造方式在主干和这个标签中就有差异。查 API 时以你实际编译的 `toy.cpp` 和头文件为准。[LLVM 23 系列教程](https://releases.llvm.org/23.1.0/docs/tutorial/MyFirstLanguageFrontend/index.html) · [23.1.4 官方示例源码](https://github.com/llvm/llvm-project/tree/llvmorg-23.1.4/llvm/examples/Kaleidoscope)

在你的学习目录执行下面的命令。如果平时用 zsh，可以先输入 `bash`，后续命令在同一个终端运行。已有 `work/Chapter2/toy.cpp` 和 `toy2` 时，可以直接开始第 1 章。想比较官方原版，或准备学习第 3 章时，再补齐章节快照。

```bash
cd ~/Desktop/Code/LLVM-Studying/Kaleidoscope
llvm-config --version --host-target
clang++ --version
opt --version

tag="llvmorg-$(llvm-config --version)"
if [ ! -d llvm-project/.git ]; then
  git clone --depth 1 --filter=blob:none --sparse --branch "$tag" \
    https://github.com/llvm/llvm-project.git llvm-project
fi
git -C llvm-project sparse-checkout set llvm/examples/Kaleidoscope
mkdir -p work
cp -R --update=none llvm-project/llvm/examples/Kaleidoscope/. work/

build() {
  clang++ $(llvm-config --cxxflags) -O0 -g -rdynamic \
    "work/Chapter$1/toy.cpp" \
    $(llvm-config --ldflags --libs all --system-libs) -o "toy$1"
}
build 2
```

`work/ChapterN/toy.cpp` 是各章独立的完整快照。第 1 章的词法器在 `Chapter2` 中有可运行的驱动，第 10 章是开放练习。在工作副本做题，可以随时与 `llvm-project` 中的同章原版比较。每改一章就重新 `build 章号`。这里的 `-O0` 控制 C++ 编译器怎样构建 `toy`，Kaleidoscope 输出的 IR 由它自己注册的 Pass 决定。Linux 上的 `-rdynamic` 让 JIT 能找到示例程序导出的 `printd` 等函数。[官方构建说明与 JIT 示例](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html)

各章共用的输入文件命名为 `weigh-demo.ks`，函数名统一为 `weigh`，方便第 8 章的 C 代码链接。你自己的 `weigh.ks` 可以继续用来实验 `weight`、`net_sum` 等名字。你在第 2 章添加的下划线规则随 `toy2` 生效，后续章节直接用 `weigh-demo.ks` 就能接着做。

```bash
cat > weigh-demo.ks <<'KS'
def weigh(x y)
  x + y * 2;
KS
./toy2 < weigh-demo.ks
```

看到 `Parsed a function definition.` 就可以开始。Kaleidoscope 的数值都是 `double`。函数定义中的形参用空格分隔，调用中的实参用逗号分隔。交互时可以用分号分隔顶层输入。词法器返回字符 `';'`，第 2 章的驱动会跳过它。在终端新行按 Ctrl-D 送入 EOF。后文标为 `text` 的语言片段可直接输入相应章节的 `./toyN`。[官方第 1 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html) · [官方第 2 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html)

## 第 1 章 Kaleidoscope 语言与词法器

### 1.1 读懂一小段 Kaleidoscope

Kaleidoscope 是一门过程式小语言。数值统一用 64 位浮点数 `double`，函数定义里的参数和返回值都省略类型。官方先展示递归函数 `fib`。当 `x < 3` 时它返回 `1`，其余情况把两次递归调用相加。先读原文的函数体，手算 `fib(4)`，然后指出 `def fib(x)` 和 `fib(40)` 各自做什么。这个例子预览了第 5 章才实现的 `if/then/else`。[官方 §1.1 The Kaleidoscope Language](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html#the-kaleidoscope-language)

原文接着声明了 `sin`、`cos` 和 `atan2`。`extern` 把函数名和形参告诉编译器，函数实现可以来自宿主的数学库。提前声明也能让两个函数相互调用。对照 `extern atan2(arg1 arg2);` 和 `atan2(sin(.4), cos(42))`，在纸上圈出形参和实参，留意逗号出现在哪里。第 4 章用 JIT 执行调用，第 6 章再用这门小语言绘制 Mandelbrot 集。[官方 §1.1 的外部函数示例](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html#the-kaleidoscope-language)

### 1.2 从字符读出一个 token

词法器每调用一次 `gettok()`，从标准输入认出一个词法单元（token），返回一个 `int`。例如 `sin(.4)` 的第一次调用认出名字 `sin`，第二次才交出左括号。打开 `work/Chapter2/toy.cpp`，从 `enum Token` 看到 `gettok()` 结束。**先预测** `extern sin(arg);` 的 token 序列，再用下表核对代码。[官方 §1.2 The Lexer](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl01.html#the-lexer) · [23.1.4 官方词法器源码](https://github.com/llvm/llvm-project/blob/llvmorg-23.1.4/llvm/examples/Kaleidoscope/Chapter2/toy.cpp#L14-L80)

| 读到了什么 | `gettok()` 的返回值 | 解析器能从哪里取到内容 |
| --- | --- | --- |
| 输入结束 | `tok_eof`（−1） | 返回值本身表示结束 |
| 完整单词 `def`、`extern` | `tok_def`（−2）、`tok_extern`（−3） | 返回值本身标明哪个关键字 |
| 名字，如 `sin`、`x2` | `tok_identifier`（−4） | `IdentifierStr` 保存这一次读出的完整名字 |
| 数字，如 `.4` | `tok_number`（−5） | `NumVal` 保存转换后的 `double` |
| `(`、`+`、`;` 等单字符 | 字符自身的编码，例如 `'('` 为 40 | 返回值就是这个字符 |

沿着官方代码的顺序，每次只追一个分支。

1. **空白和预读。** `LastChar` 是一个初值为空格的静态 `int`，可以保存 `getchar()` 返回的字符编码或 `EOF`，两次调用之间也留着它的值。`isspace` 循环跳过空白。跟着 `sin(` 走一遍，记下返回 `tok_identifier` 的瞬间 `LastChar` 里还存着什么。
2. **名字和关键字。** 原版用 `isalpha` 检查首字符，用 `isalnum` 读取后续字符，即 `[a-zA-Z][a-zA-Z0-9]*`。整词读完才与 `def`、`extern` 比较。预测 `def` 和 `defx` 会分别返回哪种 token。
3. **数字。** 数字或 `.` 可以进入这个分支。循环把数字和点收进 `NumStr`，再由 `strtod` 转成 `NumVal`。试试官方指出的边界情况 `1.23.45.67`。循环会读走几个字符？`strtod` 又能转换其中多少？可以先跟踪变量，再考虑怎样检查转换停止的位置。
4. **注释和文件结束。** `#` 开始行注释。读到换行便继续寻找下一个 token，读到文件尾便返回 `tok_eof`。分别试一次有换行、一次没有结尾换行的注释。整个注释会被跳过。
5. **其余单字符。** 例如当前字符是 `(`，词法器先把它记在 `ThisChar`，预读下一个字符到 `LastChar`，再返回 `(`。把这一步接回第 1 步，就能解释紧挨着名字的括号为什么仍能被解析器读到。

**动手观察原版规则。** 手册借用第 2 章的 `toy2` 给词法器接上解析器。先预测下面两行各会认出什么，再运行。`Parsed an extern` 和 `Parsed a top-level expr` 是解析器的消息。要看 `.4` 对应的数值或观察每一次 `gettok()`，可展开下面的小实验。[官方第 2 章 · 驱动](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html#the-driver)

```bash
printf '%s\n' 'extern sin(arg); # declare sin' 'sin(.4);' | ./toy2
```

<details>
<summary>手册实验 · 自己打印 token，验证多小数点和 EOF</summary>

执行 `cp --update=none work/Chapter2/toy.cpp lexer-view.cpp`，在副本里把原有的 `main()` 换成你写的小循环，每轮只调用一次 `gettok()`。读到标识符时打印 `IdentifierStr`，读到数字时打印 `NumVal`，读到文件尾就结束。需要提示时可以参照下面的函数。

```cpp
int main() {
  for (int token = gettok(); token != tok_eof; token = gettok()) {
    if (token == tok_identifier)
      std::printf("id %s\n", IdentifierStr.c_str());
    else if (token == tok_number)
      std::printf("number %g\n", NumVal);
    else if (token < 0)
      std::printf("keyword %d\n", token);
    else
      std::printf("char %c\n", token);
  }
  std::puts("EOF");
}
```

```bash
clang++ -std=c++17 -g lexer-view.cpp -o lexer-view
printf '%s\n' 'extern sin(arg); # trailing comment' 'sin(.4);' | ./lexer-view
printf '%s' 'def defx 1.23.45.67 # comment to EOF' | ./lexer-view
```

第二条输入刻意省略末尾的换行。数一数输出里有几个 `number`，用 `NumStr` 的读取条件与 `strtod` 的转换规则解释你看到的值。

</details>

### 手册扩展 · 让名字包含下划线

LLVM 在 §1.2 邀请读者改进数字的错误检查。下面的 `net_sum` 和 `_x2` 是本手册另设的标识符练习。你可以给已经改过的工作副本和官方原版喂同一个输入，观察两套规则的差异。

```bash
# 使用准备步骤下载的发布版源码生成单独的原版程序
clang++ -std=c++17 -g llvm-project/llvm/examples/Kaleidoscope/Chapter2/toy.cpp -o toy2-original
printf '%s\n' 'def net_sum(x y) x + y * 2;' | ./toy2-original
```

先解释第一条诊断 `Expected '(' in prototype`。词法器把什么字符串当成了函数名？解析器期待左括号时实际拿到了哪个字符？然后看工作副本的两个判断，分别让 `_` 可以出现在名字中间和开头。每改一处就编译并重跑，已完成两处修改的读者可直接对照输出。

```bash
clang++ -std=c++17 -g work/Chapter2/toy.cpp -o toy2
printf '%s\n' 'def net_sum(x_2) x_2;' | ./toy2
printf '%s\n' 'def net_sum(_x2) _x2; # lexer test' | ./toy2
```

**验收。** 后两次各报告一次成功的函数定义。能从 `LastChar`、`IdentifierStr` 和 `NumVal` 说明 `x2` 与 `2` 各自怎样被读取，就可以转到第 2 章，看解析器怎样把 token 组装成树。

## 第 2 章 让解析器决定先算哪一项

**官方示例。** 在 `./toy2` 输入 `def foo(x y) x+foo(y, 4.0);`。画出函数原型、变量、数字、加法和调用这几个节点。从 `CurTok` 和 `getNextToken()` 开始，观察每个解析函数怎样消费自己负责的 token，并把下一个 token 留给调用方。最后看 `MainLoop` 如何分派 `def`、`extern` 和顶层表达式，以及解析失败后怎样前进一个 token 再试。[官方 §2.2–2.7](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html#the-abstract-syntax-tree-ast)

找到 `ParsePrimary`、`ParseIdentifierExpr` 和 `ParseBinOpRHS`。递归下降负责括号、名字、调用等结构。处理二元运算时，解析器给递归调用一个最低优先级，决定右侧还能吃进哪些运算符。函数原型保存名字和形参，`FunctionAST` 把原型和函数体连起来。括号和优先级已经体现在树的形状里。[官方第 2 章 · Parser 与 AST](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html)

**手册扩展。** 在 `Chapter2` 的优先级表中加入 `/`，使它与 `*` 同级。先画出 `8 + 6 / 2 - 1` 的 AST。在 `ParseBinOpRHS` 中找到 `LHS = std::make_unique<BinaryExprAST>(...)` 这条分成两行的赋值语句。把下面的打印放在 `LHS =` 前面，观察每棵子树的合成顺序。

```cpp
fprintf(stderr, "reduce %c\n", BinOp);
```

```bash
build 2
printf '%s\n' '8 + 6 / 2 - 1;' | ./toy2
printf '%s\n' '(8 + 6) / 2 - 1;' | ./toy2
```

**验收。** 两次都有三次合并，前两次的顺序发生变化。再手推 `8 - 3 - 2`，解释源码里比较下一运算符优先级时，为什么相等的情形会先合并左边。此章驱动只报告解析成功，数值留到 JIT 阶段核对。

## 第 3 章 把 AST 降为 LLVM IR

**官方示例。** 运行 `build 3` 后，将 `extern cos(x);` 和 `cos(1.234);` 依次送给同一个 `./toy3`。找出常量、`declare` 和 `call`，再看顶层调用被包进了哪个匿名函数。读 `FunctionAST::codegen` 时追一次失败路径，看看函数体生成失败时怎样清理已创建的函数。[官方 §3.2–3.5](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl03.html#code-generation-setup)

打开 `Chapter3`，从 `FunctionAST::codegen` 跟进 `BinaryExprAST::codegen`。先在纸上给 `weigh` 的两个参数、乘法结果和最终结果各起一个 SSA 名字。沿下面四个对象检查你的翻译。[官方第 3 章 · 生成 LLVM IR](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl03.html)

| 对象 | 在 `weigh` 里找什么 |
| --- | --- |
| `LLVMContext`、`Module` | 类型等 IR 对象使用哪个上下文，函数定义归哪个模块管理 |
| `NamedValues` | 源码中的 `y` 怎样找到 LLVM 函数参数 `%y` |
| `IRBuilder` | 插入点如何放到 `entry`，乘法得到的 `Value*` 如何成为加法的操作数 |
| `verifyFunction` | 函数体补上 `ret` 后，在哪里检查 IR 的类型、控制流和 SSA 约束 |

```bash
build 3
./toy3 < weigh-demo.ks 2>&1 | sed -n '/^source_filename =/,$p' > weigh.ll
opt -passes=verify -disable-output weigh.ll
cat weigh.ll
```

第 3 章会把交互提示、每次输入的 IR 和 EOF 时的完整模块都写到标准错误。上面的命令从完整模块的 `source_filename` 开始截取。找出 `fmul → fadd → ret` 的定义与使用关系。另开 `./toy3`，输入 `def grouped(x y) (x + y) * 2;`，检查哪条指令使用了另一条指令的结果。

**手册扩展。** 让 `Chapter3` 接受 `def quarter(x) x / 4;`。把第 2 章的优先级改动带到这个快照，再给二元表达式补上浮点除法。用变量作被除数，就能在 IR 里看到这条指令。

```bash
build 3
printf '%s\n' 'def quarter(x) x / 4;' | ./toy3 2>&1 \
  | sed -n '/^source_filename =/,$p' > quarter.ll
opt -passes=verify -disable-output quarter.ll
cat quarter.ll
```

**验收。** 在 `@quarter` 的函数体里找到以 `%x` 和 `4.0` 为操作数的 `fdiv double`。再定义 `weigh`，故意用 `weigh(3)` 调用它，找到诊断实参数量的代码。顺着 `PrototypeAST::codegen` 看一次 `extern`，解释它为什么只生成 `declare`。

## 第 4 章 让 JIT 算出结果再单独运行 Pass

**官方示例。** 先看 `test(x)` 中的 `1+2+x`，再看乘法两侧重复使用 `x` 和 `1+2` 的变体。在哪一步能直接得到常量 `3`？哪一步能消去多余指令？最后跟随 `testfunc(4, 10)` 和外部数学函数的例子，看 JIT 如何找到刚定义的函数和宿主提供的符号。[官方 §4.2–4.4](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html#trivial-constant-folding)

**先预测。** `def reuse(x) (x + 2) * (x + 2);` 在第 3 章会产生几条浮点加法？第 4 章结束时呢？把函数改成 `def fold(x) (2 + 3) * x;`，预测第 3 章还能否看到加法。两个例子能帮你分清 IRBuilder 的常量折叠和函数级优化。[官方第 4 章 · 优化与 JIT](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html)

```bash
build 4
printf '%s\n' 'def reuse(x) (x + 2) * (x + 2);' > reuse.ks
./toy3 < reuse.ks 2>&1 | sed -n '/^source_filename =/,$p' > reuse.ll
opt -S -passes='instcombine,reassociate,gvn,simplifycfg' reuse.ll -o reuse.opt.ll
rg -n 'fadd|fmul' reuse.ll reuse.opt.ll
{ cat reuse.ks; printf '%s\n' 'reuse(3);' 'reuse(4);'; } | ./toy4
```

**自己缩小原因。** 再从原始 `reuse.ll` 出发，只跑 `opt -S -passes=gvn reuse.ll -o reuse.gvn.ll`。然后把四个 Pass 中的 `gvn` 去掉，再从原始文件运行一次。对照这两次输出里乘法的两个操作数，判断哪个步骤消除了重复加法。

回到 `InitializeModuleAndManagers`，把命令里的四个名字与 `FunctionPassManager` 的四次 `addPass` 一一对应。在 `FunctionAST::codegen` 里找出这组 Pass 实际运行的位置。再输入一遍 `fold`，检查自己对常量折叠发生时机的预测。

**追一次 JIT 调用。** 从 `ParseTopLevelExpr` 跟到 `HandleTopLevelExpression`，找出 `__anon_expr`、`addModule`、`lookup` 和 `ResourceTracker`。谁把顶层输入包成无参函数？谁接手模块与上下文？在哪里调用函数地址，在哪里释放这次执行的资源？再看 `HandleDefinition` 和 `FunctionProtos`，解释第二次输入为何仍能调用 `reuse`。比较同名函数的不同实现时，分别启动两次 `./toy4`。[官方第 4 章 · JIT 的模块与符号](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl04.html#adding-a-jit-compiler)

## 第 5 章 从一条分支找到 PHI 的前驱

**官方示例。** 第 1 章预览的 `fib` 在这里用上了 `if/then/else`，循环示例 `printstar` 则用 `for/in` 调用 `putchard`。任选一个新关键字，顺着“词法器认出关键字 → 解析器创建 AST 节点 → `codegen` 生成基本块和分支”走一遍，再看汇合处的值从哪条边来。[官方 §5.2](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html#if-then-else) · [官方 §5.3](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html#for-loop-expression)

**先画图。** 给下面两个函数各画一张基本块图。用箭头标出每个分支从哪个块进入汇合块，写下每条边带来的值。`if` 是表达式，只执行选中的分支。分支指令需要 `i1` 条件，表达式的结果仍为 `double`。如果想追清类型，可以先在第 3 章输入 `def less(a b) a < b;`，看 `fcmp` 和 `uitofp` 如何把比较结果变成语言可返回的数。[官方第 5 章 · 控制流](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl05.html) · [LLVM 语言参考中的 PHI](https://llvm.org/docs/LangRef.html#phi-instruction)

```bash
cat > branch.ks <<'KS'
def maybeinc(c x) if c then x + 1 else x;
def nested(a b) if a then (if b then 10 else 20) else 30;
KS
```

**亲手生成一遍。** 在工作副本里保留 `IfExprAST::codegen` 的签名，试着重写函数体。先把条件转成 `i1`，创建分支目标，在各分支末尾跳往汇合块，最后在汇合块建立 PHI。分支体可以嵌套另一个 `if`，因此要特别留意递归生成分支体后 builder 停在哪一块。

**把观察点放在 Pass 前面。** 在 `Chapter5` 的 `FunctionAST::codegen` 内，紧跟 `verifyFunction(*TheFunction);`、在 `TheFPM->run` 之前加一行。第 7 章也会在同一位置用到它。

```cpp
TheFunction->print(outs());
```

```bash
build 5
./toy5 < branch.ks > branch.before.ll 2> branch.after.log
opt -passes=verify -disable-output branch.before.ll
rg -n 'br |phi |select ' branch.before.ll branch.after.log
{ cat branch.ks; printf '%s\n' 'maybeinc(0,4);' 'maybeinc(2,4);' 'nested(1,0);'; } \
  | ./toy5 > /dev/null
```

标准输出现在保存优化前的函数，标准错误保留驱动本来就会打印的优化结果。这份 `branch.ks` 只含函数定义，可以把打印出的函数直接交给 `opt`。**验收**时圈出外层 PHI 中代表“内层算完了”的那个块，再检查优化后是否还能看到同样的 CFG。

**再试循环。** 在第 5 章的 REPL 输入下列三行。分别写下你预测的打印序列和整个 `for` 表达式的返回值。去 `ForExprAST::codegen` 里确认循环体、步长、继续条件和回边的位置。默认步长为 `1.0`。

```text
extern printd(x);
for i = 1, i < 3 in printd(i);
for i = 4, i < 3 in printd(i);
```

## 第 6 章 用 Kaleidoscope 定义运算符

**官方示例。** 先看二元运算符怎样登记优先级，再追踪一元 `!` 如何从 AST 降为函数调用。原文最后组合这些运算符绘制 Mandelbrot 集。找出其中的 `binary :` 怎样把两个有副作用的表达式接在一起。下面的 `@` 与 `~` 是手册用来单独观察优先级和一元解析的两个小练习。[官方 §6.2 运算符设计](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl06.html#user-defined-operators-the-idea) · [官方 §6.5 的 Mandelbrot 示例](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl06.html#kicking-the-tires)

运行 `build 6` 和 `./toy6`。今天的题是给两个数定义 `a @ b = 10*a + b`。先让 `@` 的优先级为 30，预测 `2 + 3 @ 4`，再写定义并运行。新开一次 `./toy6`，只把优先级改成 10，再运行相同的表达式。`+` 的优先级为 20。[官方第 6 章 · 自定义一元和二元运算符](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl06.html)

**沿源码找证据。** 在 `ParsePrototype` 看二元运算符需要几个形参，在 `FunctionAST::codegen` 看优先级何时写回表中，再输入 `def use(a b) a @ b;`。找出 `use` 的 IR 实际调用了哪个函数。接着试写一元 `~x`，让它算出 `0 - x`。用 `~(2 @ 5)` 检查一元和二元语法能否配合。

**自测。** 如果照这个办法定义逻辑“或”，右操作数里有 `printd`，左边已经为真时还会打印吗？先预测，再查看 `BinaryExprAST::codegen` 对两个操作数和 `CreateCall` 的处理次序。

## 第 7 章 用可变变量亲手做一次 mem2reg

**官方示例。** 从原文的内存版 IR 开始，看前端怎样为可变的函数形参、循环变量和 `var` 局部变量分配存储，再用赋值表达式写入。对照递归 `fib` 与迭代 `fibi`，圈出后者每一轮访问的局部变量。手册接下来用 `sumto` 做一个更短的提升实验。[官方 §7.2–7.7](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl07.html#why-is-this-a-hard-problem)

读 `Chapter7` 的 `NamedValues`，对照第 3 章。第 3 章把名字映射到当前的 SSA 值。现在同一个名字可以被反复赋值，前端把它映射到入口块的 `alloca`，读取生成 `load`，赋值生成 `store` 并返回所赋的值。指令结果仍然满足 SSA，同一个内存位置可以多次写入。对本例这种地址只供普通读写的局部 `double`，`PromotePass`（命令名 `mem2reg`）可以消去栈槽并构造所需的 PHI。[官方第 7 章 · 可变变量](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl07.html) · [LLVM 的 mem2reg 说明](https://llvm.org/docs/Passes.html#mem2reg-promote-memory-to-register)

**先做一个作用域预测。** `def shadow(x) (var x = x + 1 in x * 2) + x;`，调用 `shadow(3)` 会得到多少？标出初始化式中的 `x` 和最后一个 `x` 分别引用哪次绑定。到 `VarExprAST::codegen` 核对何时生成初始化式、何时保存和恢复旧绑定。省略初始化式时，教程给新变量的初值为 `0.0`。

**动手做求和。** 自己先写 `sumto(n)`，约定输入为正整数，结果为从 1 到 `n` 的和。用 `var` 保存累计值，用 `for` 更新它，最后读回累计值。第 6 章的办法可以定义顺序运算符 `:`，优先级为 1，两个操作数依次求值，函数体返回右操作数。下面是可直接用于 IR 对照的输入，自己写完再展开。

<details>
<summary>展开求和实验输入</summary>

```bash
cat > sum.ks <<'KS'
def binary : 1 (left right) right;
def sumto(n)
  var total = 0 in
    (for i = 1, i < n in total = total + i) : total;
KS
```

</details>

**只跑一次提升。** 在 `Chapter7` 的 `verifyFunction` 后、`TheFPM->run` 前也加上 `TheFunction->print(outs());`。把两个函数的定义一起传入，`sumto` 调用的 `binary:` 也就包含在 IR 文件中。

```bash
build 7
./toy7 < sum.ks > sum.before.ll 2> sum.log
opt -passes=verify -disable-output sum.before.ll
opt -S -passes=mem2reg sum.before.ll -o sum.ssa.ll
opt -passes=verify -disable-output sum.ssa.ll
rg -n 'alloca|load |store |phi ' sum.before.ll sum.ssa.ll
{ cat sum.ks; printf '%s\n' 'sumto(1);' 'sumto(4);'; } | ./toy7 > /dev/null
```

**验收。** 在 `sum.before.ll` 给 `total` 和 `i` 各圈出一次读、一次写。在 `sum.ssa.ll` 找到对应 PHI，分别写出首次进入循环和走回边时取的值。对照第 5 章，指出哪个 PHI 是前端为了表达分支结果而创建的，哪些 PHI 是 Pass 为循环中的变量创建的。最后预测当前实现的 `sumto(0)`，再自行加一个条件，使它返回 0。

## 第 8 章 生成目标文件与交叉编译

**本章目标**　在 x86-64 Linux 上运行自己写的编译器，把同一个 `weigh(x y)` 编译成 x86-64 和 RISC-V 64 位目标文件。用 C 验证本机结果，再从 RISC-V 机器指令里找出参数和返回值。

[官方第 8 章](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html) 以宿主为目标。本章把交叉编译加入主线，直接使用自己手写的 [main.cpp](../main.cpp) 和第 7 章程序。先用 `llc` 做对照，再给编译器加入目标选择和文件输出。

**从这里开始**　手写从 8.1 开始。想先观察两种架构的差异，可以直接运行 8.2、8.3 和章末的 MIR 实验。所有命令都从仓库根目录执行。重开 Bash 后先重跑 8.2 的准备命令，重新生成所需的实验文件。

### 8.1 从 JIT 切换到 AOT

先用 [sum.ks](../llvm%20ir%20tests/sum.ks) 追一次模块的所有权。第 7 章的 `HandleDefinition()` 把模块交给 JIT，随后创建空模块。对照[官方 §8.7 的顶层驱动](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#full-code-listing)，调整它和 `HandleTopLevelExpression()`，保留已生成的 IR，停止即时求值。

**第一步验收**　下面的命令只看 EOF 时 `TheModule->print` 打印的完整模块。先跑第 7 章，再把程序路径换成自己编译的第 8 章版本。改完后应能同时找到 `binary:` 和 `sumto` 两个函数定义。暂时保留为模块提供数据布局的 JIT 初始化，到 8.4 再替换。

```bash
./kaleidoscope-ch/kaleidoscope-ch7 < "llvm ir tests/sum.ks" 2>&1 | sed -n '/^source_filename/,$p'
```

### 8.2 选择目标并注册后端

宿主是运行编译器的机器，目标是运行所生成代码的机器。把本机的 `x86_64-pc-linux-gnu` 和 `riscv64-unknown-linux-gnu` 拆开，找出架构、厂商、系统和环境各占哪一段。

按[官方 §8.2](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#choosing-a-target) 用 `sys::getDefaultTargetTriple()` 获取默认目标。找出 `InitializeNativeTarget` 的调用，改为注册编入 LLVM 的目标，再用 `TargetRegistry::lookupTarget` 分别查找两个目标。查找失败时要能看到诊断。

```bash
llvm-config --host-target --targets-built
host=$(llvm-config --host-target)
rv=riscv64-unknown-linux-gnu
lab=$(mktemp -d)
printf '%s\n' 'def weigh(x y)' '  x + y * 2;' > "$lab/weigh-demo.ks"
```

### 8.3 用同一份 IR 理解 TargetMachine

[官方 §8.3](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#target-machine) 用 `generic` CPU 和空的额外特性串调用 `createTargetMachine`。这里再为 RISC-V 选择 `+f,+d` 浮点扩展和 `lp64d` 调用约定。前者决定可使用哪些浮点指令，后者影响 `double` 参数和返回值通过哪些寄存器传递。

**现在就能做**　第 7 章程序把优化前的函数 IR 写到标准输出。只输入一个 `weigh`，单跑 `mem2reg`，把同一份不带宿主布局的 IR 分别交给两个后端。

```bash
./kaleidoscope-ch/kaleidoscope-ch7 < "$lab/weigh-demo.ks" 2>"$lab/ch7.log" |
  opt -S -passes=mem2reg -o "$lab/weigh.ll"
opt -passes=verify -disable-output "$lab/weigh.ll"
cat "$lab/weigh.ll"

llc -O2 -mtriple="$host" -filetype=obj "$lab/weigh.ll" -o "$lab/ref-x86.o"
llc -O2 -mtriple="$rv" -mattr=+f,+d -target-abi=lp64d \
  -filetype=obj "$lab/weigh.ll" -o "$lab/ref-rv64.o"
for obj in "$lab/ref-x86.o" "$lab/ref-rv64.o"; do
  llvm-readobj -h "$obj" | rg 'Machine:|EF_RISCV_FLOAT_ABI'
  llvm-nm --defined-only "$obj"
  llvm-objdump -d "$obj"
done
```

**控制变量**　保持 `+f,+d`，只把 `lp64d` 改成 `lp64`，另存一份对象，观察入口处的 `a0`、`a1` 和浮点寄存器之间多了哪些移动。再保持 `lp64`，去掉 `-mattr=+f,+d`，用 `llvm-nm -u` 查看是否需要外部浮点辅助函数。

### 8.4 给模块设置目标和数据布局

对照[官方 §8.4](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#configuring-the-module)，把所选目标的 triple 和 `DataLayout` 一起写入模块，替换 `TheJIT->getDataLayout()`。本项目在生成每个函数时就运行优化 Pass，因此把目标配置放在创建模块之后、进入 `MainLoop()` 之前。切换目标后打印模块头，核对 `target triple` 和 `target datalayout`。

### 8.5 写出目标文件

按[官方 §8.5](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#emit-object-code) 分清两步。`addPassesToEmitFile` 配置代码生成管线，`run` 在 EOF 后对完整模块执行这条管线。先手写默认的宿主路径，再用以下命令构建并验证。产物放在 8.2 创建的临时目录。

```bash
clang++ $(llvm-config --cxxflags) -O0 -g main.cpp \
  $(llvm-config --ldflags --libs all --system-libs) -o "$lab/kaleidoscope-ch8"
(cd "$lab" && ./kaleidoscope-ch8 < weigh-demo.ks)
llvm-nm --defined-only "$lab/output.o"
```

### 8.6 用 C 验证本机结果

[官方 §8.6](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl08.html#putting-it-all-together) 用 C++ 调用 `average(3, 4)` 得到 3.5。这里用 C 调用 `weigh`，先把下面的声明与 `weigh.ll` 里的参数和返回类型逐项对照。若先验证 8.3 的参考文件，把链接命令中的 `output.o` 换成 `ref-x86.o`。

```bash
cat > "$lab/call.c" <<'C'
#include <stdio.h>

extern double weigh(double, double);

int main(void) {
    printf("%.0f\n", weigh(3.0, 4.0));
    return 0;
}
C
clang "$lab/call.c" "$lab/output.o" -o "$lab/call"
"$lab/call"
```

### 交叉编译验收 · 让自己的编译器选择目标

**手写扩展**　增加 `--target=<triple>`。省略时使用宿主，选择 RISC-V 时使用 8.3 的 `+f,+d` 和 `lp64d`。完成后用 8.5 的编译命令重新构建。两个目标各用一个目录，保留各自的 `output.o`。

```bash
for triple in "$host" "$rv"; do
  mkdir -p "$lab/$triple"
  (
    cd "$lab/$triple" || exit 1
    ../kaleidoscope-ch8 --target="$triple" < ../weigh-demo.ks || exit 1
    llvm-readobj -h output.o | rg 'Machine:|EF_RISCV_FLOAT_ABI'
    llvm-nm --defined-only output.o
    llvm-objdump -d output.o
  )
done
```

对照 8.3 的两份参考文件，检查架构、`weigh` 定义和传参方式。再故意给一个未知架构，确认编译器报错退出。能在 x86-64 上生成并核对 RISC-V 目标文件，就完成了交叉编译实验。用匹配的工具链链接并在 RISC-V 硬件或模拟器上运行留作选做。

### 后端对照 · 乘法在哪一步变成了加法

固定 8.3 的输入，在指令选择后导出机器 IR（MIR）。先比较 `-O2` 下 `body` 中的指令和两份参考目标文件的反汇编。再看 `-O0` 的 MIR，分别记录两个后端的变化。

```bash
for level in O2 O0; do
  llc "-$level" -mtriple="$host" -stop-after=finalize-isel -verify-machineinstrs \
    "$lab/weigh.ll" -o "$lab/x86-$level.mir"
  llc "-$level" -mtriple="$rv" -mattr=+f,+d -target-abi=lp64d \
    -stop-after=finalize-isel -verify-machineinstrs "$lab/weigh.ll" -o "$lab/rv64-$level.mir"
  rg 'body:|liveins:|MULSD|ADDSD|FMUL_D|FADD_D|RET' "$lab/"*-"$level".mir
done
```

## 第 9 章 把机器地址找回源代码行

沿用第 8 章的本机输入和 C 调用方。若文件还在临时目录，可在仓库根目录执行 `cp --update=none "$lab/weigh-demo.ks" "$lab/call.c" .`。也可以用 8.2 和 8.6 中的内容重新准备这两个文件。

**官方示例。** 用 `fib.ks` 里的斐波那契函数观察调试信息。先看驱动怎样切换为提前编译（AOT）模式、记录 token 位置并把位置带入 AST，再依次找编译单元、函数、指令位置和参数变量的元数据。下面换用两行的 `weigh`，可以准确预测断点会落在哪一行。[官方 §9.3–9.8](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl09.html#ahead-of-time-compilation-mode)

在 `weigh` 计算乘加的那一行设断点，并查出两个参数的名字。要让调试器做到这一点，词法器先记录行列，AST 保存位置，`DIBuilder` 描述编译单元、函数和参数，`DILocation` 给 IR 指令附上源码位置。最后调用 `finalize()` 补全元数据。第 9 章的驱动从标准输入读取、把带调试信息的 IR 写到标准错误，示例将源文件名固定为 `fib.ks`。[官方第 9 章 · 调试信息](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl09.html) · [LLVM 源码级调试文档](https://llvm.org/docs/SourceLevelDebugging.html)

```bash
build 9
mkdir -p debug-weigh
cp --update=none weigh-demo.ks debug-weigh/fib.ks
(
  cd debug-weigh || exit 1
  ../toy9 < fib.ks 2> weigh.dbg.ll
  opt -passes=verify -disable-output weigh.dbg.ll
  rg 'DICompileUnit|DISubprogram|DILocalVariable|DILocation' weigh.dbg.ll
  llc -O0 -filetype=obj weigh.dbg.ll -o weigh.dbg.o
  llvm-dwarfdump --verify weigh.dbg.o
  llvm-dwarfdump --debug-info --debug-line weigh.dbg.o
  clang -g ../call.c weigh.dbg.o -o call-dbg
  lldb ./call-dbg
)
```

```text
(lldb) breakpoint set -f fib.ks -l 2
(lldb) run
(lldb) frame variable x y
(lldb) continue
```

**验收。** 在 DWARF 中找到 `fib.ks`、`weigh` 和两个 `DW_TAG_formal_parameter`。设断点后，即使尚未启动进程，也可以用 `breakpoint list` 检查第 2 行是否对应 `weigh` 中的一个地址。退出 LLDB，在 `debug-weigh/fib.ks` 的第一行和函数体之间插入一个空行，重新从生成 IR 做到链接，把断点改为第 3 行。检查新行表与断点是否一起移动。

## 第 10 章 独立加一个全局变量

**官方走读。** §10.1 给出全局变量、类型、数组、运行时、内存管理和异常等扩展方向。§10.2 讨论目标独立性、语言的安全保证以及语言专用优化。试用自己的话解释，一次面向特定目标的 C 预处理可以怎样改变生成的 IR，前端又需要在哪里实现语言要求的运行时检查。§10.3 介绍了用 `getelementptr` 表达随数据布局变化的大小和偏移，以及借助续延传递风格和尾调用显式管理可回收的栈帧。[官方 §10.2](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl10.html#properties-of-the-llvm-ir) · [官方 §10.3](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl10.html#tips-and-tricks)

**手册结课题。** 从 §10.1 的建议中选全局变量。下面的 `global factor = 2;` 和验收程序是手册设计的练习，把实现限定在第 3 章的单个模块内。[官方 §10.1 的扩展建议](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl10.html#tutorial-conclusion)

**先写验收程序，再动编译器。** 支持一个数值字面量作初值、在函数中读取，以及同名形参遮蔽全局变量。先复制自己的第 3 章目录，把验收输入保存为 `global.ks`。

```bash
cp -R work/Chapter3 work/ChapterGlobal
```

```text
global factor = 2;
def scale(x) x * factor;
def local(factor) factor;
```

1. 写下新关键字、顶层语法，以及查找局部名字和全局名字的顺序。想一想，在 `def local(factor)` 里两个同名对象怎样区分。
2. 用 `build Global` 生成 `./toyGlobal`。用第 3 章截取完整模块的方法保存 IR，检查模块里是否只有一个 `@factor`，`scale` 是否读它，`local` 是否直接返回自己的参数。
3. 写一个 `global-call.c` 声明并调用这两个函数。让 `main` 在 `scale(3) == 6` 且 `local(9) == 9` 时返回 0。用下面的命令验证自己生成的模块。最后用另一份输入去掉全局定义，确认 `scale` 中的未知名字能得到诊断。

```bash
./toyGlobal < global.ks 2>&1 | sed -n '/^source_filename =/,$p' > global.ll
opt -passes=verify -disable-output global.ll
llc -filetype=obj -relocation-model=pic global.ll -o global.o
clang global-call.c global.o -o check-global
./check-global && echo '全局读取和形参遮蔽通过'
```

## 分级提示和核对结果

<details>
<summary>第 1～3 章 · token、优先级与第一条浮点指令</summary>

- 官方 §1.1 的 `fib(4)` 等于 `3`。§1.2 中，扫描 `sin(` 时读到的左括号留在 `LastChar`。`defx` 是单个标识符。原版读取 `1.23.45.67` 时会吃完整串，`strtod` 只转换前缀，于是只交出一个值为 `1.23` 的数字 token。
- 手册的下划线扩展有两个判断点。进入标识符分支时检查首字符，继续读取时检查后续字符。原版把 `net_sum` 拆成标识符 `net`、字符 `_`、标识符 `sum`，解析器读完 `net` 后期待 `(`。扩展版将 `net_sum` 和 `_x2` 分别认成一个标识符。
- 第 2 章的两次归约顺序分别是 `/ + -` 和 `+ / -`。`8 - 3 - 2` 的根是最后一个减号，左子树为 `8 - 3`。在 `ParseBinOpRHS` 里找 `TokPrec < NextPrec`。
- 第 3 章在创建乘法的位置旁查 `IRBuilder::CreateFDiv`。只改解析器会让树里出现除法，下一步仍需要 IR 生成规则。`weigh(3, 4)` 的值是 11，改成 `(x + y) * 2` 后是 14。

</details>

<details>
<summary>第 4～5 章 · Pass、嵌套分支与循环边界</summary>

- `reuse` 的 `fadd` 从两条变一条，本例单跑 GVN 就能做到，四个 Pass 中移除 GVN 则保留两条。合并后乘法两次使用同一个 SSA 值。两次 JIT 调用返回 25、36。`fold` 在第 3 章生成 IR 时，IRBuilder 就能把两个常量折成 5。
- `maybeinc` 在优化前从 `then` 带入 `x + 1`，从 `else` 带入 `x`。在本机，第 4 章那组 Pass 把这段纯计算化成了 `select`。嵌套例子的外层真边来自**内层汇合块**。生成每个分支体后调用 `Builder->GetInsertBlock()`，可取得当时实际结束的块。三次调用的结果依次为 4、5、20。
- 教程的 `for` 先进入循环体，在尾部用本轮的 `i` 求继续条件。第一组打印 1、2、3，第二组即使从 4 开始也打印一次 4。两次循环表达式都返回 0。循环头的 PHI 从入口边取初值，从回边取递增值。

可以按这张图检查 `nested` 的两次汇合。

```mermaid
flowchart TD
    A["entry 比较 a"] -->|真| B["比较 b"]
    A -->|假| C["外层 else 取 30"]
    B -->|真| D["内层 then 取 10"]
    B -->|假| E["内层 else 取 20"]
    D --> F["内层汇合块"]
    E --> F
    F --> G["外层汇合块"]
    C --> G
```

</details>

<details>
<summary>第 6～7 章 · 运算符、作用域与循环 PHI</summary>

- 可写 `def binary @ 30 (a b) a * 10 + b;`。优先级 30 时得到 36，改成 10 得到 54。IR 中的被调函数名为 `@"binary@"`。用 `def unary ~ (x) 0 - x;` 时，`~(2 @ 5)` 为 −25。普通运算符函数的两个实参都会先求值，要实现短路语义需要让控制流决定是否计算右操作数。
- `shadow(3)` 为 11。初始化式取外层的 3，内层绑定为 4，退出内层后最后一次读取又得到 3。
- `sumto(1)`、`sumto(4)` 分别为 1、10。单跑 `mem2reg` 后，`total` 的 PHI 从入口取 0，从回边取本轮求出的和。`i` 的 PHI 从入口取 1，从回边取下一个 `i`。顺着 `PromotePass` 前后的文件看，两条 PHI 都是在提升内存变量时产生的。按原题的循环写法，`sumto(0)` 也会执行一次循环体，得到 1。

</details>

<details>
<summary>第 8～10 章 · 交叉编译、源码行与独立扩展</summary>

- 第 8 章两份对象都定义 `weigh`。本机对象标记为 `EM_X86_64`，C 调用方输出 11。RISC-V 对象标记为 `EM_RISCV` 和 `EF_RISCV_FLOAT_ABI_DOUBLE`，`lp64d` 下两个实参从 `fa0`、`fa1` 传入，结果由 `fa0` 返回。
- 本机 LLVM 23.1.4 的对照实验中，`weigh.ll` 保留 `fmul`，`-O2` 指令选择后的 MIR 已用两次加法完成计算。降到 `-O0` 后，x86-64 出现 `MULSDrr`，RISC-V 仍用两条 `FADD_D`。
- 保留浮点扩展并改用 `lp64` 时能看到整数与浮点寄存器之间的移动。去掉浮点扩展后可以看到未定义符号 `__adddf3`。
- 第 9 章的对象文件应能通过 `llvm-dwarfdump --verify`，调试器把第 2 行断点解析到 `weigh`。现场停下后，检查参数 `x = 3`、`y = 4`。
- 全局变量题先看顶层驱动。词法器认识 `global` 后，驱动还要把这个 token 分派给新的解析分支。如果卡在名字查找，模块拥有 `GlobalVariable`，局部查找失败后再查 `Module::getNamedGlobal`。取到全局对象时得到的是地址，要读出其中的 `double`。[LLVM 语言参考中的全局变量](https://llvm.org/docs/LangRef.html#global-variables)

</details>
