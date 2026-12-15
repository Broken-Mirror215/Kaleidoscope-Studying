; 用 LLVM 的 ORC JIT 执行当前前端生成的 IR。
; 在本目录运行 lli --jit-kind=orc ./reuse-jit-demo.ll
; 原始输入
; def reuse(x) (x + 2) * (x + 2);
; reuse(3);

define double @reuse(double %x) {
entry:
  %sum = fadd double %x, 2.000000e+00
  %product = fmul double %sum, %sum
  ret double %product
}

define double @__anon_expr() {
entry:
  %calltmp = call double @reuse(double 3.000000e+00)
  ret double %calltmp
}

; 用一个 main 打印匿名函数的入口地址，再调用它并打印返回的 double。
@address_format = private constant [26 x i8] c"__anon_expr address = %p\0A\00"
@value_format = private constant [17 x i8] c"Evaluated to %f\0A\00"
declare i32 @printf(ptr, ...)

define i32 @main() {
entry:
  call i32 (ptr, ...) @printf(ptr @address_format, ptr @__anon_expr)
  %result = call double @__anon_expr()
  call i32 (ptr, ...) @printf(ptr @value_format, double %result)
  ret i32 0
}
