// Pendant-wide settings saved in NVS. See Settings.h.

#include "Settings.h"
#include "NVS.h"
#include "FluidNCModel.h"  // inInches

bool z_home_enable = false;
bool z_jog_enable  = true;
bool thc_enable    = false;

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

    v = z_jog_enable ? 1 : 0;
    nvs_get_i32(settings_nvs, "zJogEnable", &v);
    z_jog_enable = v != 0 && z_home_enable;  // no Z jog without the Z axis

    v = thc_enable ? 1 : 0;
    nvs_get_i32(settings_nvs, "thcEnable", &v);
    thc_enable = v != 0 && z_home_enable;  // no THC without the Z axis

    v = inInches ? 1 : 0;
    nvs_get_i32(settings_nvs, "unitsInches", &v);
    inInches = v != 0;
}

void set_z_home_enable(bool enable) {
    z_home_enable = enable;
    if (open_settings()) {
        nvs_set_i32(settings_nvs, "zHomeEnable", enable ? 1 : 0);
        nvs_commit(settings_nvs);
    }
    if (!enable && z_jog_enable) {
        set_z_jog_enable(false);  // no Z jog without the Z axis (re-enabling Z Axis leaves it off)
    }
    if (!enable && thc_enable) {
        set_thc_enable(false);  // nor a THC, which works by moving Z
    }
}

void set_z_jog_enable(bool enable) {
    z_jog_enable = enable;
    if (open_settings()) {
        nvs_set_i32(settings_nvs, "zJogEnable", enable ? 1 : 0);
        nvs_commit(settings_nvs);
    }
}

void set_thc_enable(bool enable) {
    thc_enable = enable;
    if (open_settings()) {
        nvs_set_i32(settings_nvs, "thcEnable", enable ? 1 : 0);
        nvs_commit(settings_nvs);
    }
}

void set_pendant_inches(bool inches) {
    inInches = inches;
    if (open_settings()) {
        nvs_set_i32(settings_nvs, "unitsInches", inches ? 1 : 0);
        nvs_commit(settings_nvs);
    }
}
