#include "bishengc_safety.hbs"
_Safe void f(void){ static const int K = 1; (void)K; }
int main(void){return 0;}
