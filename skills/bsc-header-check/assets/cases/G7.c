#include "bishengc_safety.hbs"
extern _Safe int *get_raw(void);
_Safe void use(void){
  _Unsafe { int *_Borrow b = (int*_Borrow)get_raw(); (void)b; }
}
int main(void){return 0;}
