#include "bishengc_safety.hbs"
int x = 0;
int *_Borrow g = &_Const x;
int main(void){return 0;}
