   
                                    
                                                                                                
  
                           
                                                                                                                     
                                                                                                             
                                                                                                               
                                                                                                                    
                                                             
                                                
  
                                                                                      
                                                      
   
#include <glib.h>
#include <json-glib/json-glib.h>
#include <string.h>

#include "api/dispatcher_owner_scope.h"
#include "api/dispatcher_policy.h"
#include "modules/auth/pcv_rbac.h"
#include "modules/dispatcher/handler_container_mode.h"
#include "modules/resource/vm_read_scope.h"

void pcv_disp_set_container_owner_lookup_for_test(gchar *(*fn)(const gchar *name));
void pcv_vm_read_set_owner_tenant_fn_for_test(const gchar *(*fn)(const gchar *owner));

#define CTR_DENY "Permission denied: container not found or not visible"

static guint g_lookups;

                                                                                                  
static gchar *
_fake_owner(const gchar *name)
{
    g_lookups++;
    if (g_strcmp0(name, "mine") == 0) return g_strdup("alice");
    if (g_strcmp0(name, "peer") == 0) return g_strdup("bob");
    if (g_strcmp0(name, "theirs") == 0) return g_strdup("carol");
    if (g_strcmp0(name, "noowner") == 0) return g_strdup("");
    return NULL;
}

static const gchar *
_fake_tenant(const gchar *owner)
{
    if (g_strcmp0(owner, "alice") == 0 || g_strcmp0(owner, "bob") == 0) return "ta";
    if (g_strcmp0(owner, "carol") == 0) return "tb";
    return NULL;
}

static void
_seams_on(void)
{
    g_lookups = 0;
    pcv_disp_set_container_owner_lookup_for_test(_fake_owner);
    pcv_vm_read_set_owner_tenant_fn_for_test(_fake_tenant);
}

static void
_seams_off(void)
{
    pcv_disp_set_container_owner_lookup_for_test(NULL);
    pcv_vm_read_set_owner_tenant_fn_for_test(NULL);
}

                                                                                   
static JsonObject *
_params(gint role, const gchar *key, const gchar *val)
{
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "_pcv_caller_sub", "alice");
    json_object_set_int_member(p, "_pcv_caller_role", role);
    json_object_set_string_member(p, "_pcv_caller_tenant", "ta");
    if (key && val)
        json_object_set_string_member(p, key, val);
    return p;
}

static gboolean
_allowed(const gchar *method, JsonObject *p, gchar **msg)
{
    *msg = NULL;
    return pcv_disp_container_read_allowed(method, p, NULL, msg);
}

                                                                                 
static void
test_table(void)
{
    static const gchar *const k_tbl[] = {
        "container.metrics", "container.nic.list", "container.snapshot.list", "container.volume.list", "container.health.get"
    };
    for (guint i = 0; i < G_N_ELEMENTS(k_tbl); i++) {
        g_assert_true(pcv_disp_container_method_is_read(k_tbl[i]));
        g_assert_false(pcv_disp_container_method_requires_owner_scope(k_tbl[i]));
        g_assert_cmpint(pcv_disp_container_read_needs_precheck(k_tbl[i]), ==, g_strcmp0(k_tbl[i], "container.volume.list") != 0);
    }
    g_assert_false(pcv_disp_container_method_is_read("container.list"));
    g_assert_false(pcv_disp_container_method_is_read("container.start"));
    g_assert_false(pcv_disp_container_method_is_read("vm.metrics"));
    g_assert_false(pcv_disp_container_method_is_read(NULL));
    g_assert_false(pcv_disp_container_read_needs_precheck("container.list"));
    g_assert_false(pcv_disp_container_read_needs_precheck(NULL));
}

                                                                   
static void
test_target_key_only(void)
{
    _seams_on();
    gchar *msg = NULL;
    JsonObject *p;

    p = _params(PCV_ROLE_VIEWER, "name", "mine");
    g_assert_true(_allowed("container.health.get", p, &msg));
    g_assert_null(msg);
    json_object_unref(p);
    g_assert_cmpuint(g_lookups, ==, 1);

    g_lookups = 0;
    p = _params(PCV_ROLE_VIEWER, "container", "mine");              
    g_assert_false(_allowed("container.health.get", p, &msg));
    g_assert_cmpstr(msg, ==, CTR_DENY); g_clear_pointer(&msg, g_free); json_object_unref(p);
    p = _params(PCV_ROLE_VIEWER, "container_id", "mine");
    g_assert_false(_allowed("container.health.get", p, &msg));
    g_clear_pointer(&msg, g_free); json_object_unref(p);
    p = _params(PCV_ROLE_VIEWER, NULL, NULL);                                                 
    g_assert_false(_allowed("container.health.get", p, &msg));
    g_clear_pointer(&msg, g_free); json_object_unref(p);
    p = _params(PCV_ROLE_VIEWER, "name", "../etc");                    
    g_assert_false(_allowed("container.health.get", p, &msg));
    g_clear_pointer(&msg, g_free); json_object_unref(p);
    g_assert_cmpuint(g_lookups, ==, 0);                                              
    _seams_off();
}

                                                                               
static void
test_deny_same_message(void)
{
    _seams_on();
    gchar *msg = NULL;
    static const struct { const gchar *name; gboolean ok; } k[] = {
        { "mine", TRUE }, { "peer", TRUE }, { "theirs", FALSE }, { "noowner", FALSE }, { "ghost", FALSE },
    };
    for (guint i = 0; i < G_N_ELEMENTS(k); i++) {
        JsonObject *p = _params(PCV_ROLE_OPERATOR, "name", k[i].name);
        g_assert_cmpint(_allowed("container.metrics", p, &msg), ==, k[i].ok);
        if (!k[i].ok) g_assert_cmpstr(msg, ==, CTR_DENY);
        else g_assert_null(msg);
        g_clear_pointer(&msg, g_free);
        json_object_unref(p);
    }
    g_lookups = 0;
    JsonObject *p = _params(PCV_ROLE_ADMIN, "name", "theirs");
    g_assert_true(_allowed("container.snapshot.list", p, &msg));
    g_assert_null(msg);
    json_object_unref(p);
    g_assert_cmpuint(g_lookups, ==, 0);
    _seams_off();
}

static JsonArray *
_rows(void)
{
    static const gchar *const k_names[] = { "mine", "peer", "theirs", "noowner", "ghost" };
    JsonArray *a = json_array_new();
    for (guint i = 0; i < G_N_ELEMENTS(k_names); i++) {
        JsonObject *o = json_object_new();
        json_object_set_string_member(o, "name", k_names[i]);
        json_array_add_object_element(a, o);
    }
    return a;
}

                                                                                   
static void
test_rows_filter(void)
{
    _seams_on();
    JsonArray *a = _rows();
    PcvVmReadScope *s = pcv_vm_read_scope_new_parts(PCV_ROLE_VIEWER, "alice", TRUE, "ta");
    pcv_container_rows_filter_visible(a, s, _fake_owner);
    pcv_vm_read_scope_free(s);
    g_assert_cmpuint(json_array_get_length(a), ==, 2);
    g_assert_cmpstr(json_object_get_string_member(json_array_get_object_element(a, 0), "name"), ==, "mine");
    g_assert_cmpstr(json_object_get_string_member(json_array_get_object_element(a, 1), "name"), ==, "peer");
    json_array_unref(a);

    g_lookups = 0;
    a = _rows();
    s = pcv_vm_read_scope_new_parts(PCV_ROLE_ADMIN, "root", FALSE, NULL);
    pcv_container_rows_filter_visible(a, s, _fake_owner);
    pcv_vm_read_scope_free(s);
    g_assert_cmpuint(json_array_get_length(a), ==, 5);
    g_assert_cmpuint(g_lookups, ==, 0);
    json_array_unref(a);

                               
    a = _rows();
    s = pcv_vm_read_scope_new_parts(PCV_ROLE_VIEWER, "alice", TRUE, NULL);
    pcv_container_rows_filter_visible(a, s, _fake_owner);
    pcv_vm_read_scope_free(s);
    g_assert_cmpuint(json_array_get_length(a), ==, 1);
    json_array_unref(a);
    _seams_off();
}

                                                                           
static void
test_volume_row_host_path(void)
{
    JsonObject *a = pcv_container_volume_row_json("/data", "/mnt/data", TRUE, TRUE);
    g_assert_true(json_object_has_member(a, "host_path"));
    g_assert_cmpstr(json_object_get_string_member(a, "host_path"), ==, "/data");
    json_object_unref(a);
    JsonObject *b = pcv_container_volume_row_json("/data", "/mnt/data", TRUE, FALSE);
    g_assert_false(json_object_has_member(b, "host_path"));
    g_assert_cmpstr(json_object_get_string_member(b, "container_path"), ==, "/mnt/data");
    g_assert_true(json_object_get_boolean_member(b, "readonly"));
    json_object_unref(b);
}

void
test_container_read_scope_register(void)
{
    g_test_add_func("/container_read_scope/table", test_table);
    g_test_add_func("/container_read_scope/target_key_only", test_target_key_only);
    g_test_add_func("/container_read_scope/deny_same_message", test_deny_same_message);
    g_test_add_func("/container_read_scope/rows_filter", test_rows_filter);
    g_test_add_func("/container_read_scope/volume_row_host_path", test_volume_row_host_path);
}
