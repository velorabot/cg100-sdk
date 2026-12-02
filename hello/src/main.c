/* Hello: the smallest add-in on the shared base (../lib/cg.h).
   A square you move with the arrows. BACK quits to the MPM menu. */

#include "cg.h"

int main(void)
{
    if(!cg_init())
        return 1;

    int x = DWIDTH / 2 - 8, y = DHEIGHT / 2 - 8;

    while(1) {
        keys_update();
        if(key_pressed(K_BACK))
            break;
        if(key_down(K_LEFT)  && x > 0)            x -= 2;
        if(key_down(K_RIGHT) && x < DWIDTH - 16)  x += 2;
        if(key_down(K_UP)    && y > 30)           y -= 2;
        if(key_down(K_DOWN)  && y < DHEIGHT - 34) y += 2;

        ui_frame("Hello");
        drect(x, y, x + 15, y + 15, CG_ACCENT);
        ui_hint("Arrows: move     BACK: quit");
        dupdate();
        cg_sleep_ms(8);
    }

    cg_quit();
    return 0;
}
