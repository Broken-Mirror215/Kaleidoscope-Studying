define i32 @choose(i1 %cond) {
entry:
    %x = alloca i32 
    br i1 %cond, label %then, label %else 

then: 
    store i32 10, ptr %x 
    br label %merge 

else: 
    store i32 20, ptr %x 
    br label %merge 

merge:
    %result = load i32, ptr %x 
    ret i32 %result
}

