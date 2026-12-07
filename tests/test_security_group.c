
                                                                                          
                                                                                                 
                                                                            
                                                                         
                                                        
                              
  
                                              
  
                         
                                                                   
                                                                  
                                                                
                                                   
                                                              
  
                                            
  
                             
                                                            
                                                                    
                                          
   

#include <glib.h>
#include <json-glib/json-glib.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <glib/gstdio.h>

#include "../src/utils/pcv_spawn.h"
#include "../src/modules/network/vm_vnet_cache.h"
#include "../src/modules/security/security_event.h"
#include "../src/modules/security/security_store.h"
#include "test_host_isolation.h"
#include <sqlite3.h>                                        

                                                               
                                                  
extern gboolean pcv_security_group_create(const gchar *name, const gchar *description);
extern gboolean pcv_security_group_rule_add(const gchar *name, JsonObject *rule);
extern gboolean pcv_security_group_delete(const gchar *name);
extern gboolean pcv_security_group_apply_to_vm(const gchar *vm, const gchar *sg_name);
extern gboolean pcv_security_group_detach_vm(const gchar *vm, const gchar *sg_name);
extern void pcv_security_group_unbind_vm_all(const gchar *vm);
extern gboolean pcv_security_group_vm_is_bound(const gchar *vm);
extern gboolean pcv_security_group_rule_remove(const gchar *name, gint64 rule_id);
extern void pcv_security_group_resync_all(void);
extern gboolean pcv_security_group_db_prepare_file(const gchar *db_path);

#define SGV5_GROUP "sgv5"

                                               
                                                     
                                                  
                                               
                                              
static void _ensure_group(void) {
    gboolean created = pcv_security_group_create(SGV5_GROUP, "V5 injection regression");
    (void)created;
}

                                                           
                           
static JsonObject *_rule(const gchar *direction, const gchar *protocol,
                         const gchar *source, gint port) {
    JsonObject *o = json_object_new();
    if (direction) json_object_set_string_member(o, "direction", direction);
    if (protocol)  json_object_set_string_member(o, "protocol", protocol);
    if (source)    json_object_set_string_member(o, "source", source);
    if (port > 0)  json_object_set_int_member(o, "port", port);
    return o;
}

                                                             

                                                          
static void test_sg_reject_source_injection(void) {
    _ensure_group();
    JsonObject *rule = _rule("ingress", "tcp",
                             "1.2.3.4/32 accept; flush ruleset #", 80);
    g_assert_false(pcv_security_group_rule_add(SGV5_GROUP, rule));
    json_object_unref(rule);
}

                                                          
static void test_sg_reject_protocol_injection(void) {
    _ensure_group();
    JsonObject *rule = _rule("ingress", "tcp; drop", "10.0.0.0/24", 80);
    g_assert_false(pcv_security_group_rule_add(SGV5_GROUP, rule));
    json_object_unref(rule);
}

                                   
static void test_sg_reject_protocol_unknown(void) {
    _ensure_group();
    JsonObject *rule = _rule("ingress", "sctp", "10.0.0.0/24", 80);
    g_assert_false(pcv_security_group_rule_add(SGV5_GROUP, rule));
    json_object_unref(rule);
}

                                              
static void test_sg_reject_direction(void) {
    _ensure_group();
    JsonObject *rule = _rule("bogus", "tcp", "10.0.0.0/24", 80);
    g_assert_false(pcv_security_group_rule_add(SGV5_GROUP, rule));
    json_object_unref(rule);
}

                                                  
static void test_sg_reject_bad_group_name(void) {
    gboolean created = pcv_security_group_create("sg; flush", "bad name");
    g_assert_false(created);
}

                                                                
static void test_sg_reject_ports_that_mean_all_ports(void) {
    if (geteuid() != 0) {
        g_test_skip("root(+netns) 필요 — 정상 입력의 수락을 함께 확인한다");
        return;
    }
    _ensure_group();
    const gchar *rejected[] = {
        "{\"port_start\":0,\"port_end\":80}", "{\"port_end\":80}", "{\"port\":0,\"port_end\":80}",
        "{\"port_start\":-1}", "{\"port\":-22}", "{\"port_start\":80,\"port_end\":-1}",
        "{\"port_start\":4294967296}", "{\"port_start\":65536}", "{\"port_start\":80,\"port_end\":4294967376}",
        "{\"port_start\":null,\"port_end\":80}", "{\"port_start\":\"80\"}", "{\"port_start\":80.5}",
        "{\"port_start\":true}", "{\"port_start\":90,\"port_end\":80}", NULL };
    const gchar *accepted[] = {
        "{\"port_start\":0,\"port_end\":0}", "{}", "{\"port\":8080}", "{\"port_start\":1,\"port_end\":65535}",
        "{\"port_start\":443,\"port_end\":443}",

        "{\"port_start\":null,\"port_end\":null}", "{\"port_start\":80,\"port_end\":null}", NULL };
    for (int pass = 0; pass < 2; pass++) {
        for (const gchar **text = pass == 0 ? rejected : accepted; *text; text++) {
            g_autoptr(JsonParser) parser = json_parser_new();
            g_assert_true(json_parser_load_from_data(parser, *text, -1, NULL));
            JsonObject *rule = json_node_get_object(json_parser_get_root(parser));
            gboolean added = pcv_security_group_rule_add(SGV5_GROUP, rule);
            if (added != (pass == 1))
                g_error("%s: rule_add=%d", *text, added);
        }
    }
}

                                                
                                                                  
static void test_sg_accept_clean(void) {
    if (geteuid() != 0) {
        g_test_skip("root(+netns) 필요 — nft 성공이 TRUE 의 전제");
        return;
    }
    _ensure_group();
    JsonObject *rule = _rule("ingress", "tcp", "10.0.0.0/24", 80);
    g_assert_true(pcv_security_group_rule_add(SGV5_GROUP, rule));
    json_object_unref(rule);
}

                                                          
                                                        
                                                          
static void test_sg_nft_state_integration(void) {
    if (geteuid() != 0) {
        g_test_skip("root(+netns) 필요");
        return;
    }
                                                
    (void)pcv_security_group_create("sgint", "integration");
    JsonObject *rule = _rule("ingress", "tcp", "10.9.8.0/24", 8080);
    g_assert_true(pcv_security_group_rule_add("sgint", rule));
    json_object_unref(rule);

    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    g_assert_true(pcv_spawn_sync(ls, &out, NULL, NULL));
    g_assert_nonnull(strstr(out, "ingress-dispatch"));
    g_assert_nonnull(strstr(out, "egress-dispatch"));
    g_assert_nonnull(strstr(out, "baseline-in"));
    g_assert_nonnull(strstr(out, "sg-sgint-in"));
    g_assert_nonnull(strstr(out, "10.9.8.0/24"));
                                     
    g_assert_null(strstr(out, "hook input"));
    g_assert_null(strstr(out, "hook output"));
                                               
                                                              
                                                   
                                                      
                                       
    g_assert_null(strstr(out, "drop"));
    g_free(out);

                       
    g_assert_true(pcv_security_group_delete("sgint"));
    out = NULL;
    g_assert_true(pcv_spawn_sync(ls, &out, NULL, NULL));
    g_assert_null(strstr(out, "sg-sgint-in"));
    g_free(out);
}

                                                               
                                                         
                                                          
                                                         
                                                           
static void test_sg_dispatch_reads_cache(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgcache", "I-2 cache proof");
    JsonObject *r1 = _rule("ingress", "tcp", "10.7.0.0/24", 443);
    g_assert_true(pcv_security_group_rule_add("sgcache", r1));
    json_object_unref(r1);

                                                                   
                                                           
    g_assert_true(pcv_security_group_apply_to_vm("ghost-vm", "sgcache"));

                                                                 
                                                            
                                                    
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetCACHED"));
    pcv_vm_vnet_cache_put("ghost-vm", fake);
    g_ptr_array_unref(fake);

    JsonObject *r2 = _rule("ingress", "udp", "10.7.0.0/24", 53);
    g_assert_true(pcv_security_group_rule_add("sgcache", r2));                          
    json_object_unref(r2);

    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    g_assert_true(pcv_spawn_sync(ls, &out, NULL, NULL));
    g_assert_nonnull(strstr(out, "vnetCACHED"));                 
    g_free(out);

    (void)pcv_security_group_detach_vm("ghost-vm", "sgcache");
    pcv_vm_vnet_cache_evict("ghost-vm");
    g_assert_true(pcv_security_group_delete("sgcache"));
}

                                                                 
                                                        
                                                               
                                                                    
                                                                    
                                                                  
                                                         
static void test_sg_rule_add_rolls_back_on_db_write_fail(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

                                                                 
                                            

    const char *db_path = pcv_test_sg_db_path();
    g_assert_true(g_str_has_prefix(db_path, pcv_test_host_root_dir()));

    g_assert_true(pcv_security_group_create("sgr8", "R8 write-fail"));

                                                  
    sqlite3 *aux = NULL;
    g_assert_cmpint(sqlite3_open(db_path, &aux), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_exec(aux, "DELETE FROM security_groups WHERE name='sgr8';",
                                 NULL, NULL, NULL), ==, SQLITE_OK);
    sqlite3_close(aux);

                                                                          
    JsonObject *rule = _rule("ingress", "tcp", "10.55.44.0/24", 8080);
    gboolean added = pcv_security_group_rule_add("sgr8", rule);
    json_object_unref(rule);
    g_assert_false(added);                                             

                                                      
                                                                      
    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    if (pcv_spawn_sync(ls, &out, NULL, NULL)) {
        g_assert_null(strstr(out ? out : "", "10.55.44.0/24"));
        g_free(out);
    }

                                                                      
    g_assert_true(pcv_security_group_delete("sgr8"));
}

                                                             
                                                                
                                                          
                                                        
static void test_sg_apply_evicts_stale(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgstale", "C1 regression");
    JsonObject *rule = _rule("ingress", "tcp", "10.8.0.0/24", 22);
    g_assert_true(pcv_security_group_rule_add("sgstale", rule));
    json_object_unref(rule);

                                                     
    GPtrArray *stale = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(stale, g_strdup("vnetSTALE"));
    pcv_vm_vnet_cache_put("ghost2-vm", stale);
    g_ptr_array_unref(stale);

    g_assert_true(pcv_security_group_apply_to_vm("ghost2-vm", "sgstale"));

    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    g_assert_true(pcv_spawn_sync(ls, &out, NULL, NULL));
                                                                
    g_assert_null(strstr(out, "vnetSTALE"));
    g_free(out);

    (void)pcv_security_group_detach_vm("ghost2-vm", "sgstale");
    pcv_vm_vnet_cache_evict("ghost2-vm");
    g_assert_true(pcv_security_group_delete("sgstale"));
}

                                                        
                                               
static void test_sg_vm_is_bound(void) {
    (void)pcv_security_group_create("sgbind", "bind gate");
    g_assert_false(pcv_security_group_vm_is_bound("vm-unbound"));
    g_assert_false(pcv_security_group_vm_is_bound(NULL));

                                                          
                                                      
                                                          
    gboolean applied = pcv_security_group_apply_to_vm("vm-gate", "sgbind");
    g_assert_cmpint(pcv_security_group_vm_is_bound("vm-gate"), ==, applied);

    if (applied) {
        (void)pcv_security_group_detach_vm("vm-gate", "sgbind");
        g_assert_false(pcv_security_group_vm_is_bound("vm-gate"));
    }
    (void)pcv_security_group_delete("sgbind");
}

                                                            
                                                           
                                                           
                                                  
                                                     
static void test_sg_rule_remove_rejects_nonpositive_id(void) {
    g_assert_false(pcv_security_group_rule_remove("sgv5", 0));
    g_assert_false(pcv_security_group_rule_remove("sgv5", -1));
    g_assert_false(pcv_security_group_rule_remove(NULL, 5));                      
}

                                                           
                                                           
                                                                
                                                           
                                                        
static void test_sg_resync_keeps_cache_on_empty(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgrsync", "I2-R1 resync");
    JsonObject *rule = _rule("ingress", "tcp", "10.6.0.0/24", 22);
    g_assert_true(pcv_security_group_rule_add("sgrsync", rule));
    json_object_unref(rule);

                                                                            
    g_assert_true(pcv_security_group_apply_to_vm("ghost-rsync", "sgrsync"));

                                                   
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetRSYNC"));
    pcv_vm_vnet_cache_put("ghost-rsync", fake);
    g_ptr_array_unref(fake);

                                                                                    
    pcv_security_group_resync_all();

    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    g_assert_true(pcv_spawn_sync(ls, &out, NULL, NULL));
    g_assert_nonnull(strstr(out, "vnetRSYNC"));                             
    g_free(out);

    (void)pcv_security_group_detach_vm("ghost-rsync", "sgrsync");
    pcv_vm_vnet_cache_evict("ghost-rsync");
    g_assert_true(pcv_security_group_delete("sgrsync"));
}

                                                                       
                                                        
                                                               
static void test_sg_detach_reaps_cache(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgreap", "I2-R3 detach reap");
    JsonObject *rule = _rule("ingress", "tcp", "10.5.0.0/24", 22);
    g_assert_true(pcv_security_group_rule_add("sgreap", rule));
    json_object_unref(rule);

    g_assert_true(pcv_security_group_apply_to_vm("ghost-reap", "sgreap"));
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetREAP"));
    pcv_vm_vnet_cache_put("ghost-reap", fake);
    g_ptr_array_unref(fake);

    g_assert_true(pcv_security_group_detach_vm("ghost-reap", "sgreap"));

    GPtrArray *after = pcv_vm_vnet_cache_get("ghost-reap");
    g_assert_null(after);                                 

    (void)pcv_security_group_delete("sgreap");
}

                                                         
                                                     
                                        
static void test_sg_detach_retains_multigroup(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgmulti-a", "R3 multi a");
    (void)pcv_security_group_create("sgmulti-b", "R3 multi b");
    JsonObject *ra = _rule("ingress", "tcp", "10.5.1.0/24", 80);
    g_assert_true(pcv_security_group_rule_add("sgmulti-a", ra));
    json_object_unref(ra);
    JsonObject *rb = _rule("ingress", "tcp", "10.5.2.0/24", 443);
    g_assert_true(pcv_security_group_rule_add("sgmulti-b", rb));
    json_object_unref(rb);

    g_assert_true(pcv_security_group_apply_to_vm("ghost-multi", "sgmulti-a"));
    g_assert_true(pcv_security_group_apply_to_vm("ghost-multi", "sgmulti-b"));
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetMULTI"));
    pcv_vm_vnet_cache_put("ghost-multi", fake);
    g_ptr_array_unref(fake);

    g_assert_true(pcv_security_group_detach_vm("ghost-multi", "sgmulti-a"));

    GPtrArray *after = pcv_vm_vnet_cache_get("ghost-multi");
    g_assert_nonnull(after);                                      
    g_ptr_array_unref(after);

    (void)pcv_security_group_detach_vm("ghost-multi", "sgmulti-b");
    pcv_vm_vnet_cache_evict("ghost-multi");
    (void)pcv_security_group_delete("sgmulti-a");
    (void)pcv_security_group_delete("sgmulti-b");
}

                                                                       
static void test_sg_delete_reaps_cache(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgdelreap", "I2-R3 delete reap");
    JsonObject *rule = _rule("ingress", "tcp", "10.5.3.0/24", 22);
    g_assert_true(pcv_security_group_rule_add("sgdelreap", rule));
    json_object_unref(rule);

    g_assert_true(pcv_security_group_apply_to_vm("ghost-del", "sgdelreap"));
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetDEL"));
    pcv_vm_vnet_cache_put("ghost-del", fake);
    g_ptr_array_unref(fake);

    g_assert_true(pcv_security_group_delete("sgdelreap"));

    GPtrArray *after = pcv_vm_vnet_cache_get("ghost-del");
    g_assert_null(after);                                        
}

                                                             
                                                     
                                        
static void test_sg_delete_retains_multigroup(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }

    (void)pcv_security_group_create("sgdelm-a", "R3 del multi a");
    (void)pcv_security_group_create("sgdelm-b", "R3 del multi b");
    JsonObject *ra = _rule("ingress", "tcp", "10.5.4.0/24", 80);
    g_assert_true(pcv_security_group_rule_add("sgdelm-a", ra));
    json_object_unref(ra);
    JsonObject *rb = _rule("ingress", "tcp", "10.5.5.0/24", 443);
    g_assert_true(pcv_security_group_rule_add("sgdelm-b", rb));
    json_object_unref(rb);

    g_assert_true(pcv_security_group_apply_to_vm("ghost-delm", "sgdelm-a"));
    g_assert_true(pcv_security_group_apply_to_vm("ghost-delm", "sgdelm-b"));
    GPtrArray *fake = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(fake, g_strdup("vnetDELM"));
    pcv_vm_vnet_cache_put("ghost-delm", fake);
    g_ptr_array_unref(fake);

    g_assert_true(pcv_security_group_delete("sgdelm-a"));

    GPtrArray *after = pcv_vm_vnet_cache_get("ghost-delm");
    g_assert_nonnull(after);                                     
    g_ptr_array_unref(after);

    (void)pcv_security_group_detach_vm("ghost-delm", "sgdelm-b");
    pcv_vm_vnet_cache_evict("ghost-delm");
    (void)pcv_security_group_delete("sgdelm-b");
}

                                                            
static void test_unbind_all_noop_unbound(void) {
    pcv_security_group_unbind_vm_all(NULL);                               
    pcv_security_group_unbind_vm_all("never-bound-vm");                           
    g_assert_false(pcv_security_group_vm_is_bound("never-bound-vm"));
    pcv_security_group_unbind_vm_all("bad;name");                                       
}

                                                                     
                                                              
static void test_unbind_all_removes_all_bindings(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요 — nft rebuild 성공 전제"); return; }

    (void)pcv_security_group_create("sgub1", "unbind-all g1");
    (void)pcv_security_group_create("sgub2", "unbind-all g2");
    JsonObject *r1 = _rule("ingress", "tcp", "10.11.0.0/24", 443);
    g_assert_true(pcv_security_group_rule_add("sgub1", r1));
    json_object_unref(r1);
    JsonObject *r2 = _rule("ingress", "tcp", "10.12.0.0/24", 8443);
    g_assert_true(pcv_security_group_rule_add("sgub2", r2));
    json_object_unref(r2);

                           
    g_assert_true(pcv_security_group_apply_to_vm("ub-vm", "sgub1"));
    g_assert_true(pcv_security_group_apply_to_vm("ub-vm", "sgub2"));
    g_assert_true(pcv_security_group_vm_is_bound("ub-vm"));

                                  
    g_assert_true(pcv_security_group_apply_to_vm("other-vm", "sgub1"));

                                                           
    pcv_security_group_unbind_vm_all("ub-vm");
    g_assert_false(pcv_security_group_vm_is_bound("ub-vm"));
                     
    g_assert_true(pcv_security_group_vm_is_bound("other-vm"));

                 
    (void)pcv_security_group_detach_vm("other-vm", "sgub1");
    pcv_vm_vnet_cache_evict("ub-vm");
    pcv_vm_vnet_cache_evict("other-vm");
    g_assert_true(pcv_security_group_delete("sgub1"));
    g_assert_true(pcv_security_group_delete("sgub2"));
}

                                                                    



static guint _file_mode(const gchar *path) {
    GStatBuf st;
    g_assert_cmpint(g_stat(path, &st), ==, 0);
    return (guint)(st.st_mode & 0777);
}

static void test_sg_db_file_mode_private(void) {
    g_autofree gchar *dir = g_dir_make_tmp("pcv-sg-db-XXXXXX", NULL);
    g_assert_nonnull(dir);
    g_autofree gchar *db = g_build_filename(dir, "security_groups.db", NULL);
    g_autofree gchar *wal = g_strconcat(db, "-wal", NULL);
    g_autofree gchar *shm = g_strconcat(db, "-shm", NULL);
    mode_t saved_umask = umask(022);

    g_assert_true(pcv_security_group_db_prepare_file(db));
    g_assert_cmpuint(_file_mode(db), ==, 0600);

    g_assert_cmpint(g_chmod(db, 0644), ==, 0);
    g_assert_true(g_file_set_contents(wal, "", 0, NULL));
    g_assert_true(g_file_set_contents(shm, "", 0, NULL));
    g_assert_cmpint(g_chmod(wal, 0644), ==, 0);
    g_assert_cmpint(g_chmod(shm, 0644), ==, 0);
    g_assert_true(pcv_security_group_db_prepare_file(db));
    g_assert_cmpuint(_file_mode(db), ==, 0600);
    g_assert_cmpuint(_file_mode(wal), ==, 0600);
    g_assert_cmpuint(_file_mode(shm), ==, 0600);

    g_assert_cmpint(g_unlink(wal), ==, 0);
    g_assert_cmpint(g_unlink(shm), ==, 0);
    sqlite3 *conn = NULL;
    g_assert_cmpint(sqlite3_open(db, &conn), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_exec(conn,
        "PRAGMA journal_mode=WAL; CREATE TABLE t(x); INSERT INTO t VALUES(1);",
        NULL, NULL, NULL), ==, SQLITE_OK);
    g_assert_cmpuint(_file_mode(wal), ==, 0600);
    g_assert_cmpuint(_file_mode(shm), ==, 0600);
    sqlite3_close(conn);

    umask(saved_umask);
    (void)g_unlink(wal);
    (void)g_unlink(shm);
    g_assert_cmpint(g_unlink(db), ==, 0);
    g_assert_cmpint(g_rmdir(dir), ==, 0);
}



extern void pcv_security_group_restore(void);
extern void pcv_security_group_sync_vm(const gchar *vm_name);

static gchar *_nft_list_sg(void) {
    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "table", "bridge", "pcv_sg", NULL};
    if (!pcv_spawn_sync(ls, &out, NULL, NULL)) {
        g_free(out);
        return g_strdup("");
    }
    return out;
}

static gchar *_nft_list_chain(const gchar *chain) {
    gchar *out = NULL;
    const gchar *ls[] = {"nft", "list", "chain", "bridge", "pcv_sg", chain, NULL};
    if (!pcv_spawn_sync(ls, &out, NULL, NULL)) {
        g_free(out);
        return NULL;
    }
    return out;
}

static void _nft_drop_sg_table(void) {
    const gchar *del[] = {"nft", "delete", "table", "bridge", "pcv_sg", NULL};
    g_assert_true(pcv_spawn_sync(del, NULL, NULL, NULL));
}

static void _sg_db_aux_exec(const gchar *sql) {
    const char *db_path = pcv_test_sg_db_path();
    g_assert_true(g_str_has_prefix(db_path, pcv_test_host_root_dir()));
    sqlite3 *aux = NULL;
    g_assert_cmpint(sqlite3_open(db_path, &aux), ==, SQLITE_OK);
    sqlite3_busy_timeout(aux, 5000);
    g_assert_cmpint(sqlite3_exec(aux, sql, NULL, NULL, NULL), ==, SQLITE_OK);
    sqlite3_close(aux);
}

static gint64 _rule_id_of(const gchar *group) {
    const char *db_path = pcv_test_sg_db_path();
    sqlite3 *aux = NULL;
    sqlite3_stmt *st = NULL;
    gint64 id = -1;
    g_assert_cmpint(sqlite3_open(db_path, &aux), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_prepare_v2(aux, "SELECT id FROM sg_rules WHERE group_name=?", -1, &st, NULL), ==, SQLITE_OK);
    sqlite3_bind_text(st, 1, group, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW)
        id = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    sqlite3_close(aux);
    return id;
}

static void _cache_vnet(const gchar *vm, const gchar *vnet) {
    GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(a, g_strdup(vnet));
    pcv_vm_vnet_cache_put(vm, a);
    g_ptr_array_unref(a);
}

static void _restore_fixture_setup(void) {
    g_assert_true(pcv_security_group_create("sgrgood", "restore good"));
    g_assert_true(pcv_security_group_create("sgrbad", "restore bad"));
    JsonObject *g = _rule("ingress", "tcp", "10.61.0.0/24", 8061);
    g_assert_true(pcv_security_group_rule_add("sgrgood", g));
    json_object_unref(g);
    JsonObject *b = _rule("ingress", "tcp", "10.62.0.0/24", 8062);
    g_assert_true(pcv_security_group_rule_add("sgrbad", b));
    json_object_unref(b);
    g_assert_true(pcv_security_group_apply_to_vm("rst-good", "sgrgood"));
    g_assert_true(pcv_security_group_apply_to_vm("rst-bad", "sgrbad"));
    _cache_vnet("rst-good", "vnetGOOD");
    _cache_vnet("rst-bad", "vnetBAD");
    pcv_security_group_resync_all();
}

static void _restore_fixture_teardown(void) {
    pcv_security_group_unbind_vm_all("rst-good");
    pcv_security_group_unbind_vm_all("rst-bad");
    pcv_vm_vnet_cache_evict("rst-good");
    pcv_vm_vnet_cache_evict("rst-bad");
    g_assert_true(pcv_security_group_delete("sgrgood"));
    g_assert_true(pcv_security_group_delete("sgrbad"));
}

static void test_sg_restore_bad_group_blocks_only_that_group(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }
    _restore_fixture_setup();
    gint64 bad_id = _rule_id_of("sgrbad");
    g_assert_cmpint(bad_id, >, 0);
    _sg_db_aux_exec("UPDATE sg_rules SET protocol='bogusproto' WHERE group_name='sgrbad';");
    _nft_drop_sg_table();

    pcv_security_group_restore();

    g_autofree gchar *all = _nft_list_sg();
    g_assert_nonnull(strstr(all, "oifname \"vnetGOOD\" jump sg-sgrgood-in"));
    g_assert_nonnull(strstr(all, "oifname \"vnetGOOD\" drop"));
    g_assert_nonnull(strstr(all, "oifname \"vnetBAD\" jump sg-sgrbad-in"));
    g_assert_nonnull(strstr(all, "oifname \"vnetBAD\" drop"));
    g_assert_nonnull(strstr(all, "10.61.0.0/24"));
    g_autofree gchar *bad = _nft_list_chain("sg-sgrbad-in");
    g_assert_nonnull(bad);
    g_assert_null(strstr(bad, "accept"));

    g_assert_true(pcv_security_group_rule_remove("sgrbad", bad_id));
    JsonObject *fixed = _rule("ingress", "tcp", "10.63.0.0/24", 8063);
    g_assert_true(pcv_security_group_rule_add("sgrbad", fixed));
    json_object_unref(fixed);
    g_autofree gchar *repaired = _nft_list_chain("sg-sgrbad-in");
    g_assert_nonnull(strstr(repaired, "10.63.0.0/24"));
    _restore_fixture_teardown();
}

static void test_sg_restore_keeps_live_rules_of_failed_group(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }
    _restore_fixture_setup();
    gint64 bad_id = _rule_id_of("sgrbad");
    _sg_db_aux_exec("UPDATE sg_rules SET protocol='bogusproto' WHERE group_name='sgrbad';");

    pcv_security_group_restore();

    g_autofree gchar *bad = _nft_list_chain("sg-sgrbad-in");
    g_assert_nonnull(bad);
    g_assert_nonnull(strstr(bad, "10.62.0.0/24"));
    g_assert_true(pcv_security_group_rule_remove("sgrbad", bad_id));
    _restore_fixture_teardown();
}

static void test_sg_resync_reloads_skeleton_and_groups(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }
    _restore_fixture_setup();
    _nft_drop_sg_table();

    pcv_security_group_resync_all();

    g_autofree gchar *all = _nft_list_sg();
    g_assert_nonnull(strstr(all, "ct state established,related accept"));
    g_assert_nonnull(strstr(all, "10.61.0.0/24"));
    g_assert_nonnull(strstr(all, "10.62.0.0/24"));
    g_assert_nonnull(strstr(all, "oifname \"vnetGOOD\" drop"));
    g_assert_nonnull(strstr(all, "oifname \"vnetBAD\" drop"));
    _restore_fixture_teardown();
}

static void
_collect_sg_log(const gchar *domain, GLogLevelFlags level, const gchar *message, gpointer data)
{
    (void)domain; (void)level;
    g_string_append_printf((GString *)data, "%s\n", message);
}

static void test_sg_db_read_failure_leaves_nft_untouched(void) {
    if (geteuid() != 0) { g_test_skip("root(+netns) 필요"); return; }
    _restore_fixture_setup();
    g_autofree gchar *before = _nft_list_sg();
    g_assert_nonnull(strstr(before, "10.61.0.0/24"));
    _sg_db_aux_exec("ALTER TABLE sg_rules RENAME TO sg_rules_hidden;");

    g_autoptr(GString) logged = g_string_new(NULL);
    guint handler = g_log_set_handler("SG", G_LOG_LEVEL_MASK, _collect_sg_log, logged);
    pcv_security_group_restore();
    g_log_remove_handler("SG", handler);
    g_assert_nonnull(strstr(logged->str, "no such table: sg_rules"));
    g_autofree gchar *after_restore = _nft_list_sg();
    g_assert_cmpstr(after_restore, ==, before);

    pcv_security_group_resync_all();
    g_assert_false(pcv_security_group_create("sgrnew", "refused while state is not loaded"));
    g_assert_false(pcv_security_group_apply_to_vm("rst-new", "sgrgood"));
    JsonObject *extra = _rule("ingress", "tcp", "10.64.0.0/24", 8064);
    g_assert_false(pcv_security_group_rule_add("sgrgood", extra));
    json_object_unref(extra);
    g_assert_false(pcv_security_group_detach_vm("rst-good", "sgrgood"));
    g_assert_false(pcv_security_group_delete("sgrgood"));
    pcv_security_group_unbind_vm_all("rst-bad");
    g_assert_true(pcv_security_store_ensure_open());
    pcv_security_group_sync_vm("rst-good");

    JsonArray *events = pcv_security_store_list_events(0, 100, NULL, NULL, NULL);
    gboolean advised_db = FALSE;
    for (guint i = 0; events && i < json_array_get_length(events); i++) {
        JsonObject *ev = json_array_get_object_element(events, i);
        if (g_strcmp0(json_object_get_string_member_with_default(ev, "target", ""), "rst-good") == 0)
            advised_db = strstr(json_object_get_string_member_with_default(ev, "recommended_action", ""),
                                "fix SG DB") != NULL;
    }
    if (events) json_array_unref(events);
    g_assert_true(advised_db);
    g_autofree gchar *after_ops = _nft_list_sg();
    g_assert_cmpstr(after_ops, ==, before);

    _sg_db_aux_exec("ALTER TABLE sg_rules_hidden RENAME TO sg_rules;");
    pcv_security_group_restore();
    g_assert_true(pcv_security_group_vm_is_bound("rst-good"));
    _cache_vnet("rst-good", "vnetGOOD");
    pcv_security_group_resync_all();
    g_autofree gchar *reloaded = _nft_list_sg();
    g_assert_nonnull(strstr(reloaded, "10.61.0.0/24"));
    g_assert_nonnull(strstr(reloaded, "oifname \"vnetGOOD\" drop"));
    g_assert_null(strstr(reloaded, "10.64.0.0/24"));
    _restore_fixture_teardown();
}

void test_security_group_register(void) {
    g_test_add_func("/security_group/reject_source_injection",   test_sg_reject_source_injection);
    g_test_add_func("/security_group/reject_protocol_injection", test_sg_reject_protocol_injection);
    g_test_add_func("/security_group/reject_protocol_unknown",   test_sg_reject_protocol_unknown);
    g_test_add_func("/security_group/reject_direction",          test_sg_reject_direction);
    g_test_add_func("/security_group/reject_bad_group_name",     test_sg_reject_bad_group_name);
    g_test_add_func("/security_group/accept_clean",              test_sg_accept_clean);
    g_test_add_func("/security_group/reject_ports_that_mean_all_ports", test_sg_reject_ports_that_mean_all_ports);
    g_test_add_func("/security_group/nft_state_integration",     test_sg_nft_state_integration);
    g_test_add_func("/security_group/dispatch_reads_cache",      test_sg_dispatch_reads_cache);
    g_test_add_func("/security_group/apply_evicts_stale",        test_sg_apply_evicts_stale);
    g_test_add_func("/security_group/vm_is_bound",               test_sg_vm_is_bound);
    g_test_add_func("/security_group/rule_remove_rejects_nonpositive_id",
                    test_sg_rule_remove_rejects_nonpositive_id);
    g_test_add_func("/security_group/resync_keeps_cache_on_empty",
                    test_sg_resync_keeps_cache_on_empty);
    g_test_add_func("/security_group/detach_reaps_cache",       test_sg_detach_reaps_cache);
    g_test_add_func("/security_group/detach_retains_multigroup", test_sg_detach_retains_multigroup);
    g_test_add_func("/security_group/delete_reaps_cache",        test_sg_delete_reaps_cache);
    g_test_add_func("/security_group/delete_retains_multigroup", test_sg_delete_retains_multigroup);
    g_test_add_func("/security_group/rule_add_rolls_back_on_db_write_fail",
                    test_sg_rule_add_rolls_back_on_db_write_fail);
    g_test_add_func("/security_group/unbind_all_noop",         test_unbind_all_noop_unbound);
    g_test_add_func("/security_group/unbind_all_removes_all",  test_unbind_all_removes_all_bindings);
    g_test_add_func("/security_group/db_file_mode_private",    test_sg_db_file_mode_private);
    g_test_add_func("/security_group/restore/bad_group_blocks_only_that_group",
                    test_sg_restore_bad_group_blocks_only_that_group);
    g_test_add_func("/security_group/restore/keeps_live_rules_of_failed_group",
                    test_sg_restore_keeps_live_rules_of_failed_group);
    g_test_add_func("/security_group/restore/resync_reloads_skeleton_and_groups",
                    test_sg_resync_reloads_skeleton_and_groups);
    g_test_add_func("/security_group/restore/db_read_failure_leaves_nft_untouched",
                    test_sg_db_read_failure_leaves_nft_untouched);
}
