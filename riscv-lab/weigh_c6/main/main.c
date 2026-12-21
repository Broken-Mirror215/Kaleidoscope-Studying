#include <stdio.h>
extern double weigh(double x, double y);

void app_main(void) {


    double result = weigh(3.5,4.5);
    printf("result is %.1f\n",result);
}