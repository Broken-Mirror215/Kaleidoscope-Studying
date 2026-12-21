def binary : 1 (left right) right;

def sumto(n)
    var total=0 in 
        (for i = 1, i <n in 
            total = total + i): total;