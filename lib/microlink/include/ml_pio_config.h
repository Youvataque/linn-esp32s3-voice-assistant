#pragma once

/* MicroLink Kconfig defaults for PlatformIO Arduino builds (ESP-IDF 5.5) */
#ifndef WIREGUARD_CRYPTO_REFC
#define WIREGUARD_CRYPTO_REFC 1
#endif

#ifndef CONFIG_ML_MAX_PEERS
#define CONFIG_ML_MAX_PEERS 16
#endif

/* Tailscale DERP region 18 = Paris */
#ifndef CONFIG_ML_DERP_REGION
#define CONFIG_ML_DERP_REGION 18
#endif

#ifndef CONFIG_ML_DERP_VERIFY_CERT
#define CONFIG_ML_DERP_VERIFY_CERT 1
#endif

#ifndef CONFIG_ML_NVS_MAX_PEERS
#define CONFIG_ML_NVS_MAX_PEERS 64
#endif

#ifndef CONFIG_ML_H2_BUFFER_SIZE_KB
#define CONFIG_ML_H2_BUFFER_SIZE_KB 256
#endif

#ifndef CONFIG_ML_JSON_BUFFER_SIZE_KB
#define CONFIG_ML_JSON_BUFFER_SIZE_KB 256
#endif

#ifndef CONFIG_ML_PACKET_FILTER_ENFORCE
#define CONFIG_ML_PACKET_FILTER_ENFORCE 1
#endif

#ifndef CONFIG_ML_FILTER_MAX_ENTRIES
#define CONFIG_ML_FILTER_MAX_ENTRIES 4096
#endif

#ifndef CONFIG_ML_UDP_RX_TASK_PRIO
#define CONFIG_ML_UDP_RX_TASK_PRIO 7
#endif

#ifndef CONFIG_ML_STOP_TIMEOUT_MS
#define CONFIG_ML_STOP_TIMEOUT_MS 30000
#endif

#ifndef CONFIG_ML_PRIORITY_PEER_IP
#define CONFIG_ML_PRIORITY_PEER_IP ""
#endif

#ifndef CONFIG_ML_DEVICE_NAME
#define CONFIG_ML_DEVICE_NAME "linn"
#endif

/* Pin all MicroLink tasks to Core 0 so Core 1 stays dedicated to audio + 30 FPS display */
#ifndef ML_TASK_APP_CORE
#define ML_TASK_APP_CORE 0
#endif
