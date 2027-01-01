#include <assert.h>
#include <stdio.h>
#include "sway/input/post_apollo_mouse_learn_policy.h"
int main(void){
    assert(pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_POINTER,275,true));
    assert(pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,2,true));
    assert(pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,194,true));
    assert(!pa_mouse_learn_event(4,5,true,true,true,PA_MOUSE_LEARN_KEYBOARD,2,true));
    assert(!pa_mouse_learn_event(4,4,false,true,true,PA_MOUSE_LEARN_KEYBOARD,2,true));
    assert(!pa_mouse_learn_event(4,4,true,false,true,PA_MOUSE_LEARN_KEYBOARD,2,true));
    assert(!pa_mouse_learn_event(4,4,true,true,false,PA_MOUSE_LEARN_KEYBOARD,2,true));
    assert(!pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,2,false));
    assert(!pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_POINTER,272,true));
    assert(!pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,1,true));
    assert(!pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,29,true));
    assert(!pa_mouse_learn_event(4,4,true,true,true,PA_MOUSE_LEARN_KEYBOARD,116,true));
    puts("PA_MOUSE_LEARN_POLICY_PASS");return 0;
}
