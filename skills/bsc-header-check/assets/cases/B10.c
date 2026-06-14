#include "bishengc_safety.hbs"
_Safe int idx(int *_Borrow _ArrayElem p){ return p[0]; }
_Safe int caller(int *_Borrow p){ return idx(p); }
int main(void){return 0;}
