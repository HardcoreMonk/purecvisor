   
                           
                                                                      
  
                           
                                                   
                                                    
                                        
  
                                                       
                                                             
                                                            
                                                             
                                                        
                                                 
  
                                                                    
                                                        
                                                   
  
            
                                                                                
                                                                                           
                                                                                        
  
                 
                                                    
                                                       
                                                   
  
                          
                                                        
                                                 
                                                                            
  
         
                                                                      
                                    
                                                                       
                                                                                
                                                      
  
          
                               
                                            
   
#include "api/drain.h"
#include <glib.h>
#include <gio/gio.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <json-glib/json-glib.h>
#include <string.h>
#include <stdlib.h>

#include "api/uds_server.h"
#include "modules/dispatcher/handler_vm_start.h"                                                     
#include "modules/dispatcher/rpc_utils.h"
#include "modules/network/vpc/vpc_manager.h"
#include "modules/resource/resource_gate.h"
#include "modules/core/vm_state.h"
#include "modules/core/cpu_allocator.h"
#include "modules/virt/virt_conn_pool.h"
#include "modules/virt/vm_manager.h"                                                     
                                                                                                    
                                                                                           
#include "modules/virt/vm_start_capacity.h"                                                    
#include "modules/audit/pcv_audit.h"
#include "api/ws_server.h"
#include "../network/security_group.h"
#include "../network/tenant_overlay.h"
#include "../network/network_dhcp.h"                                                                     
#include "../network/network_manager.h"                                     
#include "../network/dpdk_manager.h"                                                           
#include "../network/pcv_qos.h"                                                                
#include "modules/dispatcher/rpc_completion.h"                             
#include "utils/pcv_validate.h"                                                                     
                                                                                              

  
                                                         
                                                          
                                           
   
extern virDomainPtr pure_virt_get_domain(virConnectPtr conn, const gchar *identifier);

                                                                
#define MAX_PHYSICAL_CPUS 256

   
                  
                                  
  
                               
                                                             
                 
                                              
                                            
                                                       
  
                                                                  
                                                                     
   
typedef struct {
    gchar *vm_id;                                                          
    gchar *alloc_key;                                                                  
                                                                                
                                                                
    gchar *bridge_name;                                                 
                                                                   
                                                                
                                                                 
    GArray *allocated_cpus;                                             
    gint numa_node;                                                      
    gchar *origin;                                                          
    PcvVmStartDoneFn done;                                         
    gpointer done_data;                                         
    gint64 worker_start_us;                                                    
    PcvVmLock *lock;                                                                    
} VmStartContext;

   
                         
                                     
                                                 
                                                         
                                                                                
   
static void free_vm_start_context(gpointer data) {
    if (!data) return;
    VmStartContext *ctx = (VmStartContext *)data;
    g_free(ctx->vm_id);
    g_free(ctx->alloc_key);
    g_free(ctx->bridge_name);
    g_free(ctx->origin);
    if (ctx->allocated_cpus) g_array_unref(ctx->allocated_cpus);
    g_free(ctx);
}

   
                               
                                                            
                                                        
                                                      
                                                    
  
                                                                       
                                                              
                                                       
  
                      
                                                                           
                                                                         
                                                                     
                                            
  
                            
                                                                         
                                                                
                                                                          
                                                                                         
                                                             
                                                                                    
                                                                      
                                                              
                                                                          
                                                    
  
                                
                                                              
                                                             
                                                  
                                                              
            
  
                                                                          
                                                                           
                                                            
                                                                      
                                                                             
  
                                                                    
                                                                          
                                                      
                                                                       
                                                 
                                                 
  
                                            
                                                                
                                                                            
                                       
                                                                   
                                                                     
   
static gboolean
_orchestrate_tenant_overlay(VmStartContext *ctx, virDomainPtr dom,
                            const gchar *canonical_name, GError **error)
{
                                                            
                                                           
                                                    
    char *meta = virDomainGetMetadata(dom, VIR_DOMAIN_METADATA_ELEMENT,
                                      PCV_OVERLAY_METADATA_URI, 0);
    if (!meta) {
                                                                  
                                                                           
                                                               
                                                             
        virResetLastError();
        return TRUE;
    }
    gchar *mode = NULL, *tenant = NULL;
    gboolean parsed = _overlay_metadata_parse(meta, &mode, &tenant);
                                                                     
                                                                  
    free(meta);                                                              
    if (!parsed) {
                                                                         
                                                                      
                                                                  
                                                                  
                                                               
                                                            
                                                                
                                                 
        g_free(mode);
        g_free(tenant);
        g_warning("[vm.start] VM '%s': overlay metadata 존재하나 파싱 불가 "
                  "(writer 버그 또는 XML 변조 의심) — fail-closed", ctx->vm_id);
                                                                
                                                           
        if (virDomainDestroy(dom) != 0) {
            g_warning("[vm.start] VM '%s': fail-closed destroy 실패 — VM이 미배선 상태로 "
                      "실행 중일 수 있음, 수동 조치 필요", ctx->vm_id);
        }
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "tenant-overlay VM '%s': overlay metadata 파싱 실패 "
                    "(존재하나 network_mode/tenant 복원 불가) — fail-closed", ctx->vm_id);
        return FALSE;
    }
    if (g_strcmp0(mode, "tenant-overlay") != 0) {
        g_free(mode);
        g_free(tenant);
        return TRUE;                                                    
    }
    g_free(mode);                          

                                                                
                                                            
                                                                  
    if (!canonical_name || !*canonical_name) {
        g_free(tenant);
                                                                    
                                                     
        if (virDomainDestroy(dom) != 0) {
            g_warning("[vm.start] VM '%s': fail-closed destroy 실패 — VM이 미배선 상태로 "
                      "실행 중일 수 있음, 수동 조치 필요", ctx->vm_id);
        }
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "tenant-overlay VM '%s': canonical domain name 없음 "
                    "(overlay attach 키가 dangling) — fail-closed", ctx->vm_id);
        return FALSE;
    }

                                             
                                                         
                                                           
    GError *lerr = NULL;
    gchar *overlay_ip = NULL, *ep_name = NULL, *subnet = NULL, *gw_cidr = NULL;
    gchar *tap = NULL, *mac = NULL, *live_xml = NULL;
    gboolean attached = FALSE;                                         

                                                             
    overlay_ip = pcv_tenant_overlay_attach_vm(tenant, canonical_name, &lerr);
    if (!overlay_ip)
        goto fail;
    attached = TRUE;

                                          
    if (!pcv_tenant_overlay_get_member_ep(tenant, canonical_name, &ep_name) || !ep_name) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "get_member_ep('%s','%s') 실패", tenant, canonical_name);
        goto fail;
    }

                                                      
    live_xml = virDomainGetXMLDesc(dom, 0);
    if (!live_xml) {
        virErrorPtr ve = virGetLastError();
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "virDomainGetXMLDesc 실패: %s", ve ? ve->message : "unknown");
        goto fail;
    }
    if (!_overlay_live_iface_parse(live_xml, &tap, &mac)) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "라이브 XML 에서 tenant-overlay ethernet tap/MAC 발견 실패 "
                    "(iface 부재 또는 target dev 미배정)");
        goto fail;
    }

                                                                   
                                                                    
                                                                      
                                                        
                                                                         
                                                                         
    if (!pcv_validate_bridge_name(tap)) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "라이브 XML 발견 tap 이름 화이트리스트 검증 실패: %s", tap);
        goto fail;
    }
    if (!pcv_validate_mac(mac)) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "라이브 XML 발견 guest MAC 화이트리스트 검증 실패: %s", mac);
        goto fail;
    }

                                           
    if (!pcv_tenant_overlay_get_subnet(tenant, &subnet) || !subnet) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "get_subnet('%s') 실패", tenant);
        goto fail;
    }
    gw_cidr = _overlay_gw_cidr_from_subnet(subnet);
    if (!gw_cidr) {
        g_set_error(&lerr, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "게이트웨이 CIDR 파생 실패(subnet='%s')", subnet);
        goto fail;
    }

                                                                    
    if (!pcv_tenant_overlay_wg_attach_tap(ep_name, tap, overlay_ip, gw_cidr, &lerr))
        goto fail;

                                                                
    if (!network_dhcp_reserve_overlay_ip(ep_name, tap, gw_cidr, mac, overlay_ip, &lerr))
        goto fail;

    g_message("[vm.start] VM '%s' tenant-overlay '%s' 배선 완료 "
              "(ep=%s tap=%s overlay_ip=%s gw=%s mac=%s)",
              canonical_name, tenant, ep_name, tap, overlay_ip, gw_cidr, mac);

    g_free(overlay_ip); g_free(ep_name); g_free(subnet); g_free(gw_cidr);
    g_free(tap); g_free(mac); g_free(live_xml); g_free(tenant);
    return TRUE;

fail:
                                                           
                                                        
                                                                
                                                                
                                                      
    if (ep_name)
        network_dhcp_release_overlay_ip(ep_name, NULL);
    if (attached) {
        GError *derr = NULL;
        if (!pcv_tenant_overlay_detach_vm(tenant, canonical_name, &derr)) {
            g_warning("[vm.start] VM '%s' overlay 롤백 detach 실패(dangling 가능): %s",
                      canonical_name, derr && derr->message ? derr->message : "unknown");
            g_clear_error(&derr);
        }
    }
                                                                       
                                                                 
                                                      
    if (virDomainDestroy(dom) != 0) {
        g_warning("[vm.start] VM '%s': fail-closed destroy 실패 — VM이 미배선 상태로 "
                  "실행 중일 수 있음, 수동 조치 필요", canonical_name);
    }

    g_propagate_error(error, lerr);
    g_free(overlay_ip); g_free(ep_name); g_free(subnet); g_free(gw_cidr);
    g_free(tap); g_free(mac); g_free(live_xml); g_free(tenant);
    return FALSE;
}

                                                                         
                                                                       
                                                                     
                                            
static gboolean
_reconcile_dpdk_vhost_for_start(virConnectPtr conn, virDomainPtr *dom_io,
                                const gchar *vm_name, gboolean active,
                                PcvDpdkPmdInput *pmd, const gchar *actor, GError **error)
{
    gchar *bridge = NULL;
    PcvDpdkMetaResult metadata = pcv_vm_dpdk_metadata_read(*dom_io, &bridge);
    if (metadata == PCV_DPDK_META_ABSENT)
        return TRUE;
    if (metadata != PCV_DPDK_META_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "DPDK metadata is invalid or unreadable for VM '%s'", vm_name);
        g_free(bridge);
        return FALSE;
    }

    char *domain_xml = virDomainGetXMLDesc(
        *dom_io, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    if (!domain_xml) {
        virErrorPtr vir_error = virGetLastError();
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "DPDK domain XML read failed for VM '%s': %s", vm_name,
                    vir_error ? vir_error->message : "unknown error");
        g_free(bridge);
        return FALSE;
    }

    PcvDpdkVhostSourceResult source =
        pcv_vm_dpdk_vhost_source_classify(domain_xml, vm_name);
    PcvDpdkVhostStartAction action =
        pcv_vm_dpdk_vhost_start_action(active, source);
    gboolean deferred = action == PCV_DPDK_VHOST_START_DEFER_LEGACY;
    if (action == PCV_DPDK_VHOST_START_INVALID) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "DPDK vhost source is missing, foreign, or ambiguous for VM '%s'",
                    vm_name);
        free(domain_xml);
        g_free(bridge);
        return FALSE;
    }

    if (action == PCV_DPDK_VHOST_START_MIGRATE_LEGACY) {
                                                                               
                                              
        GError *local_error = NULL;
        if (!pcv_dpdk_vhost_runtime_preflight(&local_error)) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "DPDK canonical runtime preflight failed: %s",
                        local_error ? local_error->message : "unknown error");
            g_clear_error(&local_error);
            free(domain_xml);
            g_free(bridge);
            return FALSE;
        }
        gchar *migrated_xml = pcv_vm_dpdk_vhost_migrate_legacy_xml(
            domain_xml, vm_name, &local_error);
        if (!migrated_xml) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        "DPDK legacy XML migration failed: %s",
                        local_error ? local_error->message : "unknown error");
            g_clear_error(&local_error);
            free(domain_xml);
            g_free(bridge);
            return FALSE;
        }

        virDomainPtr migrated_dom = virDomainDefineXML(conn, migrated_xml);
        g_free(migrated_xml);
        if (!migrated_dom) {
            virErrorPtr vir_error = virGetLastError();
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "DPDK legacy domain redefine failed for VM '%s': %s", vm_name,
                        vir_error ? vir_error->message : "unknown error");
            free(domain_xml);
            g_free(bridge);
            return FALSE;
        }
        virDomainFree(*dom_io);
        *dom_io = migrated_dom;
        free(domain_xml);
        domain_xml = virDomainGetXMLDesc(*dom_io, VIR_DOMAIN_XML_INACTIVE);

        gchar *post_bridge = NULL;
        PcvDpdkMetaResult post_metadata =
            pcv_vm_dpdk_metadata_read(*dom_io, &post_bridge);
        const gchar *post_name = virDomainGetName(*dom_io);
        gboolean postcondition = domain_xml && post_name &&
            g_strcmp0(post_name, vm_name) == 0 &&
            post_metadata == PCV_DPDK_META_OK &&
            g_strcmp0(post_bridge, bridge) == 0 &&
            pcv_vm_dpdk_vhost_source_classify(domain_xml, vm_name) ==
                PCV_DPDK_VHOST_SOURCE_CANONICAL;
        g_free(post_bridge);
        if (!postcondition) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        "DPDK canonical migration re-read postcondition failed for VM '%s'",
                        vm_name);
            free(domain_xml);
            g_free(bridge);
            return FALSE;
        }
                                                                       
                                                                   
                                                          
        g_message("[vm.start] VM '%s': DPDK vhost source migrated "
                  "(legacy -> canonical)", vm_name);
        pcv_audit_log(actor, "vm.dpdk_vhost.runtime", vm_name,
                      "migrated-legacy-to-canonical", 0, 0, "local");
    }

    PcvDpdkVhostEndpoint endpoint = deferred
        ? PCV_DPDK_VHOST_ENDPOINT_ACTIVE_LEGACY
        : PCV_DPDK_VHOST_ENDPOINT_CANONICAL;
    GError *dpdk_error = NULL;
    PcvDpdkPmdPlan plan = { 0 };
    if (pmd)
        pcv_dpdk_pmd_input_prepare(pmd, domain_xml);
    if (!pcv_dpdk_vm_port_ensure_endpoint(
            bridge, vm_name, endpoint, pmd, &plan, &dpdk_error)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "DPDK vhost port reconcile failed: %s",
                    dpdk_error ? dpdk_error->message : "unknown error");
        g_clear_error(&dpdk_error);
        pcv_dpdk_pmd_plan_clear(&plan);
        free(domain_xml);
        g_free(bridge);
        return FALSE;
    }
    pcv_dpdk_pmd_record_start(vm_name, &plan);
    gchar *pmd_detail = pcv_dpdk_pmd_audit_detail(&plan);
    if (pmd_detail) {
        g_message("[vm.start] VM '%s': DPDK vhost PMD %s", vm_name, pmd_detail);
        pcv_audit_log(actor, "vm.dpdk_vhost.pmd", vm_name, "ok", 0, 0, "local");
    }
    g_free(pmd_detail);
    pcv_dpdk_pmd_plan_clear(&plan);

    if (deferred) {
        g_warning("[vm.start] VM '%s': DPDK vhost migration deferred "
                  "(active source=legacy, endpoint=legacy)", vm_name);
        pcv_audit_log(actor, "vm.dpdk_vhost.runtime", vm_name,
                      "deferred-active-legacy", 0, 0, "local");
    }

    free(domain_xml);
    g_free(bridge);
    return TRUE;
}

                                                                   
typedef struct {
    virConnectPtr conn;
    const gchar *vm_name;
    const gchar *actor;                                                     
} InactiveDpdkPrepare;

                                                                        
                                                                   
static gboolean
_prepare_inactive_dpdk_for_start(virDomainPtr *domain_io, gpointer data, GError **error)
{
    InactiveDpdkPrepare *prepare = data;
    PcvDpdkPmdInput pmd = { .vm_numa = -1, .nq = 1 };
    gboolean ok = _reconcile_dpdk_vhost_for_start(
        prepare->conn, domain_io, prepare->vm_name, FALSE, &pmd, prepare->actor, error);
    pcv_dpdk_pmd_input_clear(&pmd);
    return ok;
}

                                                              
                                                               
                                                   
                                                    
                                                               
static gboolean
_wake_pm_suspended_for_start(virDomainPtr dom, GError **error)
{
    gint state, reason;
    if (virDomainGetState(dom, &state, &reason, 0) < 0) {
        virErrorPtr native_error = virGetLastError();
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to read VM state before wakeup: %s",
                    native_error ? native_error->message : "unknown error");
        return FALSE;
    }
    if (state != VIR_DOMAIN_PMSUSPENDED) {
        if (state == VIR_DOMAIN_RUNNING || state == VIR_DOMAIN_BLOCKED ||
            state == VIR_DOMAIN_PAUSED || state == VIR_DOMAIN_SHUTDOWN)
            return TRUE;
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "VM is no longer active before wakeup (state %d)", state);
        return FALSE;
    }

    if (virDomainPMWakeup(dom, 0) < 0) {
        virErrorPtr native_error = virGetLastError();
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to wake guest from suspension: %s",
                    native_error ? native_error->message : "unknown error");
        return FALSE;
    }

    const gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
    for (;;) {
        if (virDomainGetState(dom, &state, &reason, 0) < 0) {
            virErrorPtr native_error = virGetLastError();
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "Failed to confirm VM state after wakeup: %s",
                        native_error ? native_error->message : "unknown error");
            return FALSE;
        }
        if (state == VIR_DOMAIN_RUNNING) return TRUE;
        if (state != VIR_DOMAIN_PMSUSPENDED) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "VM left guest suspension without running (state %d)", state);
            return FALSE;
        }
        gint64 remaining = deadline - g_get_monotonic_time();
        if (remaining <= 0) {
            g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT,
                                "Guest wakeup timed out while VM remained pmsuspended");
            return FALSE;
        }
        g_usleep((gulong)MIN(remaining, 50 * G_TIME_SPAN_MILLISECOND));
    }
}

   
                          
                                   
  
                                                           
                                                                                  
                                                            
  
          
                  
                                                   
                                                                                     
                                                                       
                                           
                                          
                                                           
                                                                
                                                                     
  
                       
                                             
                                         
                                                                    
  
                                                         
   
static void vm_start_worker_thread(GTask *task, gpointer source_object, gpointer task_data, GCancellable *cancellable) {
    VmStartContext *ctx = (VmStartContext *)task_data;
    GError *error = NULL;
                                                                   
                                                     
                                                       
                                                
                               
    gchar *canonical_name = NULL;

                                 
    virConnectPtr conn = virt_conn_pool_acquire();
    if (!conn) {
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_NOT_CONNECTED, "Failed to connect to Libvirt daemon.");
        g_task_return_error(task, error);
        return;
    }

                                          
    virDomainPtr dom = pure_virt_get_domain(conn, ctx->vm_id);
    if (!dom) {
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Entity '%s' not found.", ctx->vm_id);
        goto cleanup_conn;
    }

                                                                
                                               
                                                         
                              
    canonical_name = g_strdup(virDomainGetName(dom));
    if (!pcv_validate_vm_name(canonical_name)) {
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Domain has an invalid canonical VM name");
        goto cleanup_dom;
    }

                                                                    
                                                                      
                             
    gint active_state = virDomainIsActive(dom);
    if (active_state < 0) {
        virErrorPtr vir_error = virGetLastError();
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to determine VM active state: %s",
                    vir_error ? vir_error->message : "unknown error");
        goto cleanup_dom;
    }
    gboolean domain_active = active_state == 1;

                                                                           
                                                            
                                                                         
                                                          
                                                          
                                                      
    if (domain_active) {
                                                                     
        if (!_reconcile_dpdk_vhost_for_start(
                conn, &dom, canonical_name, TRUE, NULL, pcv_drain_task_actor(task), &error))
            goto cleanup_dom;
        if (!_wake_pm_suspended_for_start(dom, &error))
            goto cleanup_dom;
        g_message("[vm.start] VM '%s': active start/wakeup completed", ctx->vm_id);
        virDomainFree(dom);
        virt_conn_pool_release(conn);
                                                          
        pcv_security_group_sync_vm(ctx->vm_id);
                                                                 
                                                           
                                                          
                                                           
                                                        
                                                   
        pcv_dpdk_pmd_cache_refresh();
        g_free(canonical_name);
        g_task_return_boolean(task, TRUE);
        return;
    }

                                              
      
                                                           
                                                         
                                                  
      
                                                              
                                                       
                                               
      
                                                         
                                                   
      
                                                        
       
    if (ctx->numa_node >= 0) {
        char *xml = virDomainGetXMLDesc(dom, VIR_DOMAIN_XML_INACTIVE);
        if (xml) {
                                                         
            if (!strstr(xml, "<numatune>")) {
                gchar *numatune_xml = g_strdup_printf(
                    "  <numatune>\n"
                    "    <memory mode='strict' nodeset='%d'/>\n"
                    "  </numatune>\n", ctx->numa_node);

                                                 
                char *end = strstr(xml, "</domain>");
                if (end) {
                                                                    
                                                                       
                                                                              
                    gchar *patched = g_strdup_printf("%.*s%s%s",
                        (gint)(end - xml), xml, numatune_xml, end);

                    virDomainPtr new_dom = virDomainDefineXML(conn, patched);
                    if (new_dom) {
                        virDomainFree(dom);
                        dom = new_dom;
                        g_message("[vm.start] NUMA memory binding applied: node %d for VM '%s'",
                                  ctx->numa_node, ctx->vm_id);
                    } else {
                        g_warning("[vm.start] Failed to apply numatune for VM '%s', continuing without",
                                  ctx->vm_id);
                    }
                    g_free(patched);
                }
                g_free(numatune_xml);
            }
            free(xml);                                                   
        }
    }

                                                                        
                                                      
                                                                 
                                                             
    InactiveDpdkPrepare prepare = { .conn = conn, .vm_name = canonical_name,
                                    .actor = pcv_drain_task_actor(task) };
    if (!pcv_vm_start_with_capacity(
            &dom, "/sys", _prepare_inactive_dpdk_for_start, &prepare, &error)) {
        goto cleanup_dom;
    }

      
                          
      
                                                                  
                                                                          
                                            
      
                                                              
                                                           
                                             
      
                                                    
                                          
       
    int maplen = VIR_CPU_MAPLEN(MAX_PHYSICAL_CPUS);
    if (ctx->allocated_cpus) {
        for (guint i = 0; i < ctx->allocated_cpus->len; i++) {
            guint pcpu_id = g_array_index(ctx->allocated_cpus, guint, i);
            unsigned char *cpumap = g_malloc0(maplen);                    
            VIR_USE_CPU(cpumap, pcpu_id);                         

                                                                   
            if (virDomainPinVcpuFlags(dom, i, cpumap, maplen, VIR_DOMAIN_AFFECT_LIVE) < 0) {
                g_warning("Failed to pin vCPU %u to pCPU %u. Continuing...", i, pcpu_id);
            }
            g_free(cpumap);
        }
    }

      
                               
      
                                                       
                                        
                                   
      
                                           
                                           
       
                                                         
                                                      
                                  
    if (ctx->bridge_name && strlen(ctx->bridge_name) > 0) {
        GString *net_xml = g_string_new("<interface type='bridge'>\n");
        g_string_append_printf(net_xml, "  <source bridge='%s'/>\n", ctx->bridge_name);
        g_string_append(net_xml, "  <model type='virtio'/>\n");
                          
                                                                   
                                                                   
                                                                    
                                                              
                                          
          
                         
                                                            
                                                         
                                                                     
        g_string_append_printf(net_xml,
            "  <driver name='vhost' queues='%u' rx_queue_size='1024' tx_queue_size='256'/>\n",
            ctx->allocated_cpus ? ctx->allocated_cpus->len : 1);
                                                                   
        gint bridge_mtu = pcv_bridge_mtu_read(ctx->bridge_name, NULL);
        if (bridge_mtu > 0)
            g_string_append_printf(net_xml, "  <mtu size='%d'/>\n", bridge_mtu);
        gchar *uplink_mode = NULL;
        GError *uplink_error = NULL;
        if (!pcv_network_bridge_uplink_mode(
                ctx->bridge_name, &uplink_mode, &uplink_error)) {
            g_warning("[vm.start] uplink mode lookup failed for %s: %s",
                      ctx->bridge_name,
                      uplink_error ? uplink_error->message : "unknown");
            g_clear_error(&uplink_error);
            uplink_mode = g_strdup("shared");
        }
        if (g_strcmp0(uplink_mode, "shared") == 0)
            g_string_append(net_xml, "  <filterref filter='no-mac-spoofing'/>\n");
        g_free(uplink_mode);
        g_string_append(net_xml, "</interface>");

        if (virDomainAttachDeviceFlags(dom, net_xml->str, VIR_DOMAIN_AFFECT_LIVE) < 0) {
            virErrorPtr err = virGetLastError();
            g_set_error(&error, G_IO_ERROR, G_IO_ERROR_FAILED, "Network hotplug failed: %s", err ? err->message : "Unknown");
                                                                      
            if (virDomainDestroy(dom) != 0) {
                g_warning("[vm.start] VM '%s': fail-closed destroy 실패 — VM이 미배선 상태로 "
                          "실행 중일 수 있음, 수동 조치 필요", ctx->vm_id);
            }
            g_string_free(net_xml, TRUE);
            goto cleanup_dom;
        }
        g_string_free(net_xml, TRUE);
    }

                                                                  
                                                              
                                                                 
                                                                  
                                                              
                                                     
                                                
    if (!_orchestrate_tenant_overlay(ctx, dom, canonical_name, &error)) {
                                                               
        goto cleanup_dom;
    }

                              
                                                                   
                                                                 
                                                      
                                                                
                                                                      
                                                             
                                                              
                                                                 
                                                       
                                                              
                                                               
                                                   
                                                   
                          
    {
        gchar *qos_tenant = NULL, *qos_iface = NULL;
        PcvQosSla qos_sla;
        if (pcv_vm_qos_derive_context(dom, canonical_name, &qos_tenant, &qos_iface, &qos_sla)) {
            GError *qerr = NULL;
            if (pcv_qos_apply_vm(qos_iface, &qos_sla, &qerr)) {
                                                               
                                                             
                                                             
                GError *serr = NULL;
                if (!pcv_qos_ids_save(PCV_QOS_IDS_PATH, &serr)) {
                    g_warning("[vm.start] VM '%s': qos_ids.json 저장 실패(WARN — 다음 재시작까지 "
                              "영향 없음): %s", canonical_name, serr ? serr->message : "unknown");
                    g_clear_error(&serr);
                }
            } else {
                g_warning("[vm.start] VM '%s': QoS 적용 실패(WARN, VM 은 계속 실행 — "
                          "reconcile 은 누락 클래스만 재생성, 복구는 vm 재시작 또는 "
                          "qos.vm.set 재적용): %s", canonical_name,
                          qerr ? qerr->message : "unknown");
                g_clear_error(&qerr);
            }
        }
        g_free(qos_tenant);
        g_free(qos_iface);
    }

cleanup_dom:
    if (dom) virDomainFree(dom);
cleanup_conn:
    if (conn) virt_conn_pool_release(conn);

    if (error) {
        g_task_return_error(task, error);
    } else {
                                                                  
                                                                    
                                
        pcv_security_group_sync_vm(ctx->vm_id);
        pcv_dpdk_pmd_cache_refresh();
        g_task_return_boolean(task, TRUE);
    }
    g_free(canonical_name);
}

   
                     
                                     
  
                                                       
                                                        
                                                   
  
                          
                                                               
                                                        
  
              
                                               
                                                       
                                              
   
static void vm_start_callback(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    GTask *task = G_TASK(res);
    VmStartContext *ctx = (VmStartContext *)user_data;
    GError *error = NULL;

    gboolean success = g_task_propagate_boolean(task, &error);
    g_clear_pointer(&ctx->lock, pcv_vm_lock_release);                              

      
                                    
                                       
                                               
       
                                     
                                                                         
                                                         
    gint64 worker_dur_ms = (g_get_monotonic_time() - ctx->worker_start_us) / 1000;
    pcv_audit_log(pcv_drain_task_actor(res), "vm.start", ctx->vm_id,
                  success ? "ok" : "fail",
                  success ? 0 : PURE_RPC_ERR_ZFS_OPERATION, worker_dur_ms, "local");

                                                              
    {
        gchar *job_id = g_strdup_printf("vm.start:%s", ctx->vm_id);
        pcv_ws_broadcast_job_complete_scoped(job_id, "vm.start",
                                       success ? "ok" : "fail",
                                       (success || !error) ? NULL : error->message, pcv_drain_task_actor(res), pcv_drain_task_actor_tenant(res));
        g_free(job_id);
    }

    if (!success) {
                                            
                                                                                    
                                                                        
                                                                   
                                                                  
        if (ctx->allocated_cpus)
            cpu_allocator_free_vm_cores(global_allocator, ctx->alloc_key);
        g_warning("[vm.start] async worker failed for '%s' (origin=%s): %s",
                  ctx->vm_id, ctx->origin, error ? error->message : "unknown");
    } else {
        g_message("[vm.start] VM '%s' started successfully (async, origin=%s)", ctx->vm_id, ctx->origin);
    }
                                                                              
    if (ctx->done)
        ctx->done(ctx->vm_id, success, error, ctx->done_data);
    if (error) g_error_free(error);
}

void pcv_vm_start_report_rejected(const gchar *vm_id, const gchar *origin, const gchar *reason, const gchar *actor)
{
    const gchar *why = (reason && *reason) ? reason : "start rejected";
    pcv_audit_log(actor, "vm.start", vm_id, "fail", PURE_RPC_ERR_ZFS_OPERATION, 0, "local");
    gchar *job_id = g_strdup_printf("vm.start:%s", vm_id);
    pcv_ws_broadcast_job_complete_scoped(job_id, "vm.start", "fail", why, actor, (actor && g_strcmp0(actor, pcv_rpc_completion_actor()) == 0) ? pcv_rpc_completion_actor_tenant() : NULL);             
    g_free(job_id);
    g_warning("[vm.start] submit rejected for '%s' (origin=%s): %s", vm_id, origin ? origin : "vm.start", why);
}

   
                     
                                                                    
  
                                                                     
                                                  
  
                                                                                 
                                                                           
                                                              
  
                                                                            
                                                                               
                                                                                     
                                                 
                                                                                    
                                                                                    
                                                                                        
                                                                                  
                                                                                                         
                                                                                      
                                                             
                                                                                          
   
static PcvVmStartSubmit _vm_start_prepare(const PcvVmStartRequest *req, PcvVmStartDoneFn done,
                                           gpointer user_data, GTask **task_out, gchar **err_msg,
                                           gint *reject_code, gboolean *lock_busy)
{
    *task_out = NULL;
    if (!req || !req->vm_id) {
        if (err_msg) *err_msg = g_strdup("Invalid params");
        return PCV_VM_START_REJECTED;
    }
    const gchar *vm_id = req->vm_id;
    const gchar *origin = req->origin ? req->origin : "vm.start";
    guint numa_node = req->numa_node;
    guint vcpu_count = req->vcpu_count;                                                             

      
                                              
                                             
                                                              
       
                                                          
                                                              
                                                                                            
    PcvVmLock *op_lock = pcv_vm_lock_acquire_ex(vm_id, VM_OP_STARTING, err_msg, lock_busy);
    if (!op_lock)
        return PCV_VM_START_REJECTED;
    g_message("[vm.start] submit '%s' (origin=%s)", vm_id, origin);

      
                                     
      
                                  
                                              
                                                   
                                     
      
                                                
                                             
       
                                                                                   
                                                                         
                                     
                             
                                                                                
                                                                 
                                                                        
                                                                         
                                                                        
                                                                  
                                                                   
                                                                 
                                                                                   
                                                                                  
                                                                                                     
                                                                           
                                                                
                                                               
                                                    
    gchar *alloc_key = g_strdup(vm_id);                                                    
    gboolean already_active = FALSE, skip_alloc = TRUE, precheck_failed = FALSE;
    guint domain_vcpus = 0;                                                                       
    {
        virConnectPtr pc_conn = virt_conn_pool_acquire();
        if (pc_conn) {
            virDomainPtr pdom = pure_virt_get_domain(pc_conn, vm_id);
            if (pdom) {
                const char *cn = virDomainGetName(pdom);                           
                if (cn && *cn) { g_free(alloc_key); alloc_key = g_strdup(cn); }
                                                                                                               
                virDomainInfo info;
                if (virDomainGetInfo(pdom, &info) < 0) {
                    precheck_failed = TRUE;
                } else {
                    gboolean active = pcv_vm_start_info_active(info.state);
                    already_active = active;
                    skip_alloc = active;
                    domain_vcpus = info.nrVirtCpu;
                }
                virDomainFree(pdom);
            } else if (virGetLastErrorCode() == VIR_ERR_NO_DOMAIN) {
                skip_alloc = TRUE;                                           
            } else {
                precheck_failed = TRUE;
            }
            virt_conn_pool_release(pc_conn);
        } else {
            precheck_failed = TRUE;
        }
    }

                                                                             
    if (precheck_failed) {
        g_free(alloc_key);
        pcv_vm_lock_release(op_lock);
        if (err_msg) *err_msg = g_strdup("Hypervisor connection pool exhausted");
        return PCV_VM_START_REJECTED;
    }

                                                                                        
                                                                                                       
                                                                                      
                                                    
                                                                                        
                                                                    
                                                                                     
                                                                                 
                                                    
                                                                              
    if (vcpu_count > 0 && domain_vcpus > 0 && vcpu_count > domain_vcpus) {
        g_free(alloc_key);
        pcv_vm_lock_release(op_lock);
        if (err_msg) *err_msg = g_strdup_printf("Invalid vcpu_count: %u exceeds the %u vCPUs of this VM", vcpu_count, domain_vcpus);
        if (reject_code) *reject_code = PURE_RPC_ERR_INVALID_PARAMS;
        return PCV_VM_START_REJECTED;
    }

                                                            
                                                          
                                                                       
    if (req->skip_if_active && already_active) {
        g_message("[vm.start] '%s' already active — skip (origin=%s)", alloc_key, origin);
        g_free(alloc_key);
        pcv_vm_lock_release(op_lock);
        return PCV_VM_START_ALREADY_ACTIVE;
    }

    GArray *allocated_cpus = NULL;
    gint actual_numa_node = -1;
                                                                                              
                                                                             
                                                      
    guint pin_count = pcv_vm_start_pin_count(vcpu_count, domain_vcpus);
    const gchar *pin_source = vcpu_count > 0 ? "requested vcpu_count" : "domain vCPUs";
    if (already_active) {
                                                             
                                                                 
        g_message("[vm.start] VM '%s': already active — CPU 할당 선-스킵(F2: 멱등, 유령 할당 방지)", alloc_key);
    } else if (!skip_alloc) {

        static gint pmd_unknown_warned;
        PcvPmdCacheState pmd_state = PCV_PMD_CACHE_UNKNOWN;
        g_autoptr(GArray) pmd_cores = pcv_dpdk_pmd_cache_snapshot(&pmd_state);
        if (pmd_state == PCV_PMD_CACHE_UNKNOWN && pcv_dpdk_is_available() &&
            g_atomic_int_compare_and_exchange(&pmd_unknown_warned, 0, 1))
            g_warning("[vm.start] PMD core cache unknown (pmd-cache-unknown) — CPU allocation does not exclude PMD cores yet");
        if (!cpu_allocator_allocate_exclusive_ex(global_allocator, alloc_key, numa_node, pin_count, pmd_cores,
                                                 &allocated_cpus, &actual_numa_node)) {
            g_warning("[vm.start] No isolated cores for '%s' (need %u, %s), starting without CPU pinning",
                      alloc_key, pin_count, pin_source);
            allocated_cpus = NULL;               
            actual_numa_node = -1;                   
        } else if (vcpu_count > 0 && vcpu_count < domain_vcpus) {
            g_warning("[vm.start] '%s': vcpu_count=%u pins %u of %u vCPUs; the rest run unpinned",
                      alloc_key, vcpu_count, vcpu_count, domain_vcpus);
        }
    }

                                    
    VmStartContext *ctx = g_new0(VmStartContext, 1);
    ctx->vm_id = g_strdup(vm_id);
    ctx->alloc_key = alloc_key;                                                            
    ctx->bridge_name = g_strdup(req->bridge_name ? req->bridge_name : "");
    ctx->allocated_cpus = allocated_cpus;                               
    ctx->numa_node = actual_numa_node;                           
    ctx->origin = g_strdup(origin);
    ctx->done = done;
    ctx->done_data = user_data;
    ctx->worker_start_us = g_get_monotonic_time();                               
    ctx->lock = op_lock;                                                  

                                                                           
    GTask *task = pcv_drain_task_new(NULL, NULL, vm_start_callback, ctx);
    if (req->actor)                                                                         
        pcv_drain_task_set_actor(task, req->actor);
    g_task_set_task_data(task, ctx, (GDestroyNotify)free_vm_start_context);
    *task_out = task;
    return PCV_VM_START_SUBMITTED;
}

PcvVmStartSubmit pcv_vm_start_submit_ex(const PcvVmStartRequest *req, PcvVmStartDoneFn done,
                                        gpointer user_data, gchar **err_msg, gboolean *lock_busy)
{
    GTask *task = NULL;
    if (lock_busy) *lock_busy = FALSE;
    PcvVmStartSubmit r = _vm_start_prepare(req, done, user_data, &task, err_msg, NULL, lock_busy);
    if (r != PCV_VM_START_SUBMITTED)
        return r;
                                                 
    g_task_run_in_thread(task, vm_start_worker_thread);
    g_object_unref(task);                                     
    return PCV_VM_START_SUBMITTED;
}

                                                                    
                                                  
PcvVmStartSubmit pcv_vm_start_submit(const PcvVmStartRequest *req, PcvVmStartDoneFn done,
                                     gpointer user_data, gchar **err_msg)
{
    return pcv_vm_start_submit_ex(req, done, user_data, err_msg, NULL);
}

   
                           
                                      
                                              
  
                                                            
                                                            
                                   
  
                                      
               
                                                                           
                                                                   
                                                        
                                                      
                                                                 
  
        
                                      
                                     
                                                         
                                        
  
                                                              
                                                                        
                                                             
                                                                  
                                                 
   
void handle_vm_start_request(JsonObject *params, const gchar *rpc_id, UdsServer *server, GSocketConnection *connection) {
                            
    if (!params || !json_object_has_member(params, "vm_id")) {
        gchar *err_resp = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_INVALID_PARAMS, "Invalid params");
        pure_uds_server_send_response(server, connection, err_resp);
        g_free(err_resp);
        return;
    }
                                                                                                 
                                                  
                                                                 
    guint vcpu_count = 0;
    JsonNode *vcpu_node = json_object_get_member(params, "vcpu_count");
    if (vcpu_node && JSON_NODE_HOLDS_VALUE(vcpu_node) && json_node_get_value_type(vcpu_node) == G_TYPE_INT64) {
        gint64 requested = json_node_get_int(vcpu_node);
        if (requested >= 1 && requested <= (gint64)G_MAXUINT)
            vcpu_count = (guint)requested;
    }

    JsonNode *bridge_node = json_object_get_member(params, "bridge_name");
    const gchar *bridge_name = !bridge_node ? ""
        : (JSON_NODE_HOLDS_VALUE(bridge_node) && json_node_get_value_type(bridge_node) == G_TYPE_STRING)
            ? json_node_get_string(bridge_node) : NULL;
    if (!bridge_name || (*bridge_name && !pcv_validate_bridge_name(bridge_name))) {
        gchar *err_resp = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_INVALID_PARAMS, "Invalid bridge name");
        pure_uds_server_send_response(server, connection, err_resp); g_free(err_resp); return;
    }
    if (*bridge_name && pcv_vpc_bridge_is_managed(bridge_name)) {
        gchar *err_resp = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_CONFLICT,
            "VPC-managed NICs must be attached through vpc.attachment.create");
        pure_uds_server_send_response(server, connection, err_resp); g_free(err_resp); return;
    }
    if (*bridge_name && !pcv_res_gate(params, connection, "vm.start", "bridge_name", PCV_RES_BRIDGE, bridge_name,
                                      NULL, NULL, rpc_id, server)) return;
    PcvVmStartRequest req = {
        .vm_id = json_object_get_string_member(params, "vm_id"),
        .numa_node = json_object_has_member(params, "numa_node") ? json_object_get_int_member(params, "numa_node") : 0,
        .vcpu_count = vcpu_count,
        .bridge_name = bridge_name,
        .origin = "vm.start",
    };
                                                              
                                                      
    if (json_object_has_member(params, "tenant")) {
        g_warning("[vm.start] VM '%s': params 'tenant' 는 무시된다 — tenant-overlay 조인은 "
                  "vm.create network_mode/tenant(도메인 메타데이터)가 유일 소스", req.vm_id);
    }
    gchar *err_msg = NULL;
    GTask *task = NULL;
    gint reject_code = PURE_RPC_ERR_ZFS_OPERATION;                                              
    if (_vm_start_prepare(&req, NULL, NULL, &task, &err_msg, &reject_code, NULL) != PCV_VM_START_SUBMITTED) {
        gchar *err_resp = pure_rpc_build_error_response(rpc_id, reject_code, err_msg);
        pure_uds_server_send_response(server, connection, err_resp);
        g_free(err_resp);
        g_free(err_msg);
        return;
    }
      
                                                                    
      
                                                                   
                                                         
      
                                                    
       
                                                             
                                                       
                                                            
    JsonNode *acc_node = json_node_new(JSON_NODE_VALUE);
    json_node_set_string(acc_node, "accepted");
    gchar *acc_resp = pure_rpc_build_success_response(rpc_id, acc_node);
    pure_uds_server_send_response(server, connection, acc_resp);                
    g_free(acc_resp);

                                                 
    g_task_run_in_thread(task, vm_start_worker_thread);
    g_object_unref(task);                                     
}
