#include "bishengc_safety.hbs"
_Safe void f(void){ int *_Owned _Nullable p = nullptr; (void)p; }
int main(void){return 0;}
