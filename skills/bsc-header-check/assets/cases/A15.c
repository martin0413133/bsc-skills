#include "bishengc_safety.hbs"
_Safe void f(void){ _Unsafe static int *_Owned _Nullable q = nullptr; (void)q; }
int main(void){return 0;}
