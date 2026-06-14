#include "bishengc_safety.hbs"
_Safe void f(void){
  int *_Owned p = safe_malloc<int>(0);
  p[0] = 1;
  safe_free<int>(p);
}
int main(void){return 0;}
