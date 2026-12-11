   
                                                                          
  
                           
                                                   
                                                    
                                        
  
                                                       
                                               
                                                   
                                                    
                                     
  
                                                                 
                                                          
                                                      
                                                                            
                                                                                 
                                                                      
                                                                              
                                                                       
                                                                         
                                                                               
                 
                                                           
                                                               
                                                                    
                                                                       
                                                                       
                                                       
                                                              
                                     
                                                          
                      
                                                                       
                                                          
                                                               
                                                         
   
#include "ovn_manager.h"

#include <string.h>

#include "../../utils/pcv_config.h"
#include "utils/pcv_log.h"
#include "utils/pcv_spawn.h"

#define OVN_LOG_DOM "ovn_single"

typedef enum { PCV_OVN_KEY_WRITE, PCV_OVN_KEY_SAME, PCV_OVN_KEY_REJECT } PcvOvnKeyAction;

  
                                    
  
            
                                            
                                                  
                                                            
  
           
                                                        
                                           
                                                         
                                              
                    
   
                                                    
                                                               
                                                                          
static PcvOvnShellFn g_test_shell_fn = NULL;

                                                                                        
void
pcv_ovn_single_set_shell_fn_for_test(PcvOvnShellFn fn)
{
    g_test_shell_fn = fn;
}

static gboolean
pcv_ovn_single_run_shell(const gchar *cmd, gchar **out, GError **error)
{
    if (g_test_shell_fn)                                              
        return g_test_shell_fn(cmd, out, error);
    const gchar *argv[] = {"/bin/sh", "-c", cmd, NULL};                            
    gchar *std_err = NULL;
    gboolean ok = pcv_spawn_sync(argv, out, &std_err, error);
    if (!ok && std_err)
        PCV_LOG_WARN(OVN_LOG_DOM, "cmd failed: %s → %s", cmd, std_err);
    g_free(std_err);
    return ok;
}

   
                                                                     
                                                    
                                            
                                                          
                                               
   
static gboolean
pcv_ovn_single_get_encap_ip(gchar **ip_out, GError **error)
{
    const gchar *configured = pcv_config_get_string("ovn", "encap_ip", "");
    if (configured && *configured) {                                     
        *ip_out = g_strdup(configured);
        return TRUE;
    }

    gchar *out = NULL;
                                                           
                                                         
    gboolean ok = pcv_ovn_single_run_shell(
        "ip route get 1.1.1.1 | sed -n 's/.* src \\([^ ]*\\).*/\\1/p' | head -n1",
        &out, error);
    if (!ok)
        return FALSE;

    g_strstrip(out);                                       
    if (!out || !*out) {                                                   
        g_free(out);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to derive OVN encap IP from host routing table");
        return FALSE;
    }

    *ip_out = out;                                                  
    return TRUE;
}

   
                                                    
                                                                         
   
static gboolean
pcv_ovn_single_get_hostname(gchar **host_out, GError **error)
{
    gchar *out = NULL;
    if (!pcv_ovn_single_run_shell("hostname", &out, error))
        return FALSE;

    g_strstrip(out);
    if (!out || !*out) {                                          
        g_free(out);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to resolve host name");
        return FALSE;
    }

    *host_out = out;
    return TRUE;
}

   
                                                                        
                                               
                                                       
                                                      
                                                                            
  
                                                     
                      
   
static gboolean
pcv_ovn_single_get_desired_system_id(gchar **id_out, GError **error)
{
    gchar *host = NULL;
    if (!pcv_ovn_single_get_hostname(&host, error))
        return FALSE;

                                                                       
                                                                       
    gchar *cmd = g_strdup_printf(
        "ovn-sbctl --format=csv --data=bare --no-heading --columns=name,hostname list Chassis "
        "| awk -F, '$2 == \"%s\" {print $1; exit}'",
        host);
    gchar *out = NULL;
    if (!pcv_ovn_single_run_shell(cmd, &out, error)) {
        g_free(cmd);
        g_free(host);
        return FALSE;
    }
    g_free(cmd);

    g_strstrip(out);
    if (out && *out) {                                                        
        *id_out = out;
        g_free(host);
        return TRUE;
    }
    g_free(out);

                                                            
    gchar *current = NULL;
    if (!pcv_ovn_single_run_shell(
            "ovs-vsctl --if-exists get Open_vSwitch . external_ids:system-id "
            "| tr -d '\"[] '",
            &current, error)) {
        g_free(host);
        return FALSE;
    }

    g_strstrip(current);
    if (current && *current) {                                                  
        *id_out = current;
        g_free(host);
        return TRUE;
    }
    g_free(current);

    *id_out = host;                                                                  
    return TRUE;
}

   
                                                                             
                                                        
                                                                                       
                                                       
   
static gboolean
pcv_ovn_single_get_controller_ctl(gchar **ctl_out, GError **error)
{
    gchar *pid = NULL;
    gsize len = 0;

                                                              
    if (!g_file_get_contents("/var/run/ovn/ovn-controller.pid", &pid, &len, error))
        return FALSE;

    g_strstrip(pid);
    if (!pid || !*pid) {                                                 
        g_free(pid);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "ovn-controller.pid is empty");
        return FALSE;
    }

                                                   
    *ctl_out = g_strdup_printf("/var/run/ovn/ovn-controller.%s.ctl", pid);
    g_free(pid);
    return TRUE;
}

                                                                       
#define PCV_OVN_KEY_COUNT 4

                                                                                      
static gchar *
pcv_ovn_key_normalize(const gchar *raw)
{
    gchar *v = g_strdup(raw ? raw : "");
    g_strstrip(v);
    gsize n = strlen(v);
    if (n >= 2 && v[0] == '"' && v[n - 1] == '"') {
        v[n - 1] = '\0';
        memmove(v, v + 1, n - 1);
    }
    g_strstrip(v);
    return v;
}

                                                                         
                                                             
static PcvOvnKeyAction
pcv_ovn_key_decide(const gchar *cur, const gchar *want)
{
    if (!cur || !*cur || g_strcmp0(cur, "[]") == 0)
        return PCV_OVN_KEY_WRITE;
    return g_strcmp0(cur, want) == 0 ? PCV_OVN_KEY_SAME : PCV_OVN_KEY_REJECT;
}

   
                                                                         
                                                    
                                                 
                                                                
  
                                                                      
                                                                             
                                                                                  
                                           
   
gboolean
pcv_ovn_single_prepare_local(GError **error)
{
    if (!g_test_shell_fn && !pcv_ovn_is_available()) {                                           
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                    "OVN is unavailable");
        return FALSE;
    }

    gchar *encap_ip = NULL;
    if (!pcv_ovn_single_get_encap_ip(&encap_ip, error))                         
        return FALSE;

    gchar *system_id = NULL;
    if (!pcv_ovn_single_get_desired_system_id(&system_id, error)) {
        g_free(encap_ip);                                              
        return FALSE;
    }

    const gchar *encap_type = pcv_config_get_string("ovn", "encap_type", "geneve");                 
                                                                                 
                                                                        
    const gchar *key_names[PCV_OVN_KEY_COUNT] = { "ovn-remote", "system-id", "ovn-encap-type", "ovn-encap-ip" };
    const gchar *key_wants[PCV_OVN_KEY_COUNT] = { "unix:/var/run/ovn/ovnsb_db.sock", system_id, encap_type, encap_ip };
    gchar *key_cur[PCV_OVN_KEY_COUNT] = { NULL, NULL, NULL, NULL };
    PcvOvnKeyAction key_act[PCV_OVN_KEY_COUNT] = { PCV_OVN_KEY_SAME, PCV_OVN_KEY_SAME, PCV_OVN_KEY_SAME, PCV_OVN_KEY_SAME };
    gboolean ok = TRUE;
    gboolean any_write = FALSE;
    for (guint i = 0; i < PCV_OVN_KEY_COUNT && ok; i++) {
        gchar *cmd_get = g_strdup_printf(
            "ovs-vsctl --if-exists get Open_vSwitch . external_ids:%s", key_names[i]);
        gchar *raw = NULL;
        ok = pcv_ovn_single_run_shell(cmd_get, &raw, error);
        g_free(cmd_get);
        if (!ok) { g_free(raw); break; }                                            
        key_cur[i] = pcv_ovn_key_normalize(raw);
        g_free(raw);
        key_act[i] = pcv_ovn_key_decide(key_cur[i], key_wants[i]);
        if (key_act[i] == PCV_OVN_KEY_WRITE) any_write = TRUE;
    }
    gboolean rejected = FALSE;
    for (guint i = 0; ok && i < PCV_OVN_KEY_COUNT; i++) {                                                       
        if (key_act[i] != PCV_OVN_KEY_REJECT) continue;
        PCV_LOG_WARN(OVN_LOG_DOM,
                     "OVS external_ids:%s already has a different value (current=%s wanted=%s) — not overwritten; OVN local prepare skipped",
                     key_names[i], key_cur[i], key_wants[i]);
        if (!rejected) {                                         
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_EXISTS,
                        "OVS external_ids:%s has a different value; not overwritten", key_names[i]);
            rejected = TRUE;
        }
    }
    if (rejected) ok = FALSE;
    for (guint i = 0; ok && i < PCV_OVN_KEY_COUNT; i++) {
        if (key_act[i] != PCV_OVN_KEY_WRITE) continue;
        gchar *cmd_set = g_strdup_printf(
            "ovs-vsctl set Open_vSwitch . external_ids:%s=%s", key_names[i], key_wants[i]);
        ok = pcv_ovn_single_run_shell(cmd_set, NULL, error);
        g_free(cmd_set);                                           
    }
    if (ok && any_write)                                                            
        ok = pcv_ovn_single_run_shell("systemctl restart ovn-controller", NULL, error);
    for (guint i = 0; i < PCV_OVN_KEY_COUNT; i++)
        g_free(key_cur[i]);

                                                          
    gchar *ctl_path = NULL;
    if (ok && any_write && pcv_ovn_single_get_controller_ctl(&ctl_path, error)) {
        gchar *cmd_vlog = g_strdup_printf(
            "ovn-appctl -t %s vlog/set file:err", ctl_path);
        if (!pcv_ovn_single_run_shell(cmd_vlog, NULL, error)) {
                                                              
            PCV_LOG_WARN(OVN_LOG_DOM,
                         "ovn-controller file log level change skipped: %s",
                         (*error && (*error)->message) ? (*error)->message : "unknown error");
            g_clear_error(error);
        }
        g_free(cmd_vlog);
    } else if (ok && any_write) {
                                                               
        PCV_LOG_WARN(OVN_LOG_DOM,
                     "ovn-controller ctl socket path unavailable; file log containment skipped");
        g_clear_error(error);
    }

    if (ok) {
        PCV_LOG_INFO(OVN_LOG_DOM,
                     "Single Edge OVN local controller prepared (system-id=%s encap=%s ip=%s, %s)",
                     system_id, encap_type, encap_ip,
                     any_write ? "keys written, controller restarted" : "keys already set, no restart");
    }

                                                               
    g_free(ctl_path);
    g_free(system_id);
    g_free(encap_ip);
    return ok;
}
