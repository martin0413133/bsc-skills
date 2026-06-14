#include "bishengc_safety.hbs"
_Safe int f(int *_Borrow _ArrayElem arr){ return arr[0]; }
int main(void){return 0;}
