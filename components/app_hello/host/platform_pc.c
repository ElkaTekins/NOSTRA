// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "app_hello.h"
#include "gsp_sim_bridge.h"

static struct {
    app_nostra_handle_t controller;
} backend;

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    return app_nostra_create(ui, &backend.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    app_nostra_snapshot_t snapshot;
    if (app_nostra_read(backend.controller, &snapshot) == ESP_GSP_OK) {
        fprintf(stderr, "nostra_backend: phase=%d, last_error=%d\n",
                (int)snapshot.phase, (int)snapshot.last_error);
    }
    const esp_gsp_err_t err = app_nostra_destroy(&backend.controller);
    if (err != ESP_GSP_OK) {
        fprintf(stderr, "nostra_backend: cleanup failed (%d)\n", err);
    }
}
