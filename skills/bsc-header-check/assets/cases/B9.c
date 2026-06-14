#include "bishengc_safety.hbs"
_Safe int read(int *_Borrow p){ return *p; }
_Safe int caller(int *_Borrow _ArrayElem arr){ return read(arr); }
int main(void){return 0;}
