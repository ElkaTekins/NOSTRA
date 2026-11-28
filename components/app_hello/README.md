# NOSTRA screening UI controller

This component owns the GSP event callback and the NOSTRA home, measurement,
and result page flow. It depends on ESP-GSP and generated bindings from
`ui/main.json`; it does not initialize the panel, Wi-Fi, the Arduino node, or
Agora.

`app_nostra_create()` registers the controller for an already running GSP UI.
It borrows the UI handle and owns its timer and private session state. Keep the
UI alive for the controller's lifetime. The current timed flow is a UI PoC and
ends with an explicitly synthetic scenario; it does not wait for the Arduino sensor
node or load files from `data/cycles/`.

`app_nostra_read()` returns a value snapshot for diagnostics. Use
`app_nostra_set_result()` to supply a result from a future sensor integration,
and `app_nostra_set_status()` to update connectivity indicators. Do not call
the controller concurrently from unrelated tasks without adding synchronization
and a documented ownership model.

The sensor-node HTTP client and Agora voice integration are not implemented in
this component yet. The Arduino node currently exposes its model output through
HTTP, with `is_synthetic` and an assistant-safe interpretation scope. Future
integration should use supported configuration for network credentials and
pass the provenance/result to the voice agent without asking it to infer a
medical condition.

Detailed UI ownership and lifecycle rules follow the owning API in
[`include/app_hello.h`](include/app_hello.h). Keep public headers small and
implementation details private to this component.
