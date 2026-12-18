// Pendant-wide settings saved in NVS. See Settings.h.

#include "Settings.h"
#include "NVS.h"

bool z_home_enable = false;

static nvs_handle_t settings_nvs = 0;

static bool open_settings() {
    if (!settings_nvs) {
        settings_nvs = nvs_init("settings");
    }
    return settings_nvs != 0;
}

void load_global_settings() {
    if (!open_settings()) {
        return;  // NVS unavailable: keep the defaults
    }
    int32_t v = z_home_enable ? 1 : 0;
    nvs_get_i32(settings_nvs, "zHomeEnable", &v);  // left unchanged if never saved
    z_home_enable = v != 0;
}

void set_z_home_enable(bool enable) {
    z_home_enable = enable;
    if (open_settings()) {
        nvs_set_i32(settings_nvs, "zHomeEnable", enable ? 1 : 0);
        nvs_commit(settings_nvs);
    }
}
