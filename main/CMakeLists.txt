idf_component_register(
    SRCS "app_main.c" "imu_task.c" "rtc_task.c" "power_task.c" "ui_tick_task.c" "screen_manager.c" "watchface_app.c" "app_launcher.c"
    "settings_app.c" "ble_notify.c" "notif_consumer_task.c" "notif_history.c" "notification_app.c"
    INCLUDE_DIRS "."
)
