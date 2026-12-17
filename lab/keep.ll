; ModuleID = '<stdin>'
source_filename = "<stdin>"

define double @keep(double %x, double %y) {
entry:
  %product = fmul double %y, 2.000000e+00
  %sum = fadd double %x, %product
  %sum6 = fadd double %sum, %y
  ret double %sum6
}
