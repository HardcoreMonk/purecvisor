                                                                                                                      
                                                                      
                                            
#include "pcv_qos_tenant_sweep.h"
#include <string.h>
#include "pcv_qos.h"
#include "utils/pcv_log.h"
#include "utils/pcv_spawn.h"

#define SWEEP_TENANT_MIN 0x10u
#define SWEEP_TENANT_MAX 0xFFFu

static GMutex      g_expected_mu;
static GHashTable *g_vm_ifaces;                                   

                                       
static GHashTable *
_vm_ifaces_locked(void)
{
    if (!g_vm_ifaces)
        g_vm_ifaces = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)g_ptr_array_unref);
    return g_vm_ifaces;
}

                                                            
static void
_iface_add(GPtrArray *list, const gchar *iface)
{
    if (iface && *iface && !g_ptr_array_find_with_equal_func(list, iface, g_str_equal, NULL))
        g_ptr_array_add(list, g_strdup(iface));
}

                                                                  
void
pcv_qos_vm_ifaces_note(const gchar *vm, const GPtrArray *ifaces)
{
    if (!vm || !*vm)
        return;
    GPtrArray *list = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; ifaces && i < ifaces->len; i++)
        _iface_add(list, g_ptr_array_index(ifaces, i));
    g_mutex_lock(&g_expected_mu);
    g_hash_table_replace(_vm_ifaces_locked(), g_strdup(vm), list);
    g_mutex_unlock(&g_expected_mu);
}

                                                                                   
                                      
void
pcv_qos_expected_ifaces_remember(const GPtrArray *expected)
{
    GHashTable *live = g_hash_table_new(g_str_hash, g_str_equal);
    g_mutex_lock(&g_expected_mu);
    GHashTable *all = _vm_ifaces_locked();
    for (guint i = 0; expected && i < expected->len; i++) {
        PcvQosExpectedEntry *e = g_ptr_array_index(expected, i);
        g_hash_table_add(live, e->vm);
        GPtrArray *list = g_hash_table_lookup(all, e->vm);
        if (!list) {
            list = g_ptr_array_new_with_free_func(g_free);
            g_hash_table_insert(all, g_strdup(e->vm), list);
        }
        _iface_add(list, e->iface);
    }
    GHashTableIter it;
    gpointer vm;
    g_hash_table_iter_init(&it, all);
    while (g_hash_table_iter_next(&it, &vm, NULL))
        if (!g_hash_table_contains(live, vm))
            g_hash_table_iter_remove(&it);
    g_mutex_unlock(&g_expected_mu);
    g_hash_table_unref(live);
}

                                                                           
gboolean
pcv_qos_iface_was_expected(const gchar *iface)
{
    if (!iface || !*iface)
        return FALSE;
    gboolean found = FALSE;
    g_mutex_lock(&g_expected_mu);
    GHashTableIter it;
    gpointer list;
    g_hash_table_iter_init(&it, _vm_ifaces_locked());
    while (!found && g_hash_table_iter_next(&it, NULL, &list))
        found = g_ptr_array_find_with_equal_func(list, iface, g_str_equal, NULL);
    g_mutex_unlock(&g_expected_mu);
    return found;
}

                                                                                                         
                                                                                           
                                                              
                                        
GPtrArray *
pcv_qos_parse_tenant_class_show(const gchar *output)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    gchar **lines = g_strsplit(output ? output : "", "\n", -1);
    for (gchar **l = lines; *l; l++) {
        gchar **tok = g_strsplit_set(*l, " \t", -1);
        const gchar *t[3] = { NULL, NULL, NULL };
        guint n = 0;
        for (gchar **p = tok; *p && n < 3; p++)
            if (**p) t[n++] = *p;
        if (n == 3 && g_strcmp0(t[0], "class") == 0 && g_str_has_prefix(t[2], "1:") && t[2][2]) {
            gchar *end = NULL;
            guint64 minor = g_ascii_strtoull(t[2] + 2, &end, 16);
            if (end && !*end && minor >= SWEEP_TENANT_MIN && minor <= SWEEP_TENANT_MAX)
                g_ptr_array_add(ids, g_strdup(t[2]));
        }
        g_strfreev(tok);
    }
    g_strfreev(lines);
    return ids;
}

                                                                                             
                                                                                        
                                           
                                                       
guint
pcv_qos_sweep_tenant_classes(const GPtrArray *keep)
{
    const gchar *show[] = { "tc", "class", "show", "dev", PCV_QOS_IFB_DEV, NULL };
    gchar *out = NULL;
    if (!pcv_spawn_sync(show, &out, NULL, NULL)) {                                     
        g_free(out);
        return 0;
    }
    GPtrArray *actual = pcv_qos_parse_tenant_class_show(out);
    g_free(out);
    guint failures = 0;
    for (guint i = 0; i < actual->len; i++) {
        const gchar *cid = g_ptr_array_index(actual, i);
        gboolean kept = FALSE;
        for (guint k = 0; keep && k < keep->len && !kept; k++)
            kept = g_strcmp0(g_ptr_array_index(keep, k), cid) == 0;
        if (kept) continue;
        const gchar *del[] = { "tc", "class", "del", "dev", PCV_QOS_IFB_DEV, "classid", cid, NULL };
        GError *err = NULL;
        if (pcv_spawn_sync(del, NULL, NULL, &err)) {
            PCV_LOG_INFO("qos", "reconcile: 빈 테넌트 interior classid %s 제거", cid);
        } else {
            PCV_LOG_WARN("qos", "reconcile: 테넌트 classid %s 제거 실패: %s", cid, err ? err->message : "unknown");
            failures++;
        }
        g_clear_error(&err);
    }
    g_ptr_array_unref(actual);
    return failures;
}
