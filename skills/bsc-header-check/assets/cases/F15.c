#include "bishengc_safety.hbs"
_Safe void consume(int *_Owned p){ safe_free((void*_Nullable _Owned)p); }
int main(void){return 0;}
