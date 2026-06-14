#include "bishengc_safety.hbs"
extern _Safe int *get_raw(void);
extern _Safe void take(int *_Borrow b);
_Safe void use(void){ take(_Unsafe((int*_Borrow)get_raw())); }
int main(void){return 0;}
