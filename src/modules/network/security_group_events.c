   
                                
                                                         
  
                           
                                                   
                                                               
                                                                                
                                                  
  
                                                
   
#include <glib.h>
#include <json-glib/json-glib.h>
#include "../../utils/pcv_log.h"
#include "../security/security_event.h"
#include "../security/security_store.h"
#include "security_group.h"
#include "security_group_events.h"

                                                                                     
                                                                                  
                                                    
#define SG_RECOVERY_ACTION "fix nft error; periodic SG resync reloads, else restart daemon"
#define SG_RECOVERY_ACTION_DB "fix SG DB, then restart daemon (SG state not loaded)"

                                                                
                                   
                                                         
static void
_sg_set_evidence(gchar *dst, gsize dstsz, const gchar *ejstr)
{
    pcv_security_event_set_evidence(dst, dstsz, ejstr);                           
}

                                                        
                                                              
                                                                    
                                                                         
                                           
                                                     
                                                
                                                          
void
pcv_sg_emit_restore_failure_event(gint group_count, const GError *err)
{
    (void)pcv_security_store_ensure_open();                                     

    PcvSecurityEvent ev = {0};                               
    ev.timestamp   = g_get_real_time() / G_USEC_PER_SEC;
    ev.source      = PCV_SECURITY_SOURCE_PCV_AUDIT;
    ev.type        = PCV_SECURITY_EVENT_AUDIT_PATTERN;
    ev.severity    = PCV_SECURITY_SEVERITY_CRIT;
    ev.confidence  = 100;
    ev.target_kind = PCV_SECURITY_TARGET_HOST;
    ev.status      = PCV_SECURITY_STATUS_OPEN;
    g_strlcpy(ev.target, "host", sizeof(ev.target));
    g_snprintf(ev.summary, sizeof(ev.summary),
               "security group nft 테이블 복원 실패 — 바인딩된 %d개 그룹의 VM 이 부팅 시 미필터 상태",
               group_count);
    g_strlcpy(ev.recommended_action, SG_RECOVERY_ACTION, sizeof(ev.recommended_action));
    JsonObject *ej = json_object_new();
    json_object_set_string_member(ej, "error",
        (err && err->message) ? err->message : "unknown");
    JsonNode *ejroot = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(ejroot, ej);
    gchar *ejstr = json_to_string(ejroot, FALSE);
    _sg_set_evidence(ev.evidence_json, sizeof ev.evidence_json, ejstr);
    g_free(ejstr);
    json_node_free(ejroot);
    pcv_security_event_make_id(&ev, "sg");
    GError *serr = nullptr;
    if (!pcv_security_store_insert_event(&ev, &serr)) {
        PCV_LOG_WARN("SG", "restore security_event 기록 실패: %s",
                     serr ? serr->message : "unknown");
        g_clear_error(&serr);
    }
}

                                                         
                                                      
void
pcv_sg_emit_sync_failure_event(const gchar *vm, const GError *err)
{
    PcvSecurityEvent ev = {0};                               
    ev.timestamp   = g_get_real_time() / G_USEC_PER_SEC;
    ev.source      = PCV_SECURITY_SOURCE_PCV_AUDIT;
    ev.type        = PCV_SECURITY_EVENT_AUDIT_PATTERN;
    ev.severity    = PCV_SECURITY_SEVERITY_CRIT;
    ev.confidence  = 100;
    ev.target_kind = PCV_SECURITY_TARGET_VM;
    ev.status      = PCV_SECURITY_STATUS_OPEN;
    g_strlcpy(ev.target, vm, sizeof(ev.target));
    g_snprintf(ev.summary, sizeof(ev.summary),
               "security group dispatch sync failed for VM '%s' (SG 미적용 상태)", vm);
    g_strlcpy(ev.recommended_action,
              pcv_security_group_state_unknown() ? SG_RECOVERY_ACTION_DB : SG_RECOVERY_ACTION,
              sizeof(ev.recommended_action));
    JsonObject *ej = json_object_new();
    json_object_set_string_member(ej, "error",
        (err && err->message) ? err->message : "unknown");
    JsonNode *ejroot = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(ejroot, ej);
    gchar *ejstr = json_to_string(ejroot, FALSE);
    _sg_set_evidence(ev.evidence_json, sizeof ev.evidence_json, ejstr);
    g_free(ejstr);
    json_node_free(ejroot);
    pcv_security_event_make_id(&ev, "sg");
    GError *serr = nullptr;
    if (!pcv_security_store_insert_event(&ev, &serr)) {
        PCV_LOG_WARN("SG", "security_event 기록 실패: %s",
                     serr ? serr->message : "unknown");
        g_clear_error(&serr);
    }
}
