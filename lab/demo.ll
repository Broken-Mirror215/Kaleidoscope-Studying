; ModuleID = '<stdin>'
source_filename = "<stdin>"

define double @weigh(double %x, double %y) {
entry:
  %product = fmul double %y, 2.000000e+00
  %sum = fadd double %x, %product
  ret double %sum
}
