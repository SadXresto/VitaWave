// VitaWave - main loop. Initialises the Vita services, renders the UI at the
// display refresh rate and shuts down through a bounded, save-first path.
#include "app.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/util.h"
#include "input/input.h"
#include "net/task.h"
#include "platform/ime.h"
#include "platform/platform.h"
#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/font.h"

#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <vita2d.h>

static void fatal(const char *message) {
    LOGE("fatal: %s", message);
    if (vita2d_get_context()) {
        vita2d_start_drawing();
        vita2d_clear_screen();
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_MED, 480, 250, VW_RGB(255, 90, 100), message);
        draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, 480, 286, VW_RGB(150, 160, 175),
                         "Press START to exit.");
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    sceKernelDelayThread(2 * 1000 * 1000);
}

int main(void) {
    // The log lives in the data folder. Some cards refuse the "ux0:/data/..."
    // spelling or have no /data at all, so try both and fall back to the card
    // root: without a log there is nothing to diagnose a launch crash with.
    bool have_dir = fs_mkdir_p("ux0:/data/VitaWave");
    if (!have_dir) have_dir = fs_mkdir_p("ux0:data/VitaWave");
    if (!have_dir) {
        fs_mkdir_p("ux0:/data");
        have_dir = fs_mkdir_p("ux0:/data/VitaWave");
    }
    log_init(have_dir ? "ux0:/data/VitaWave/vitawave.log" : "ux0:/vitawave.log");
    LOGI("VitaWave starting (data dir %s)", have_dir ? "ux0:/data/VitaWave" : "unavailable");
    // Keep the CPU at full speed for decoding; the player is the only workload.
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);

    platform_init();
    ime_init();   // system keyboard module

    // The default 1 MiB per-frame pool is shared by every textured and vertex
    // draw call; this UI submits far more than that per frame, and overflow is a
    // NULL write inside libvita2d. 6 MiB leaves a wide margin.
    int gxm = vita2d_init_advanced(6 * 1024 * 1024);
    if (gxm < 0) gxm = vita2d_init_advanced(3 * 1024 * 1024);
    if (gxm < 0) gxm = vita2d_init();
    if (gxm < 0) {
        // Without a live GXM context every later draw call faults inside the
        // driver, which the console reports as a GPU crash. Stop cleanly instead.
        LOGE("vita2d_init failed: 0x%08X", (unsigned)gxm);
        log_shutdown();
        sceKernelExitProcess(0);
        return 1;
    }
    LOGI("vita2d ready");
    vita2d_set_clear_color(VW_RGB(0, 0, 0));
    vita2d_set_vblank_wait(1);

    if (!font_init()) fatal("Could not load the bundled fonts");
    input_init();
    task_init();
    artwork_init();

    App *app = app_create();
    bool show_error = !app || !app->player || !app->library || !app->store;
    if (show_error) fatal("Could not start the audio engine");

    uint64_t started = util_now_ms();

    while (app_is_running(app) && !show_error) {
        app_update(app);

        vita2d_start_drawing();
        vita2d_clear_screen();
        app_draw(app);
        // Watch the shared pool: a frame that runs it dry is the failure mode
        // behind a driver crash, and this records it instead of losing it.
        static unsigned int pool_low;
        unsigned int pool_free = vita2d_pool_free_space();
        if (pool_free < 64 * 1024 && pool_low != pool_free / 4096) {
            pool_low = pool_free / 4096;
            LOGW("frame pool nearly exhausted: %u bytes left", pool_free);
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);

        // Breadcrumb: if the app dies, the log names the last screen it drew.
        static int frames;
        if (++frames % 600 == 0) LOGI("alive: frame %d, tab %d", frames, app->tab);

        // A broken frame should never spin the CPU without presenting.
        if (util_now_ms() - started > 24ull * 60ull * 60ull * 1000ull) {
            LOGW("running for 24h, exiting to release the GXM context");
            break;
        }
    }

    LOGI("VitaWave shutting down");
    // Save first: background tasks may still be blocked in curl, so we do not
    // join them. The process exit below stops every thread at once.
    app_shutdown_save(app);
    if (app->player) {
        player_stop(app->player);
        player_destroy(app->player);
        app->player = NULL;
    }
    artwork_shutdown();
    // Let the GPU finish the last scene before tearing the context down.
    vita2d_wait_rendering_done();
    vita2d_fini();
    font_shutdown();
    input_shutdown();
    platform_shutdown();
    log_shutdown();

    sceKernelExitProcess(0);
    return 0;
}
