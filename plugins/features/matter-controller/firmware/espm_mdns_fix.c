// Workaround for finding devices on the network with CHIP's ESP32 DNS-SD (the mDNS component).
//
// CHIP looks for the device of a pairing code by its discriminator, a DNS-SD subtype, and passes
// the whole name as the service type: "_S3._sub._matterc". The mDNS component only splits that at
// the first dot and asks for a label "_sub._matterc" that no device has: devices already on the
// network (e.g. Tasmota, or shared from another hub) are never found, only those over BLE.
//
// Ask for the plain type instead: CHIP compares the discriminator of every result itself.
//
// Fixed in connectedhomeip by https://github.com/project-chip/connectedhomeip/pull/75324 (December
// 2026), but not in esp-matter up to 1.6.1~1. Remove this once the pinned esp-matter has it.
//
// Linked with -Wl,--wrap=mdns_query_async_new -Wl,--wrap=mdns_lookup_delegated_service (see the
// feature's index.ts). CHIP's minimal mDNS, used without a border router or relay, isn't affected.
#include "sdkconfig.h"

#if !CONFIG_USE_MINIMAL_MDNS
#include <string.h>
#include "mdns.h"

mdns_search_once_t *__real_mdns_query_async_new(const char *name, const char *service_type, const char *proto,
                                                uint16_t type, uint32_t timeout, size_t max_results,
                                                mdns_query_notify_t notifier);
esp_err_t __real_mdns_lookup_delegated_service(const char *instance, const char *service_type, const char *proto,
                                               size_t max_results, mdns_result_t **result);

/** "_S3._sub._matterc" → "_matterc"; other types as they are. */
static const char *without_subtype(const char *service_type)
{
    static const char SUB[] = "._sub.";
    const char *sub = service_type ? strstr(service_type, SUB) : NULL;
    return sub ? sub + sizeof(SUB) - 1 : service_type;
}

mdns_search_once_t *__wrap_mdns_query_async_new(const char *name, const char *service_type, const char *proto,
                                                uint16_t type, uint32_t timeout, size_t max_results,
                                                mdns_query_notify_t notifier)
{
    return __real_mdns_query_async_new(name, without_subtype(service_type), proto, type, timeout, max_results,
                                       notifier);
}

esp_err_t __wrap_mdns_lookup_delegated_service(const char *instance, const char *service_type, const char *proto,
                                               size_t max_results, mdns_result_t **result)
{
    return __real_mdns_lookup_delegated_service(instance, without_subtype(service_type), proto, max_results, result);
}
#endif
