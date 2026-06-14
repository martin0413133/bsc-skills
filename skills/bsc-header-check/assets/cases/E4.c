#include "bishengc_safety.hbs"
typedef _Safe int (*cb_t)(const int *_Borrow p);
_Safe void use(cb_t cb){ (void)cb; }
int main(void){return 0;}
