define double @"binary:"(double %left, double %right) {
entry:
  %right2 = alloca double, align 8
  %left1 = alloca double, align 8
  store double %left, ptr %left1, align 8
  store double %right, ptr %right2, align 8
  %right3 = load double, ptr %right2, align 8
  ret double %right3
}
define double @sumto(double %n) {
entry:
  %i = alloca double, align 8
  %total = alloca double, align 8
  %n1 = alloca double, align 8
  store double %n, ptr %n1, align 8
  store double 0.000000e+00, ptr %total, align 8
  store double 1.000000e+00, ptr %i, align 8
  br label %loop

loop:                                             ; preds = %loop, %entry
  %total2 = load double, ptr %total, align 8
  %i3 = load double, ptr %i, align 8
  %sum = fadd double %total2, %i3
  store double %sum, ptr %total, align 8
  %i4 = load double, ptr %i, align 8
  %n5 = load double, ptr %n1, align 8
  %cmp = fcmp ult double %i4, %n5
  %asdouble = uitofp i1 %cmp to double
  %i6 = load double, ptr %i, align 8
  %nextvar = fadd double %i6, 1.000000e+00
  store double %nextvar, ptr %i, align 8
  %loopcond = fcmp one double %asdouble, 0.000000e+00
  br i1 %loopcond, label %loop, label %afterloop

afterloop:                                        ; preds = %loop
  %total7 = load double, ptr %total, align 8
  %binop = call double @"binary:"(double 0.000000e+00, double %total7)
  ret double %binop
}
