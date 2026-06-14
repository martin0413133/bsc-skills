#include "bishengc_safety.hbs"
extern _Safe int *get_raw(void);
extern _Safe void take(const int *_Borrow b);
_Safe void use(void){ take(&_Const *get_raw()); }
int main(void){return 0;}
