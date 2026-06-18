#include "bsp/esp-bsp.h"
#include "screen_manager.h"

void ui_tick_task(void *arg) {
	ScreenManager *sm = (ScreenManager *)arg;
	while (1) {
		bsp_display_lock(0);
		screen_manager_tick(sm);
		bsp_display_unlock();
		vTaskDelay(pdMS_TO_TICKS(500)); // update UI twice a second — plenty for a clock
	}
}
