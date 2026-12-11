                           
                                                                                                             
                                                                                          
                       
                                                                       
#include "modules/virt/vm_overlay_boot.h"

#include <stdlib.h>
#include <glib/gstdio.h>

#include "modules/network/tenant_overlay.h"
#include "modules/virt/vm_manager.h"
#include "utils/pcv_validate.h"

                                                                                        
PcvOverlayMetaState
pcv_vm_overlay_meta_state(virDomainPtr dom)
{
    char *meta = virDomainGetMetadata(dom, VIR_DOMAIN_METADATA_ELEMENT,
                                      PCV_OVERLAY_METADATA_URI, 0);
    if (!meta) {
        virResetLastError();                                                
        return PCV_OVERLAY_META_NONE;
    }
    gchar *mode = NULL, *tenant = NULL;
    gboolean parsed = _overlay_metadata_parse(meta, &mode, &tenant);
    free(meta);                                     
    PcvOverlayMetaState st = !parsed ? PCV_OVERLAY_META_UNREADABLE
                           : (g_strcmp0(mode, "tenant-overlay") == 0 ? PCV_OVERLAY_META_OVERLAY
                                                                      : PCV_OVERLAY_META_NONE);
    g_free(mode);
    g_free(tenant);
    return st;
}

                                           
PcvOverlayBootVerdict
pcv_vm_overlay_boot_verdict(PcvOverlayMetaState meta, gboolean endpoint_present, gboolean tap_in_root)
{
    if (meta == PCV_OVERLAY_META_UNREADABLE)
        return PCV_OVERLAY_BOOT_WARN_UNREADABLE;
    if (meta != PCV_OVERLAY_META_OVERLAY || endpoint_present)
        return PCV_OVERLAY_BOOT_KEEP;
    return tap_in_root ? PCV_OVERLAY_BOOT_STOP : PCV_OVERLAY_BOOT_KEEP;
}

                                                                                                      
GHashTable *
pcv_vm_overlay_wired_member_vms(GError **error)
{
    GPtrArray *netns = pcv_tenant_overlay_wg_list_netns(error);
    if (!netns)
        return NULL;
                                                  
    GHashTable *present = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < netns->len; i++)
        g_hash_table_add(present, g_ptr_array_index(netns, i));

    GHashTable *wired = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
                                                                                       
                                                                       
    GPtrArray *tenants = pcv_tenant_overlay_list();
    GPtrArray *vms = pcv_tenant_overlay_list_member_vms();
    for (guint t = 0; tenants && t < tenants->len; t++) {
        const gchar *tenant = g_ptr_array_index(tenants, t);
        for (guint v = 0; vms && v < vms->len; v++) {
            const gchar *vm = g_ptr_array_index(vms, v);
            gchar *ep = NULL;
            if (pcv_tenant_overlay_get_member_ep(tenant, vm, &ep) && ep && g_hash_table_contains(present, ep))
                g_hash_table_add(wired, g_strdup(vm));
            g_free(ep);
        }
    }
    if (tenants) g_ptr_array_unref(tenants);
    if (vms) g_ptr_array_unref(vms);
    g_hash_table_unref(present);
    g_ptr_array_unref(netns);
    return wired;
}

                                         
gboolean
pcv_vm_overlay_boot_guard(virDomainPtr dom, const gchar *name, GHashTable *wired)
{
    g_return_val_if_fail(dom && name && wired, FALSE);
                                              
    PcvOverlayMetaState st = pcv_vm_overlay_meta_state(dom);
    if (st == PCV_OVERLAY_META_NONE)
        return FALSE;
                                                                
    if (st == PCV_OVERLAY_META_UNREADABLE) {
        g_warning("[ovl5] 부트 점검: VM '%s' overlay 메타데이터가 있으나 읽을 수 없다 — 정지하지 않는다(수동 확인 필요)", name);
        return FALSE;
    }

                                                               
    const gboolean endpoint_present = g_hash_table_contains(wired, name);
    gboolean tap_in_root = FALSE;
    if (!endpoint_present) {
        char *xml = virDomainGetXMLDesc(dom, 0);
        gchar *tap = NULL, *mac = NULL;
        if (xml && _overlay_live_iface_parse(xml, &tap, &mac) && tap && pcv_validate_bridge_name(tap)) {
                                                                                                
            g_autofree gchar *path = g_strdup_printf("/sys/class/net/%s", tap);
            tap_in_root = g_file_test(path, G_FILE_TEST_EXISTS);
        }
        free(xml);
        g_free(tap);
        g_free(mac);
    }
    if (pcv_vm_overlay_boot_verdict(st, endpoint_present, tap_in_root) != PCV_OVERLAY_BOOT_STOP)
        return FALSE;

                                                                       
    g_warning("[ovl5] 부트 점검: 실행 중 tenant-overlay VM '%s' 가 전용 회선 없이 tap 이 root 네트워크에 있다 — 정지한다", name);
    if (virDomainDestroy(dom) != 0) {
        g_warning("[ovl5] 부트 점검: VM '%s' 정지 실패 — 수동 조치 필요(virsh destroy)", name);
        return FALSE;
    }
    return TRUE;
}

                                                                                             
guint
pcv_vm_overlay_reap_unwired_running(GHashTable *running, GHashTable *wired)
{
    g_return_val_if_fail(running && wired, 0);
    guint reaped = 0;
    GPtrArray *members = pcv_tenant_overlay_list_member_vms();
    for (guint i = 0; members && i < members->len; i++) {
        const gchar *vm = g_ptr_array_index(members, i);
                                                          
        if (!g_hash_table_contains(running, vm) || g_hash_table_contains(wired, vm))
            continue;
        g_warning("[ovl5] 부트 점검: 실행 중 오버레이 멤버 '%s' 에 전용 회선이 없다 — 멤버십을 회수한다", vm);
        pcv_tenant_overlay_on_vm_gone(vm);
        reaped++;
    }
    if (members) g_ptr_array_unref(members);
    return reaped;
}
