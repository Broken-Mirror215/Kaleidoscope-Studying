source_filename = "Kaleidoscope"

declare double @cos(double)

define double @wave(double %x) {
entry:
  %calltmp = call double @cos(double %x)
  ret double %calltmp
}
