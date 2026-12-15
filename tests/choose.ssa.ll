; ModuleID = 'choose.ll'
source_filename = "choose.ll"

define i32 @choose(i1 %cond) {
entry:
  br i1 %cond, label %then, label %else

then:                                             ; preds = %entry
  br label %merge

else:                                             ; preds = %entry
  br label %merge

merge:                                            ; preds = %else, %then
  %x.0 = phi i32 [ 10, %then ], [ 20, %else ]
  ret i32 %x.0
}
