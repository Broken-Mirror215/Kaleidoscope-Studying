extern putchard(x);

def binary > 10 (a b) 
    b < a;

def binary : 1 (a b) 
    b;

def printdensity(d)
    if d > 8 then
        putchard(32)
    else if d > 4 then 
        putchard(46)
    else if d > 2 then 
        putchard(43)
    else
        putchard(42);



#printdensity(1) :
#printdensity(2) :
#printdensity(3) :
#printdensity(4) :
#printdensity(5) :
#printdensity(9) :
#putchard(10);


def binary | 5 (a b) 
    if a then 1
    else if b then 1
    else 0;

def mandelconverger(x y n cx cy) 
    if (n > 255) | (x*x + y*y > 4) then 
        n
    else 
        mandelconverger(x*x - y*y + cx, 2*x*y + cy, n + 1, cx, cy);


def mandelconverge(cx cy)
    mandelconverger(cx, cy, 0, cx, cy);

#mandelconverge(1, 0);
#mandelconverge(0.5, 0);
#mandelconverge(0.4, 0);
#mandelconverge(0, 0);

def unary - (v)
    0 - v;

def mandelhelp(xmin xmax dx ymin ymax dy)
    for y = ymin, y < ymax, dy in (
        (for x = xmin, x < xmax, dx in
            printdensity(mandelconverge(x, y)))
        : putchard(10)
    );

def mandel(x0 y0 dx dy)
    mandelhelp(x0, x0 + dx * 78, dx,
               y0, y0 + dy * 40, dy);


mandel(-2.3, -1.3, 0.05, 0.07);
