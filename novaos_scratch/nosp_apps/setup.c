#include "nosp_sdk.h"

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    if (api && api->app_ctl_fn) {
        char buf[192] = {0};
        api->app_ctl_fn("run_setup", arg ? arg : "", buf, sizeof(buf));
    }
}
