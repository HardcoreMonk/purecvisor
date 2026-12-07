   
                    
                                                                    
  
                           
                                                                         
                                                                                            
                                                                              
                                                                       
                                                                             
                                                                                    
                                                                               
                                                                       
                                                                         
                                                                             
                                                                                  
   
#include "nm_uplink.h"

#include "utils/pcv_log.h"
#include "utils/pcv_spawn.h"
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <errno.h>
#include <string.h>

#define NM_LOG_DOM "network"
#define NM_DEFAULT_ROOT "/etc/NetworkManager"
                                   
#define NM_SHOW_MAX 48
                                               
#define NM_WHY_UNREAD "NetworkManager state could not be read"

                                                                     
struct PcvNmView {
    gint     root_errno;                                                         
    gchar   *unit_enabled;                            
    gchar   *unit_active;                            
    gchar   *general;                                  
    gchar   *devices;                                            
    gboolean stopped;                                   
    gint64   deadline_us;                         
};

                                                                 
                                                      
static gchar *
_nm_show(const gchar *raw)
{
    gchar *s = g_strndup(raw ? raw : "", NM_SHOW_MAX);
    for (gchar *p = s; *p; p++)
        if (*p < 0x20 || *p > 0x7e) *p = '?';
    return s;
}

                                                                      
                                                                   
                                                            
static gchar *
_view_read(PcvNmView *v, const gchar * const *argv, gint *ms)
{
    gint64 start = g_get_monotonic_time();
    gint64 left = v->deadline_us - start;
    *ms = -1;
    if (v->stopped || left <= 0) {
        v->stopped = TRUE;                                            
        return NULL;
    }
    gchar *out = NULL;                                                 
    GError *err = NULL;
                                                                     
                                                                         
    guint sec = (guint)((left + G_USEC_PER_SEC - 1) / G_USEC_PER_SEC);
    pcv_spawn_sync_timeout(argv, &out, NULL, sec, &err);
    if (g_error_matches(err, G_IO_ERROR, G_IO_ERROR_TIMED_OUT))
        v->stopped = TRUE;                                                              
    g_clear_error(&err);
    *ms = (gint)((g_get_monotonic_time() - start) / 1000);
    return out ? g_strstrip(out) : NULL;
}

                                                       
static gboolean
_view_unit_off(const PcvNmView *v)
{
    static const gchar * const enabled_off[] = {"disabled", "masked", "masked-runtime", "not-found", NULL};
    static const gchar * const active_off[] = {"inactive", "failed", NULL};
    return v->unit_enabled && v->unit_active && g_strv_contains(enabled_off, v->unit_enabled)
           && g_strv_contains(active_off, v->unit_active);
}

PcvNmView *
pcv_nm_uplink_view_take_at(const gchar *nm_root, guint budget_sec)
{
    PcvNmView *v = g_new0(PcvNmView, 1);
    gint ms[4] = {-1, -1, -1, -1};
    const gchar *closed = "not-installed";
    GStatBuf st;
    v->root_errno = g_lstat(nm_root ? nm_root : NM_DEFAULT_ROOT, &st) == 0 ? 0 : errno;
    v->deadline_us = g_get_monotonic_time() + (gint64)budget_sec * G_USEC_PER_SEC;
    if (v->root_errno != ENOENT) {                                                        
        const gchar *is_enabled[] = {"systemctl", "is-enabled", "NetworkManager.service", NULL};
        const gchar *is_active[] = {"systemctl", "is-active", "NetworkManager.service", NULL};
        v->unit_enabled = _view_read(v, is_enabled, &ms[0]);
        v->unit_active = _view_read(v, is_active, &ms[1]);
        closed = "unit-off";
        if (!_view_unit_off(v)) {
            const gchar *general[] = {"nmcli", "-t", "-f", "RUNNING,STARTUP", "general", NULL};
            v->general = _view_read(v, general, &ms[2]);
            closed = "general-not-started";
            if (g_strcmp0(v->general, "running:started") == 0) {
                const gchar *device[] = {"nmcli", "-t", "-f", "DEVICE,STATE", "device", NULL};
                v->devices = _view_read(v, device, &ms[3]);
                closed = "read";
            }
        }
        if (v->stopped) closed = "timeout-or-budget";
    }
    guint n_dev = 0;                    
    for (const gchar *p = v->devices; p && *p; n_dev++) {
        p = strchr(p, '\n');
        if (p) p++;
    }
    gchar *e = _nm_show(v->unit_enabled), *a = _nm_show(v->unit_active), *g = _nm_show(v->general);
    PCV_LOG_INFO(NM_LOG_DOM, "NetworkManager view: root-errno=%d is-enabled='%s' is-active='%s' general='%s' "
                 "devices=%u ms=%d/%d/%d/%d closed=%s (-1 = not run)",
                 v->root_errno, e, a, g, n_dev, ms[0], ms[1], ms[2], ms[3], closed);
    g_free(e); g_free(a); g_free(g);
    return v;
}

PcvNmView *
pcv_nm_uplink_view_take_for(const gchar *state_dir)
{
                                                                         
                                              
    gchar *root = state_dir ? g_strconcat(state_dir, ".nm-root", NULL) : NULL;
    PcvNmView *v = pcv_nm_uplink_view_take_at(root, PCV_NM_UPLINK_VIEW_BUDGET_SEC);
    g_free(root);
    return v;
}

                                                                            
static gchar *
_view_device_refusal(const PcvNmView *v, const gchar *iface)
{
    if (!v->devices || !*v->devices)
        return g_strdup(NM_WHY_UNREAD " (device list unread or empty)");
    gchar **lines = g_strsplit(v->devices, "\n", -1);
    gsize n = strlen(iface);
    gboolean found = FALSE;
    gchar *why = NULL;
    for (guint i = 0; lines[i] && !why; i++) {
                                                           
        if (strncmp(lines[i], iface, n) != 0 || lines[i][n] != ':') continue;
        found = TRUE;
        const gchar *state = g_strstrip(lines[i] + n + 1);
        if (strcmp(state, "unmanaged") != 0) {
            gchar *shown = _nm_show(state);
            why = g_strdup_printf("NetworkManager manages this device (state '%s')", shown);
            g_free(shown);
        }
    }
    g_strfreev(lines);
    if (!why && !found)
        why = g_strdup("device is not in the NetworkManager device list");
    return why;
}

gboolean
pcv_nm_uplink_view_allows(const PcvNmView *view, const gchar *iface, GError **error)
{
    gchar *why = NULL;                                        
    if (!view || !iface || !*iface) {
        why = g_strdup(NM_WHY_UNREAD);
    } else if (view->root_errno == ENOENT || _view_unit_off(view)) {
                                     
    } else if (g_strcmp0(view->general, "running:started") == 0) {
        why = _view_device_refusal(view, iface);                                       
    } else if (g_strcmp0(view->general, "running:starting") == 0) {
        why = g_strdup("NetworkManager is still starting");
    } else {
        gchar *e = _nm_show(view->unit_enabled), *a = _nm_show(view->unit_active), *g = _nm_show(view->general);
                                                                           
                                                                                     
                                                                               
        gboolean enabled = g_strcmp0(view->unit_enabled, "enabled") == 0
                           || g_strcmp0(view->unit_enabled, "enabled-runtime") == 0;
        gboolean not_up = !view->stopped && enabled && view->unit_active && *view->unit_active
                          && strcmp(view->unit_active, "active") != 0;
        why = g_strdup_printf("%s (is-enabled '%s', is-active '%s', general '%s'%s)",
                              not_up ? "NetworkManager is enabled but not running yet" : NM_WHY_UNREAD,
                              e, a, g, view->stopped ? ", query stopped" : "");
        g_free(e); g_free(a); g_free(g);
    }
    if (!why) return TRUE;
    gchar *shown = _nm_show(iface);
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_BUSY,
                "dedicated uplink '%s' refused: %s; see guide section \"" PCV_NM_UPLINK_GUIDE_TITLE "\"",
                shown, why);
    g_free(shown);
    g_free(why);
    return FALSE;
}

void
pcv_nm_uplink_view_free(PcvNmView *view)
{
    if (!view) return;
    g_free(view->unit_enabled);
    g_free(view->unit_active);
    g_free(view->general);
    g_free(view->devices);
    g_free(view);
}
