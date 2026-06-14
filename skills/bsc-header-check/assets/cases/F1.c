#include "bishengc_safety.hbs"
_Safe int *_Owned make(void){ return safe_malloc<int>(0); }
int main(void){return 0;}
