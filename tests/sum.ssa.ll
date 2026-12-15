; ModuleID = 'tests/sum.before.ll'
source_filename = "tests/sum.before.ll"

define double @"binary:"(double %left, double %right) {
entry:
  ret double %right
}

define double @sumto(double %n) {
entry:
  br label %loop

loop:                                             ; preds = %loop, %entry
  %total.0 = phi double [ 0.000000e+00, %entry ], [ %sum, %loop ]
  %i.0 = phi double [ 1.000000e+00, %entry ], [ %nextvar, %loop ]
  %sum = fadd double %total.0, %i.0
  %cmp = fcmp ult double %i.0, %n
  %asdouble = uitofp i1 %cmp to double
  %nextvar = fadd double %i.0, 1.000000e+00
  %loopcond = fcmp one double %asdouble, 0.000000e+00
  br i1 %loopcond, label %loop, label %afterloop

afterloop:                                        ; preds = %loop
  %binop = call double @"binary:"(double 0.000000e+00, double %sum)
  ret double %binop
}
