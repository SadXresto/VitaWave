#include "platform/platform.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <psp2/apputil.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/sysmodule.h>
#include <psp2/types.h>

static bool     s_net_inited = false;
static bool     s_net_connected = false;
static uint64_t s_net_last_poll = 0;
static int      s_battery = -1;
static uint64_t s_battery_last_poll = 0;

bool platform_init(void) {
    SceAppUtilInitParam app_param;
    memset(&app_param, 0, sizeof app_param);
    SceAppUtilBootParam boot_param;
    memset(&boot_param, 0, sizeof boot_param);
    int rc = sceAppUtilInit(&app_param, &boot_param);
    if (rc < 0) LOGW("sceAppUtilInit failed: 0x%08X", (unsigned)rc);

    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    static void *net_mem = NULL;
    net_mem = malloc(1024 * 1024);
    if (net_mem) {
        SceNetInitParam param;
        memset(&param, 0, sizeof param);
        param.memory = net_mem;
        param.size = 1024 * 1024;
        param.flags = 0;
        rc = sceNetInit(&param);
        if (rc < 0) {
            LOGE("sceNetInit failed: 0x%08X", (unsigned)rc);
        } else {
            rc = sceNetCtlInit();
            if (rc < 0) {
                LOGE("sceNetCtlInit failed: 0x%08X", (unsigned)rc);
                sceNetTerm();
            } else {
                s_net_inited = true;
            }
        }
    }

    fs_mkdir_p(VW_DATA_DIR);
    fs_mkdir_p(VW_DATA_DIR "/cache");
    fs_mkdir_p(VW_DATA_DIR "/cache/art");
    // Drop-in folder for music copied from a PC; the library scan includes it.
    fs_mkdir_p(VW_DATA_DIR "/downloads");

    platform_network_poll();
    s_battery = scePowerGetBatteryLifePercent();
    return true;
}

void platform_shutdown(void) {
    if (s_net_inited) {
        sceNetCtlTerm();
        sceNetTerm();
        s_net_inited = false;
    }
    sceAppUtilShutdown();
}

const char *platform_data_dir(void) { return VW_DATA_DIR; }

void platform_network_poll(void) {
    if (!s_net_inited) {
        s_net_connected = false;
        return;
    }
    uint64_t now = util_now_ms();
    if (now - s_net_last_poll < 2000 && s_net_last_poll != 0) return;
    s_net_last_poll = now;
    int state = 0;
    int rc = sceNetCtlInetGetState(&state);
    if (rc < 0) {
        s_net_connected = false;
        return;
    }
    // 2 = obtained IP address, 3 = ready; 1 = connecting.
    bool was = s_net_connected;
    s_net_connected = (state == 2 || state == 3);
    if (was != s_net_connected)
        LOGI("network state: %d (%s)", state, s_net_connected ? "online" : "offline");
}

bool platform_network_connected(void) {
    platform_network_poll();
    return s_net_connected;
}

const char *platform_network_state_text(void) {
    if (!s_net_inited) return "Network unavailable";
    platform_network_poll();
    if (s_net_connected) return "Online";
    return "Offline";
}

int platform_battery_percent(void) {
    uint64_t now = util_now_ms();
    if (s_battery < 0 || now - s_battery_last_poll > 5000) {
        s_battery = scePowerGetBatteryLifePercent();
        s_battery_last_poll = now;
    }
    return s_battery;
}

bool platform_charging(void) { return scePowerIsBatteryCharging() != 0; }

static bool current_time(struct tm *out) {
    SceDateTime dt;
    if (sceRtcGetCurrentClockLocalTime(&dt) < 0) return false;
    memset(out, 0, sizeof *out);
    out->tm_year = (int)dt.year - 1900;
    out->tm_mon = (int)dt.month - 1;
    out->tm_mday = (int)dt.day;
    out->tm_hour = (int)dt.hour;
    out->tm_min = (int)dt.minute;
    out->tm_sec = (int)dt.second;
    return true;
}

bool platform_clock_valid(void) {
    struct tm t;
    if (!current_time(&t)) return false;
    // A Vita that has been off for a long time can boot with a 1970 clock, which
    // makes every TLS certificate look expired.
    return (t.tm_year + 1900) >= 2024;
}

void platform_clock_string(char *out, int n) {
    struct tm t;
    if (!current_time(&t)) {
        snprintf(out, (size_t)n, "--:--");
        return;
    }
    static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int wd = t.tm_wday;
    int mo = t.tm_mon;
    if (wd < 0 || wd > 6) wd = 0;
    if (mo < 0 || mo > 11) mo = 0;
    snprintf(out, (size_t)n, "%s %d %s  %02d:%02d", days[wd], t.tm_mday, months[mo], t.tm_hour,
             t.tm_min);
}
