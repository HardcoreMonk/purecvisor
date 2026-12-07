   
                         
                                                                 
  
                           
                                                   
                                                    
                                        
  
          
                                  
                                                          
  
          
                                               
                                              
                                                   
                                              
                                                  
                                               
                                     
  
                                    
                                                          
                                                         
                                                         
                                                            
                                                    
                                                                   
                                                                      
                                                                              
  
                                
                                             
                                               
                                                  
                                                           
  
            
                                      
                                      
                                         
                                       
                                       
                                              
  
           
                         
  
                      
                                                      
                                                                 
                                                     
                                    
                                                            
                                               
                                                      
                                                 
                                                                    
                                   
                                                                            
                                                                 
                                                          
                                    
                                                              
                                                                           
                                                               
                                                                             
   
#include "api/drain.h"
#include <glib.h>
#include <json-glib/json-glib.h>
#include <glib/gstdio.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sqlite3.h>
#include "../../utils/pcv_spawn.h"
#include "../../utils/pcv_log.h"
#include "../../utils/pcv_validate.h"
#include "../../utils/pcv_config.h"                                           
#include "../../utils/pcv_worker_pool.h"                              
#include "security_group.h"
#include "security_group_nft.h"
#include "security_group_events.h"
#include "tenant_overlay.h"                                                 
#include "vm_iface.h"
#include "vm_vnet_cache.h"
#include "../audit/pcv_audit.h"                                 

                                                                   
                                                                   
extern gboolean pcv_vpc_vm_has_publish(const gchar *vm_identifier)
    __attribute__((weak));
extern gboolean pcv_vpc_security_group_sync_vm(const gchar *vm_name, GError **error)
    __attribute__((weak));

static gboolean
_sync_vpc_security_group_vm(const gchar *vm, const gchar *operation)
{
    if (!pcv_vpc_security_group_sync_vm)
        return TRUE;
    g_autoptr(GError) error = NULL;
    if (pcv_vpc_security_group_sync_vm(vm, &error))
        return TRUE;
    PCV_LOG_ERROR("SG", "%s OVN ACL 동기화 실패(VM '%s'): %s",
                  operation, vm, error ? error->message : "unknown");
    return FALSE;
}

static gboolean
_sync_vpc_security_group_vms(GPtrArray *vms, const gchar *operation)
{
    for (guint i = 0; vms && i < vms->len; i++)
        if (!_sync_vpc_security_group_vm(g_ptr_array_index(vms, i), operation))
            return FALSE;
    return TRUE;
}

                                                               

   
                                
                                                      
                                     
                                     
                                      
                              
                                         
                                   
                                                                   
   
typedef struct {
    gchar  *direction;
    gchar  *protocol;
    gint    port_start;
    gint    port_end;
    gchar  *source;
    gint64  db_id;
} SgRule;

   
                                           
                                                   
                                            
                                                     
                   
                                                            
                                                              
   
typedef struct {
    gchar     *name;
    gchar     *description;
    GPtrArray *rules;
    GPtrArray *vm_bindings;
} SecurityGroup;

                                                               

                                               
                                             
static GHashTable *g_sg_map = nullptr;                                                           
static GMutex      g_sg_mu;                                                           
static sqlite3    *g_sg_db  = nullptr;                                          

#define SG_DB_PATH "/var/lib/purecvisor/security_groups.db"
#define SG_DB_FILE_MODE 0600                                             
#define SG_NFT_SCRIPT_PATH "/run/purecvisor/sg-ruleset.nft"
#define SG_NFT_SCRIPT_DIR "/run/purecvisor"                                         
                                                                          
                                                                        
                                                                
                                                                    
                                             
#ifdef PCV_TEST_OVERRIDE_SG_DB_PATH
#undef SG_DB_PATH
#undef SG_NFT_SCRIPT_PATH
#undef SG_NFT_SCRIPT_DIR
#define SG_DB_PATH          PCV_TEST_OVERRIDE_SG_DB_PATH
#define SG_NFT_SCRIPT_PATH  PCV_TEST_OVERRIDE_SG_NFT_SCRIPT_PATH
#define SG_NFT_SCRIPT_DIR   PCV_TEST_OVERRIDE_SG_NFT_SCRIPT_DIR
#endif
                                                                         
#define SG_SPAWN_TIMEOUT_SEC 30
static GMutex g_sg_nft_mu;                                                       
static GMutex g_sg_dispatch_mu;                                            
                                                                                   
                                                                                                     
                                                             
static guint g_sg_resync_timer_id = 0;                                               
static gint  g_sg_resync_inflight = 0;                                                        

                                                               

                                                             
                                  
                                      
static void
_sg_rule_free(gpointer data)
{
    SgRule *r = data;
    if (!r) return;                                              
    g_free(r->direction);
    g_free(r->protocol);
    g_free(r->source);
    g_free(r);
}

                                                                  
                                                
                                             
static void
_sg_free(gpointer data)
{
    SecurityGroup *sg = data;
    if (!sg) return;
    g_free(sg->name);
    g_free(sg->description);
    if (sg->rules) g_ptr_array_unref(sg->rules);                                        
    if (sg->vm_bindings) g_ptr_array_unref(sg->vm_bindings);                           
    g_free(sg);
}

                                                       
                                             
                                      
static void
_ensure_init(void)
{
    if (!g_sg_map) {
                                                                     
                                                        
        g_sg_map = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, _sg_free);
    }
}

                                                               

                                                             
                                                                 
                                                                 
                                                                
                                                  
                                                      
                                          
gboolean
pcv_security_group_db_prepare_file(const gchar *db_path)
{
    if (!db_path || !*db_path) return FALSE;
    gboolean ok = TRUE;
                                                            
    gint fd = open(db_path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, SG_DB_FILE_MODE);
    if (fd >= 0) {
        close(fd);
    } else if (errno != EEXIST) {
                                                            
        PCV_LOG_WARN("SG", "SG DB 파일 생성 실패 %s: %s", db_path, g_strerror(errno));
        return FALSE;
    }
                                                           
    static const gchar *const suffixes[] = { "", "-wal", "-shm" };
    for (gsize i = 0; i < G_N_ELEMENTS(suffixes); i++) {
        g_autofree gchar *path = g_strconcat(db_path, suffixes[i], NULL);
        if (g_chmod(path, SG_DB_FILE_MODE) == 0 || (errno == ENOENT && i > 0))
            continue;
        PCV_LOG_WARN("SG", "SG DB 권한 0600 보정 실패 %s: %s", path, g_strerror(errno));
        ok = FALSE;
    }
    return ok;
}

                                                             
                                                       
                                                  
static void _sg_db_init(void) {
    if (g_sg_db) return;                                                     
    (void)pcv_security_group_db_prepare_file(SG_DB_PATH);                                   
    int rc = sqlite3_open(SG_DB_PATH, &g_sg_db);
    if (rc != SQLITE_OK) {
                                                              
        PCV_LOG_WARN("SG", "Cannot open SG database %s: %s", SG_DB_PATH, sqlite3_errmsg(g_sg_db));
        sqlite3_close(g_sg_db);
        g_sg_db = nullptr;
        return;
    }
    sqlite3_exec(g_sg_db, "PRAGMA journal_mode=WAL;", NULL, NULL, NULL);                          
    sqlite3_exec(g_sg_db, "PRAGMA busy_timeout=3000;", NULL, NULL, NULL);                                     

                                                            
                                                         
                                                              
    const char *ddl =
        "CREATE TABLE IF NOT EXISTS security_groups ("
        "  name TEXT PRIMARY KEY, description TEXT);"
        "CREATE TABLE IF NOT EXISTS sg_rules ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  group_name TEXT NOT NULL,"
        "  direction TEXT NOT NULL DEFAULT 'ingress',"
        "  protocol TEXT NOT NULL DEFAULT 'tcp',"
        "  port_start INTEGER NOT NULL DEFAULT 0,"
        "  port_end INTEGER NOT NULL DEFAULT 0,"
        "  source TEXT NOT NULL DEFAULT '0.0.0.0/0',"
        "  FOREIGN KEY(group_name) REFERENCES security_groups(name) ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS sg_vm_bindings ("
        "  group_name TEXT NOT NULL,"
        "  vm_name TEXT NOT NULL,"
        "  PRIMARY KEY(group_name, vm_name),"
        "  FOREIGN KEY(group_name) REFERENCES security_groups(name) ON DELETE CASCADE);";
    sqlite3_exec(g_sg_db, ddl, NULL, NULL, NULL);
    sqlite3_exec(g_sg_db, "PRAGMA foreign_keys=ON;", NULL, NULL, NULL);                                        
}

                                                              
                                                
                                                               
                                                          
                                               
                                         
static void
_sg_db_exec_finalize(sqlite3_stmt *stmt, const char *what)
{
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE)                                       
        PCV_LOG_WARN("SG", "%s 실패 (rc=%d): %s", what, rc, sqlite3_errmsg(g_sg_db));
    sqlite3_finalize(stmt);                                              
}

                                                  
                                                  
static void _sg_db_save_group(const gchar *name, const gchar *desc) {
    if (!g_sg_db) return;                                
    sqlite3_stmt *stmt = nullptr;
                                                            
    if (sqlite3_prepare_v2(g_sg_db, "INSERT OR REPLACE INTO security_groups(name,description) VALUES(?,?)", -1, &stmt, NULL) != SQLITE_OK || !stmt) return;
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);                                                           
    sqlite3_bind_text(stmt, 2, desc ? desc : "", -1, SQLITE_STATIC);                              
    _sg_db_exec_finalize(stmt, "security_groups INSERT");
}

                                                            
                                                 
static void _sg_db_delete_group(const gchar *name) {
    if (!g_sg_db) return;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db, "DELETE FROM security_groups WHERE name=?", -1, &stmt, NULL) != SQLITE_OK || !stmt) return;
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
    _sg_db_exec_finalize(stmt, "security_groups DELETE");
}

                                                          
                                                               
                                                        
                                                     
                                                        
static gint64 _sg_db_save_rule(const gchar *group, const gchar *dir, const gchar *proto,
                               gint port_start, gint port_end, const gchar *source) {
    if (!g_sg_db) return -1;                                     
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db,
        "INSERT INTO sg_rules(group_name,direction,protocol,port_start,port_end,source) VALUES(?,?,?,?,?,?)",
        -1, &stmt, NULL) != SQLITE_OK || !stmt) return -1;
    sqlite3_bind_text(stmt, 1, group, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, dir, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, proto, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 4, port_start);
    sqlite3_bind_int(stmt, 5, port_end);
    sqlite3_bind_text(stmt, 6, source, -1, SQLITE_STATIC);
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {                                         
        PCV_LOG_WARN("SG", "sg_rules INSERT 실패 (rc=%d): %s", rc, sqlite3_errmsg(g_sg_db));
        sqlite3_finalize(stmt);
        return -1;
    }
    gint64 row_id = sqlite3_last_insert_rowid(g_sg_db);                          
    sqlite3_finalize(stmt);
    return row_id;
}

                                     
                                        
static void _sg_db_delete_rule(gint64 rule_id) {
    if (!g_sg_db) return;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db, "DELETE FROM sg_rules WHERE id=?", -1, &stmt, NULL) != SQLITE_OK || !stmt) return;
    sqlite3_bind_int64(stmt, 1, rule_id);
    _sg_db_exec_finalize(stmt, "sg_rules DELETE");
}

                                                                      
                                                      
static void _sg_db_save_binding(const gchar *group, const gchar *vm) {
    if (!g_sg_db) return;
    sqlite3_stmt *stmt = nullptr;
                                                                    
    if (sqlite3_prepare_v2(g_sg_db, "INSERT OR IGNORE INTO sg_vm_bindings(group_name,vm_name) VALUES(?,?)", -1, &stmt, NULL) != SQLITE_OK || !stmt) return;
    sqlite3_bind_text(stmt, 1, group, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, vm, -1, SQLITE_STATIC);
    _sg_db_exec_finalize(stmt, "sg_vm_bindings INSERT");
}

                                              
                                           
static void _sg_db_delete_binding(const gchar *group, const gchar *vm) {
    if (!g_sg_db) return;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db,
            "DELETE FROM sg_vm_bindings WHERE group_name=? AND vm_name=?",
            -1, &stmt, NULL) != SQLITE_OK || !stmt) return;
    sqlite3_bind_text(stmt, 1, group, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, vm, -1, SQLITE_STATIC);
    _sg_db_exec_finalize(stmt, "sg_vm_bindings DELETE");
}

                                                            
                                                
                                       

                                               
                                                                
                                                     
                                                            
                                                
                                              
                                      
static gboolean
_nft_run_script(const gchar *script, GError **error)
{
    g_mutex_lock(&g_sg_nft_mu);                                            
    g_mkdir_with_parents(SG_NFT_SCRIPT_DIR, 0755);                                
    gboolean ok = g_file_set_contents(SG_NFT_SCRIPT_PATH, script, -1, error);
    if (ok) {                            
        const gchar *argv[] = {"nft", "-f", SG_NFT_SCRIPT_PATH, NULL};
        gchar *std_err = nullptr;
                                                                              
        ok = pcv_spawn_sync_timeout(argv, NULL, &std_err, SG_SPAWN_TIMEOUT_SEC, error);
        if (!ok)
            PCV_LOG_ERROR("SG", "nft -f 트랜잭션 실패: %s",
                          std_err ? std_err : "unknown");
        g_free(std_err);
    }
    g_mutex_unlock(&g_sg_nft_mu);
    return ok;
}

                                                        
                                             
                                                         
static gboolean
_nft_ensure(GError **error)
{
                                                            
                                                          
    const gchar *mp[] = {"modprobe", "nf_conntrack_bridge", NULL};
    if (!pcv_spawn_sync_timeout(mp, NULL, NULL, SG_SPAWN_TIMEOUT_SEC, NULL))
        PCV_LOG_WARN("SG", "modprobe nf_conntrack_bridge 실패 — ct 규칙 적용이 거부될 수 있음");
    gchar *script = pcv_sg_nft_build_ensure_script();
    gboolean ok = _nft_run_script(script, error);
    g_free(script);
    return ok;
}

                                                                          
                                                 
                                                 
                              
static void
_nft_teardown_legacy(void)
{
                                                        
                                       
    const gchar *ls[] = {"nft", "list", "table", "inet", "purecvisor", NULL};
    gchar *out = nullptr;
    if (!pcv_spawn_sync_timeout(ls, &out, NULL, SG_SPAWN_TIMEOUT_SEC, NULL) || !out) {
        g_free(out);
        return;                        
    }
    gchar **lines = g_strsplit(out, "\n", -1);
    for (gchar **l = lines; *l; l++) {
        gchar *t = g_strstrip(*l);                                         
        if (!g_str_has_prefix(t, "chain sg-"))                                     
            continue;
        gchar *name = g_strdup(t + strlen("chain "));                            
        gchar *sp = strchr(name, ' ');                                        
        if (sp) *sp = '\0';
                                                                     
        const gchar *fl[]  = {"nft", "flush",  "chain", "inet", "purecvisor", name, NULL};
        const gchar *del[] = {"nft", "delete", "chain", "inet", "purecvisor", name, NULL};
        (void)pcv_spawn_sync_timeout(fl,  NULL, NULL, SG_SPAWN_TIMEOUT_SEC, NULL);                          
        (void)pcv_spawn_sync_timeout(del, NULL, NULL, SG_SPAWN_TIMEOUT_SEC, NULL);
        PCV_LOG_INFO("SG", "legacy chain 제거: inet purecvisor %s", name);
        g_free(name);
    }
    g_strfreev(lines);
    g_free(out);
}

                                                      
                                                     
                                                     
                                                                 
                                                
                          
static GPtrArray *
_snapshot_rule_view(SecurityGroup *sg)
{
    GPtrArray *view = g_ptr_array_new();
    for (guint i = 0; i < sg->rules->len; i++) {
        SgRule *r = g_ptr_array_index(sg->rules, i);
        SgNftRule *n = g_new0(SgNftRule, 1);
        n->direction  = g_strdup(r->direction);
        n->protocol   = g_strdup(r->protocol);
        n->port_start = r->port_start;
        n->port_end   = r->port_end;
        n->source     = g_strdup(r->source);
        g_ptr_array_add(view, n);
    }
    return view;
}

                                                           
                                           
static void
_rule_view_free(GPtrArray *view)
{
    for (guint i = 0; i < view->len; i++) {
        SgNftRule *n = g_ptr_array_index(view, i);
        g_free((gchar *)n->direction);
        g_free((gchar *)n->protocol);
        g_free((gchar *)n->source);
        g_free(n);
    }
    g_ptr_array_unref(view);
}

                                    
                                  
                              
                    
                                                             
                                                              
                                                
  
                                                           
                                                               
                                                                
                                                
                                                  
                                                  
                                  
static gboolean
_rebuild_dispatch_locked(const gchar *prefix, GError **error)
{
                            
                                                                         
                               
                                                         
                                                              
    if (pcv_security_group_state_unknown()) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                            "security group state was not loaded from the database; nftables left untouched");
        return FALSE;
    }
    g_mutex_lock(&g_sg_mu);                                             
    _ensure_init();
                                                                  
    GHashTable *vm_map = g_hash_table_new_full(g_str_hash, g_str_equal,
                                               g_free, (GDestroyNotify)g_ptr_array_unref);
                                                                
                                                            
    GHashTable *egress_groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {                
        SecurityGroup *sg = v;
        for (guint i = 0; i < sg->rules->len; i++) {
            SgRule *r = g_ptr_array_index(sg->rules, i);
            if (g_strcmp0(r->direction, "egress") == 0) {                           
                g_hash_table_add(egress_groups, g_strdup(sg->name));
                break;                                      
            }
        }
                                                                
        for (guint i = 0; i < sg->vm_bindings->len; i++) {
            const gchar *vm = g_ptr_array_index(sg->vm_bindings, i);
            GPtrArray *groups = g_hash_table_lookup(vm_map, vm);
            if (!groups) {                            
                groups = g_ptr_array_new_with_free_func(g_free);
                g_hash_table_insert(vm_map, g_strdup(vm), groups);
            }
            g_ptr_array_add(groups, g_strdup(sg->name));
        }
    }
    g_mutex_unlock(&g_sg_mu);                                              

                                                                  
                                             
    GPtrArray *bindings = g_ptr_array_new();
    g_hash_table_iter_init(&it, vm_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        const gchar *vm = k;
        GPtrArray *groups = v;
        gboolean egress = FALSE;
                                                                      
        for (guint j = 0; j < groups->len; j++) {
            if (g_hash_table_contains(egress_groups, g_ptr_array_index(groups, j))) {
                egress = TRUE;
                break;
            }
        }
                                                                              
        GPtrArray *ifaces = pcv_vm_vnet_cache_get(vm);
        if (!ifaces) {
            ifaces = pcv_vm_iface_list(vm);                         
            if (ifaces->len > 0)                                                       
                pcv_vm_vnet_cache_put(vm, ifaces);
        }
                                                          
        for (guint j = 0; j < ifaces->len; j++) {
            SgNftBinding *b = g_new0(SgNftBinding, 1);
            b->vnet            = g_strdup(g_ptr_array_index(ifaces, j));
            b->groups          = groups;                                  
            b->egress_enforced = egress;
            g_ptr_array_add(bindings, b);
        }
        g_ptr_array_unref(ifaces);
    }

                                                     
                                                                  
    gchar *dscript = pcv_sg_nft_build_dispatch_script(bindings);
    gchar *full = prefix ? g_strconcat(prefix, "\n", dscript, NULL)                         
                         : g_strdup(dscript);
    gboolean ok = _nft_run_script(full, error);
    g_free(full);
    g_free(dscript);

                                                                  
                                                      
    for (guint i = 0; i < bindings->len; i++) {
        SgNftBinding *b = g_ptr_array_index(bindings, i);
        g_free((gchar *)b->vnet);
        g_free(b);
    }
    g_ptr_array_unref(bindings);
    g_hash_table_destroy(vm_map);                               
    g_hash_table_destroy(egress_groups);
    return ok;
}

static gboolean
_rebuild_dispatch_ex(const gchar *prefix, GError **error)
{
    g_mutex_lock(&g_sg_dispatch_mu);
    gboolean ok = _rebuild_dispatch_locked(prefix, error);
    g_mutex_unlock(&g_sg_dispatch_mu);
    return ok;
}

                                                           
                                                       
                                                       
static gboolean
_rebuild_dispatch(GError **error)
{
    return _rebuild_dispatch_ex(NULL, error);
}

static void
_nft_load_groups(const gchar *phase)
{
    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    GPtrArray *views = g_ptr_array_new();
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        g_ptr_array_add(names, g_strdup((const gchar *)k));
        g_ptr_array_add(views, _snapshot_rule_view((SecurityGroup *)v));
    }
    g_mutex_unlock(&g_sg_mu);

    for (guint i = 0; i < names->len; i++) {
        const gchar *name = g_ptr_array_index(names, i);
        GError *error = nullptr;
        g_autofree gchar *script = pcv_sg_nft_build_group_script(name, g_ptr_array_index(views, i));
        if (!_nft_run_script(script, &error)) {
            PCV_LOG_ERROR("SG", "%s: 그룹 '%s' 체인 적재 실패 — 이 그룹의 저장 규칙은 반영되지 않았다(규칙 제거 "
                          "또는 nft 원인 시정): %s", phase, name, error ? error->message : "unknown");
            g_clear_error(&error);
            g_autofree gchar *stub = pcv_sg_nft_build_group_stub_script(name);
            if (!_nft_run_script(stub, &error)) {
                PCV_LOG_ERROR("SG", "%s: 그룹 '%s' 빈 체인도 만들지 못함: %s",
                              phase, name, error ? error->message : "unknown");
                g_clear_error(&error);
            }
        }
        _rule_view_free(g_ptr_array_index(views, i));
    }
    g_ptr_array_unref(names);
    g_ptr_array_unref(views);
}

                                                                 

   
                                       
  
                                                    
                                
  
                                                             
                                        
                                                   
                                                               
                                                  
   
[[nodiscard]] gboolean
pcv_security_group_create(const gchar *name, const gchar *description)
{
    if (!name || !*name) return FALSE;                
                                                            
                                                    
    if (!pcv_validate_bridge_name(name)) {
        PCV_LOG_WARN("SG", "Rejected security group create: invalid name '%s'", name);
        return FALSE;
    }
    if (pcv_security_group_state_unknown()) {
        PCV_LOG_WARN("SG", "Rejected create '%s': security group state was not loaded from the database", name);
        return FALSE;
    }
    _sg_db_init();                                                       

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    if (g_hash_table_contains(g_sg_map, name)) {                                 
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
    SecurityGroup *sg = g_new0(SecurityGroup, 1);
    sg->name        = g_strdup(name);
    sg->description = g_strdup(description ? description : "");
    sg->rules       = g_ptr_array_new_with_free_func(_sg_rule_free);
    sg->vm_bindings = g_ptr_array_new_with_free_func(g_free);
    g_hash_table_insert(g_sg_map, sg->name, sg);                                       
    g_mutex_unlock(&g_sg_mu);

                                                             
                                                              
    GError *error = nullptr;
    gchar *gscript = pcv_sg_nft_build_group_script(name, NULL);                             
    gboolean ok = _nft_ensure(&error) && _nft_run_script(gscript, &error);                      
    g_free(gscript);
    if (!ok) {                                           
        PCV_LOG_ERROR("SG", "'%s' nft 반영 실패 — 생성 롤백: %s",
                      name, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        g_hash_table_remove(g_sg_map, name);                      
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
    _sg_db_save_group(name, description);
    PCV_LOG_INFO("SG", "Created security group '%s' (bridge pcv_sg 스코프 체인)", name);
    return TRUE;
}

   
                                       
  
                                                    
                                                     
          
  
                         
                                               
                                                           
                                                  
   
gboolean
pcv_security_group_delete(const gchar *name)
{
    if (!name) return FALSE;

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    SecurityGroup *sg = g_hash_table_lookup(g_sg_map, name);
    if (!sg) {                                       
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
                                                           
                                                           
    g_hash_table_steal(g_sg_map, name);                      
    g_mutex_unlock(&g_sg_mu);

                                                                        
                                                
    GPtrArray *unbind_vms = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < sg->vm_bindings->len; i++)
        g_ptr_array_add(unbind_vms, g_strdup(g_ptr_array_index(sg->vm_bindings, i)));
    for (guint i = 0; pcv_vpc_vm_has_publish && i < unbind_vms->len; i++) {
        const gchar *vm = g_ptr_array_index(unbind_vms, i);
                                                                
        if (pcv_vpc_vm_has_publish(vm) && !pcv_security_group_vm_is_bound(vm)) {
            PCV_LOG_WARN("SG", "Rejected delete '%s': VM '%s' would lose its last Security Group while published",
                         name, vm);
            g_mutex_lock(&g_sg_mu);
            g_hash_table_insert(g_sg_map, sg->name, sg);
            g_mutex_unlock(&g_sg_mu);
            g_ptr_array_unref(unbind_vms);
            return FALSE;
        }
    }

                                                      
                                                                   
    GError *error = nullptr;
    gboolean ok = _rebuild_dispatch(&error);
    if (ok)
        ok = _sync_vpc_security_group_vms(unbind_vms, "group delete");
    if (ok) {                                                 
        gchar *dscript = pcv_sg_nft_build_group_delete_script(name);
        ok = _nft_run_script(dscript, &error);
        g_free(dscript);
    }
    if (!ok) {                                
        PCV_LOG_ERROR("SG", "'%s' nft 삭제 실패 — 롤백: %s",
                      name, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        g_hash_table_insert(g_sg_map, sg->name, sg);                         
        g_mutex_unlock(&g_sg_mu);
        g_autoptr(GPtrArray) rollback_view = _snapshot_rule_view(sg);
        g_autofree gchar *rollback_script = pcv_sg_nft_build_group_script(
            name, rollback_view);
        (void)_rebuild_dispatch_ex(rollback_script, NULL);
        (void)_sync_vpc_security_group_vms(unbind_vms, "group delete rollback");
        g_ptr_array_unref(unbind_vms);                                    
        return FALSE;
    }
    _sg_db_delete_group(name);                                               
    _sg_free(sg);                                            
                                                   
    for (guint i = 0; i < unbind_vms->len; i++) {
        const gchar *rvm = g_ptr_array_index(unbind_vms, i);
        if (!pcv_security_group_vm_is_bound(rvm))
            pcv_vm_vnet_cache_evict(rvm);
    }
    g_ptr_array_unref(unbind_vms);
    PCV_LOG_INFO("SG", "Deleted security group '%s'", name);
    return TRUE;
}

   
                                           
  
                                                  
                                                         
  
                                                                    
                                              
   
JsonArray *
pcv_security_group_list(void)
{
    JsonArray *arr = json_array_new();

    g_mutex_lock(&g_sg_mu);                         
    _ensure_init();

    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, g_sg_map);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        SecurityGroup *sg = value;
        JsonObject *obj = json_object_new();
        json_object_set_string_member(obj, "name", sg->name);
        json_object_set_string_member(obj, "description", sg->description);
        json_object_set_int_member(obj, "rule_count", (gint64)sg->rules->len);

        JsonArray *vm_arr = json_array_new();
        for (guint i = 0; i < sg->vm_bindings->len; i++)
            json_array_add_string_element(vm_arr, g_ptr_array_index(sg->vm_bindings, i));
        json_object_set_array_member(obj, "vms", vm_arr);

        JsonArray *rule_arr = json_array_new();
        for (guint i = 0; i < sg->rules->len; i++) {
            SgRule *r = g_ptr_array_index(sg->rules, i);
            JsonObject *robj = json_object_new();
            json_object_set_string_member(robj, "direction", r->direction);
            json_object_set_string_member(robj, "protocol", r->protocol);
            json_object_set_int_member(robj, "port_start", r->port_start);
            json_object_set_int_member(robj, "port_end", r->port_end);
            json_object_set_string_member(robj, "source", r->source);
            json_object_set_int_member(robj, "id", r->db_id);
            json_array_add_object_element(rule_arr, robj);
        }
        json_object_set_array_member(obj, "rules", rule_arr);

        json_array_add_object_element(arr, obj);
    }
    g_mutex_unlock(&g_sg_mu);
    return arr;
}

   
static gboolean
_sg_port_member(JsonObject *rule, const gchar *key, gint *out)
{
    JsonNode *node = json_object_get_member(rule, key);
    *out = 0;
    if (!node || JSON_NODE_HOLDS_NULL(node))
        return TRUE;
    if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_INT64)
        return FALSE;
    gint64 value = json_node_get_int(node);
    *out = (gint)CLAMP(value, -1, 65536);
    return value >= 0 && value <= 65535;
}
                                             
  
                                                     
                                                   
                                              
  
                        
                                                                                  
                                                                 
                                                         
                                                      
                                                         
   
gboolean
pcv_security_group_rule_add(const gchar *name, JsonObject *rule)
{
    if (!name || !rule) return FALSE;

                                                               
                                                             
                                                                
                                                   
                                                  
                                      
    const gchar *direction = json_object_has_member(rule, "direction")
        ? json_object_get_string_member(rule, "direction") : "ingress";
    const gchar *protocol = json_object_has_member(rule, "protocol")
        ? json_object_get_string_member(rule, "protocol") : "tcp";
    const gchar *source = json_object_has_member(rule, "source")
        ? json_object_get_string_member(rule, "source") : "0.0.0.0/0";
                                                                            
    gint port_start = 0, port_end = 0;
    gboolean ports_ok = _sg_port_member(rule, json_object_has_member(rule, "port_start") ? "port_start" : "port",
                                        &port_start) && _sg_port_member(rule, "port_end", &port_end);

                                                                 
    if (g_strcmp0(direction, "ingress") != 0 &&
        g_strcmp0(direction, "egress")  != 0) {
        PCV_LOG_WARN("SG", "Rejected rule for '%s': invalid direction '%s'",
                     name, direction ? direction : "(null)");
        return FALSE;
    }
                                                         
    if (!pcv_validate_l4_proto(protocol)) {
        PCV_LOG_WARN("SG", "Rejected rule for '%s': invalid protocol '%s'",
                     name, protocol ? protocol : "(null)");
        return FALSE;
    }
                                                          
    if (!pcv_validate_cidr(source)) {
        PCV_LOG_WARN("SG", "Rejected rule for '%s': invalid source CIDR '%s'",
                     name, source ? source : "(null)");
        return FALSE;
    }
                                                     
    if (!ports_ok || (port_end > 0 && (port_start == 0 || port_end < port_start))) {
        PCV_LOG_WARN("SG", "Rejected rule for '%s': invalid ports (start %d, end %d%s)", name, port_start, port_end,
                     ports_ok ? "" : ", not an integer in 0..65535");
        return FALSE;
    }

                                                            
                                                                  
                                                                     
    _sg_db_init();                           
    if (!g_sg_db) {
        PCV_LOG_WARN("SG", "Rejected rule_add for '%s': SG DB unavailable (degraded)", name);
        return FALSE;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    SecurityGroup *sg = g_hash_table_lookup(g_sg_map, name);
    if (!sg) {                                     
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }

                                                                
    SgRule *r = g_new0(SgRule, 1);
    r->direction  = g_strdup(direction);
    r->protocol   = g_strdup(protocol);
    r->port_start = port_start;
    r->port_end   = port_end;
    r->source     = g_strdup(source);
    g_ptr_array_add(sg->rules, r);

    GPtrArray *view = _snapshot_rule_view(sg);                               
    GPtrArray *affected_vms = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < sg->vm_bindings->len; i++)
        g_ptr_array_add(affected_vms, g_strdup(g_ptr_array_index(sg->vm_bindings, i)));
    g_mutex_unlock(&g_sg_mu);

                                                     
                                             
                                                              
                                                    
    GError *error = nullptr;
    gchar *gscript = pcv_sg_nft_build_group_script(name, view);
    gboolean ok = _rebuild_dispatch_ex(gscript, &error);
    g_free(gscript);
    _rule_view_free(view);

    if (!ok) {
        PCV_LOG_ERROR("SG", "rule_add '%s' nft 반영 실패 — 롤백: %s",
                      name, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, name);
        if (sg2) g_ptr_array_remove(sg2->rules, r);                           
        g_mutex_unlock(&g_sg_mu);
        g_ptr_array_unref(affected_vms);
        return FALSE;
    }
    if (!_sync_vpc_security_group_vms(affected_vms, "rule_add")) {
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, name);
        GPtrArray *rollback_view = NULL;
        if (sg2 && g_ptr_array_find(sg2->rules, r, NULL)) {
            g_ptr_array_remove(sg2->rules, r);
            rollback_view = _snapshot_rule_view(sg2);
        }
        g_mutex_unlock(&g_sg_mu);
        if (rollback_view) {
            g_autofree gchar *rollback_script = pcv_sg_nft_build_group_script(
                name, rollback_view);
            (void)_rebuild_dispatch_ex(rollback_script, NULL);
            _rule_view_free(rollback_view);
        }
        (void)_sync_vpc_security_group_vms(affected_vms, "rule_add rollback");
        g_ptr_array_unref(affected_vms);
        return FALSE;
    }
                                                        
                                                                   
                                                                           
    gint64 db_id = _sg_db_save_rule(name, direction, protocol,
                                    port_start, port_end, source);

    if (db_id < 1) {
                                                              
                                                              
                                                     
                                                  
        PCV_LOG_ERROR("SG", "rule_add '%s' DB 저장 실패 — nft 롤백", name);
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sgc = g_hash_table_lookup(g_sg_map, name);
        GPtrArray *rb_view = NULL;
        if (sgc && g_ptr_array_find(sgc->rules, r, NULL)) {
            g_ptr_array_remove(sgc->rules, r);                              
            rb_view = _snapshot_rule_view(sgc);                                
        }
        g_mutex_unlock(&g_sg_mu);
        if (rb_view) {                                                        
            GError *rberr = nullptr;
            gchar *rbscript = pcv_sg_nft_build_group_script(name, rb_view);
            if (!_rebuild_dispatch_ex(rbscript, &rberr)) {
                PCV_LOG_ERROR("SG", "rule_add '%s' 보상 revert 실패"
                              "(이중 결함 — 다음 변이/restore 가 자가치유): %s",
                              name, rberr ? rberr->message : "unknown");
                g_clear_error(&rberr);
            }
            g_free(rbscript);
            _rule_view_free(rb_view);
        }
        (void)_sync_vpc_security_group_vms(affected_vms, "rule_add DB rollback");
        g_ptr_array_unref(affected_vms);
        return FALSE;
    }

    g_mutex_lock(&g_sg_mu);
    SecurityGroup *sg3 = g_hash_table_lookup(g_sg_map, name);
    if (sg3 && g_ptr_array_find(sg3->rules, r, NULL)) {                               
        r->db_id = db_id;                                                        
    } else {
                                                         
        _sg_db_delete_rule(db_id);
    }
    g_mutex_unlock(&g_sg_mu);
    g_ptr_array_unref(affected_vms);
    PCV_LOG_INFO("SG", "Applied rule to '%s': %s %s port %d-%d from %s",
        name, direction, protocol, port_start, port_end, source);
    return TRUE;
}

   
                                                 
  
                                                    
                                                        
                                            
  
                                                      
                               
                                                                
                                         
                                                            
   
gboolean
pcv_security_group_apply_to_vm(const gchar *vm, const gchar *sg_name)
{
    if (!vm || !sg_name) return FALSE;
                                                           
    if (!pcv_validate_vm_name(vm)) {
        PCV_LOG_WARN("SG", "Rejected bind: invalid vm '%s'", vm);
        return FALSE;
    }
                                                                    
                                                       
                                    
                                                 
                                                               
    if (pcv_tenant_overlay_vm_in_any_tenant(vm)) {
        PCV_LOG_WARN("SG", "Rejected bind '%s'→VM '%s': tenant-overlay 멤버 — 상호 배타(ADR-0030)",
                     sg_name, vm);
        return FALSE;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    SecurityGroup *sg = g_hash_table_lookup(g_sg_map, sg_name);
    if (!sg) {                                  
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
    for (guint i = 0; i < sg->vm_bindings->len; i++) {                              
        if (g_strcmp0(g_ptr_array_index(sg->vm_bindings, i), vm) == 0) {
            g_mutex_unlock(&g_sg_mu);
            return TRUE;           
        }
    }
    g_ptr_array_add(sg->vm_bindings, g_strdup(vm));                              
    g_mutex_unlock(&g_sg_mu);

                                                       
                                                              
                                                         
                                                                             
    pcv_vm_vnet_cache_evict(vm);

    GError *error = nullptr;
    if (!_rebuild_dispatch(&error)) {
        PCV_LOG_ERROR("SG", "bind '%s'→VM '%s' nft 반영 실패 — 롤백: %s",
                      sg_name, vm, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, sg_name);
        if (sg2) {
            for (guint i = 0; i < sg2->vm_bindings->len; i++) {
                if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, i), vm) == 0) {
                    g_ptr_array_remove_index(sg2->vm_bindings, i);
                    break;
                }
            }
        }
        g_mutex_unlock(&g_sg_mu);
                                                                           
                                                                   
                                                           
        if (!pcv_security_group_vm_is_bound(vm))
            pcv_vm_vnet_cache_evict(vm);
        return FALSE;
    }
    if (!_sync_vpc_security_group_vm(vm, "bind")) {
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, sg_name);
        for (guint i = 0; sg2 && i < sg2->vm_bindings->len; i++)
            if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, i), vm) == 0) {
                g_ptr_array_remove_index(sg2->vm_bindings, i);
                break;
            }
        g_mutex_unlock(&g_sg_mu);
        (void)_rebuild_dispatch(NULL);
        (void)_sync_vpc_security_group_vm(vm, "bind rollback");
        return FALSE;
    }
    _sg_db_save_binding(sg_name, vm);                           
    PCV_LOG_INFO("SG", "Applied security group '%s' to VM '%s'", sg_name, vm);
    return TRUE;
}

   
                                                            
  
                                                      
                                         
  
                          
                                                                          
                                                                         
   
gboolean
pcv_security_group_rule_remove(const gchar *name, gint64 rule_id)
{
    if (!name) return FALSE;
    if (rule_id <= 0) {                                               
                                                                           
        PCV_LOG_WARN("SG", "Rejected rule_remove for '%s': invalid rule_id %ld",
                     name, (long)rule_id);
        return FALSE;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    SecurityGroup *sg = g_hash_table_lookup(g_sg_map, name);
    if (!sg) {
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
                                                                 
    SgRule *stolen = nullptr;
    for (guint i = 0; i < sg->rules->len; i++) {
        SgRule *r = g_ptr_array_index(sg->rules, i);
        if (r->db_id == rule_id) {
            stolen = g_ptr_array_steal_index(sg->rules, i);                     
            break;
        }
    }
    if (!stolen) {                                         
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
    GPtrArray *view = _snapshot_rule_view(sg);
    GPtrArray *affected_vms = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < sg->vm_bindings->len; i++)
        g_ptr_array_add(affected_vms, g_strdup(g_ptr_array_index(sg->vm_bindings, i)));
    g_mutex_unlock(&g_sg_mu);

                                                                    
    GError *error = nullptr;
    gchar *gscript = pcv_sg_nft_build_group_script(name, view);
    gboolean ok = _rebuild_dispatch_ex(gscript, &error);
    g_free(gscript);
    _rule_view_free(view);

    if (!ok) {
        PCV_LOG_ERROR("SG", "rule_remove '%s'/%ld nft 반영 실패 — 롤백: %s",
                      name, (long)rule_id, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, name);
        if (sg2) g_ptr_array_add(sg2->rules, stolen);
        else     _sg_rule_free(stolen);                      
        g_mutex_unlock(&g_sg_mu);
        g_ptr_array_unref(affected_vms);
        return FALSE;
    }
    if (!_sync_vpc_security_group_vms(affected_vms, "rule_remove")) {
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, name);
        GPtrArray *rollback_view = NULL;
        if (sg2) {
            g_ptr_array_add(sg2->rules, stolen);
            rollback_view = _snapshot_rule_view(sg2);
        } else {
            _sg_rule_free(stolen);
        }
        g_mutex_unlock(&g_sg_mu);
        if (rollback_view) {
            g_autofree gchar *rollback_script = pcv_sg_nft_build_group_script(
                name, rollback_view);
            (void)_rebuild_dispatch_ex(rollback_script, NULL);
            _rule_view_free(rollback_view);
        }
        (void)_sync_vpc_security_group_vms(affected_vms, "rule_remove rollback");
        g_ptr_array_unref(affected_vms);
        return FALSE;
    }
    _sg_db_delete_rule(rule_id);
    _sg_rule_free(stolen);
    g_ptr_array_unref(affected_vms);
    PCV_LOG_INFO("SG", "Removed rule %ld from '%s'", (long)rule_id, name);
    return TRUE;
}

                                                                
                                   
                                                         
  
                                                   
                                                  
                                                       
  
                                  
                       
                                                    
                                                          
   
void
pcv_security_group_restore(void)
{
    _sg_db_init();
    if (!g_sg_db) {
        pcv_security_group_state_set_unknown(TRUE);
        PCV_LOG_ERROR("SG", "restore: SG DB 를 열 수 없음 — nft 는 건드리지 않고 보안 그룹 변경을 거절한다. "
                      "DB 를 고친 뒤 데몬을 재시작한다");
        return;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    g_hash_table_remove_all(g_sg_map);
    g_autofree gchar *load_error = NULL;

                                                              
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db, "SELECT name, description FROM security_groups",
                       -1, &stmt, NULL) == SQLITE_OK && stmt) {
        int rc;
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            const gchar *name = (const gchar *)sqlite3_column_text(stmt, 0);
            const gchar *desc = (const gchar *)sqlite3_column_text(stmt, 1);
            SecurityGroup *sg = g_new0(SecurityGroup, 1);
            sg->name = g_strdup(name);
            sg->description = g_strdup(desc ? desc : "");
            sg->rules = g_ptr_array_new_with_free_func(_sg_rule_free);
            sg->vm_bindings = g_ptr_array_new_with_free_func(g_free);
            g_hash_table_insert(g_sg_map, sg->name, sg);
        }
        if (rc != SQLITE_DONE && !load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
        sqlite3_finalize(stmt);
    } else {
        if (!load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
    }

                                                    
    stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db,
        "SELECT id, group_name, direction, protocol, port_start, port_end, source FROM sg_rules",
        -1, &stmt, NULL) == SQLITE_OK && stmt) {
        int rc;
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            gint64 id = sqlite3_column_int64(stmt, 0);
            const gchar *grp = (const gchar *)sqlite3_column_text(stmt, 1);
            SecurityGroup *sg = g_hash_table_lookup(g_sg_map, grp);
            if (!sg) continue;                                            
            SgRule *r = g_new0(SgRule, 1);
            r->db_id = id;
            r->direction  = g_strdup((const gchar *)sqlite3_column_text(stmt, 2));
            r->protocol   = g_strdup((const gchar *)sqlite3_column_text(stmt, 3));
            r->port_start = sqlite3_column_int(stmt, 4);
            r->port_end   = sqlite3_column_int(stmt, 5);
            r->source     = g_strdup((const gchar *)sqlite3_column_text(stmt, 6));
            g_ptr_array_add(sg->rules, r);
        }
        if (rc != SQLITE_DONE && !load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
        sqlite3_finalize(stmt);
    } else {
        if (!load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
    }

                                               
    stmt = nullptr;
    if (sqlite3_prepare_v2(g_sg_db, "SELECT group_name, vm_name FROM sg_vm_bindings",
                       -1, &stmt, NULL) == SQLITE_OK && stmt) {
        int rc;
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            const gchar *grp = (const gchar *)sqlite3_column_text(stmt, 0);
            const gchar *vm  = (const gchar *)sqlite3_column_text(stmt, 1);
            SecurityGroup *sg = g_hash_table_lookup(g_sg_map, grp);
            if (sg) g_ptr_array_add(sg->vm_bindings, g_strdup(vm));                        
        }
        if (rc != SQLITE_DONE && !load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
        sqlite3_finalize(stmt);
    } else {
        if (!load_error) load_error = g_strdup(sqlite3_errmsg(g_sg_db));
    }

    const gboolean loaded = !load_error;
    pcv_security_group_state_set_unknown(!loaded);
    gint count = g_hash_table_size(g_sg_map);                         
    g_mutex_unlock(&g_sg_mu);
    if (!loaded) {
        PCV_LOG_ERROR("SG", "restore: SG DB 읽기 실패 — nft 는 건드리지 않고 보안 그룹 변경을 거절한다. "
                      "DB 를 고친 뒤 데몬을 재시작한다: %s", load_error);
        return;
    }

                                                                         
    _nft_teardown_legacy();                                 

    GError *error = nullptr;
    if (!_nft_ensure(&error)) {
        gint gc = g_hash_table_size(g_sg_map);
        PCV_LOG_ERROR("SG", "restore: pcv_sg 테이블 준비 실패 — nft 반영 건너뜀: %s",
                      error ? error->message : "unknown");
                                                        
                                                                
        PCV_LOG_INFO("SG", "Loaded %d security groups from DB (nft 미반영 — 위 ERROR 참조)", gc);
                                                                                       
        pcv_sg_emit_restore_failure_event(gc, error);
        g_clear_error(&error);
        return;                                                
    }

                                             
    _nft_load_groups("restore");

                                                         
    if (!_rebuild_dispatch(&error)) {
        PCV_LOG_ERROR("SG", "restore: 디스패치 복원 실패: %s",
                      error ? error->message : "unknown");
        g_clear_error(&error);
    }

    if (count > 0)
        PCV_LOG_INFO("SG", "Restored %d security groups from database", count);
}

   
                                                                    
  
                                                        
                                                
                           
  
                                                      
                          
  
                                             
                                                 
                                                          
                                                  
                                               
                                                      
                                          
  
                                                      
                                                   
  
                                                         
                                               
                                            
                                                           
   
void
pcv_security_group_overlay_exclusion_audit(void)
{
                                                                      
                                                               
    GPtrArray *pairs = g_ptr_array_new_with_free_func(g_free);                    

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    GHashTableIter it; gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        SecurityGroup *sg = v;
        for (guint i = 0; i < sg->vm_bindings->len; i++) {
            g_ptr_array_add(pairs, g_strdup((const gchar *)k));                             
            g_ptr_array_add(pairs, g_strdup(g_ptr_array_index(sg->vm_bindings, i)));          
        }
    }
    g_mutex_unlock(&g_sg_mu);

    guint removed = 0;
    for (guint i = 0; i + 1 < pairs->len; i += 2) {                             
        const gchar *grp = g_ptr_array_index(pairs, i);
        const gchar *vm  = g_ptr_array_index(pairs, i + 1);
        if (!pcv_tenant_overlay_vm_in_any_tenant(vm)) continue;                                  
        PCV_LOG_WARN("SG", "[M-4 감사] VM '%s' 는 overlay 멤버인데 SG '%s' 바인딩 잔존 — 제거(ADR-0030)",
                     vm, grp);
        gboolean ok = pcv_security_group_detach_vm(vm, grp);
                                                                        
                                                                   
                                                  
                                                          
        pcv_audit_log("system", "sg.overlay_exclusion.cleanup", vm,
                      ok ? "removed" : "detach_failed", 0, 0, "local");
        if (ok)
            removed++;
        else
            PCV_LOG_ERROR("SG", "[M-4 감사] 바인딩 제거 실패: '%s'→'%s' — 수동 조치 필요", grp, vm);
    }
    if (removed)
        PCV_LOG_WARN("SG", "[M-4 감사] 상호 배타 위반 바인딩 %u건 정리 완료", removed);
    g_ptr_array_unref(pairs);
}

   
                                                                
  
                                                  
                                                 
                                                     
  
                                                              
                                                    
                                             
                                                       
                                                              
                         
   
void
pcv_security_group_resync_all(void)
{
    if (pcv_security_group_state_unknown()) return;
                                                      
    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    guint group_count = g_hash_table_size(g_sg_map);
    GHashTable *set = g_hash_table_new(g_str_hash, g_str_equal);                              
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        SecurityGroup *sg = v;
        for (guint i = 0; i < sg->vm_bindings->len; i++)
            g_hash_table_add(set, g_ptr_array_index(sg->vm_bindings, i));                 
    }
    GPtrArray *vms = g_ptr_array_new_with_free_func(g_free);
    g_hash_table_iter_init(&it, set);
    while (g_hash_table_iter_next(&it, &k, &v))
        g_ptr_array_add(vms, g_strdup((const gchar *)k));                     
    g_hash_table_destroy(set);
    g_mutex_unlock(&g_sg_mu);

    if (group_count == 0) {
        g_ptr_array_unref(vms);
        return;
    }
                                                                     
    for (guint i = 0; i < vms->len; i++) {
        const gchar *vm = g_ptr_array_index(vms, i);
        GPtrArray *ifaces = pcv_vm_iface_list(vm);                               
        if (ifaces->len > 0)
            pcv_vm_vnet_cache_put(vm, ifaces);                                    
        g_ptr_array_unref(ifaces);
    }

    GError *error = nullptr;
    g_mutex_lock(&g_sg_dispatch_mu);
    if (_nft_ensure(&error)) {
        _nft_load_groups("resync_all");
    } else {
        PCV_LOG_WARN("SG", "resync_all: pcv_sg 골격 적재 실패 (다음 주기 재시도): %s",
                     error ? error->message : "unknown");
        g_clear_error(&error);
    }
    gboolean ok = _rebuild_dispatch_locked(NULL, &error);
    g_mutex_unlock(&g_sg_dispatch_mu);
    if (!ok) {
        PCV_LOG_WARN("SG", "resync_all: dispatch 재생성 실패 (다음 주기 재시도): %s",
                     error ? error->message : "unknown");
        g_clear_error(&error);
    } else if (!_sync_vpc_security_group_vms(vms, "periodic resync")) {
        PCV_LOG_WARN("SG", "resync_all: OVN ACL 재생성 실패 (다음 주기 재시도)");
    }
    g_ptr_array_unref(vms);
}

                                                     
                                         
                                              
                       
static void
_sg_resync_worker(GTask *task, gpointer src, gpointer td, GCancellable *c)
{
    (void)src; (void)td; (void)c;                             
    pcv_security_group_resync_all();
    g_atomic_int_set(&g_sg_resync_inflight, 0);                                  
    g_task_return_boolean(task, TRUE);
}

                                                         
                                                 
                               
static gboolean
_sg_resync_tick(gpointer data)
{
    (void)data;
                                                                
                                                  
    if (!g_atomic_int_compare_and_exchange(&g_sg_resync_inflight, 0, 1))
        return G_SOURCE_CONTINUE;                                         
    GTask *t = pcv_drain_task_new(NULL, NULL, NULL, NULL);
    pcv_worker_pool_push(t, _sg_resync_worker);                  
    g_object_unref(t);                                           
    return G_SOURCE_CONTINUE;                    
}

                                                                   
                                               
void
pcv_security_group_resync_timer_init(void)
{
    gint interval = pcv_config_get_int("security_group", "resync_interval_sec", 300);
    if (interval <= 0) {                                 
        PCV_LOG_INFO("SG", "vnet resync 타이머 비활성 (resync_interval_sec=%d)", interval);
        return;
    }
    g_sg_resync_timer_id = g_timeout_add_seconds((guint)interval, _sg_resync_tick, NULL);
    PCV_LOG_INFO("SG", "vnet resync 타이머 등록 (%d초 주기)", interval);
}

                                    
                                 
void
pcv_security_group_resync_timer_shutdown(void)
{
    if (g_sg_resync_timer_id) {
        g_source_remove(g_sg_resync_timer_id);
        g_sg_resync_timer_id = 0;                          
    }
}

   
                                                                    
  
                                                    
                                            
  
                                       
                             
                                                                      
   
gboolean
pcv_security_group_detach_vm(const gchar *vm, const gchar *sg_name)
{
    if (!vm || !sg_name) return FALSE;
                                                              
                                                   
                                  
    if (!pcv_validate_vm_name(vm)) {
        PCV_LOG_WARN("SG", "Rejected detach: invalid vm '%s'", vm);
        return FALSE;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    SecurityGroup *sg = g_hash_table_lookup(g_sg_map, sg_name);
    gboolean found = FALSE;
    if (sg) {
        for (guint i = 0; i < sg->vm_bindings->len; i++) {
            if (g_strcmp0(g_ptr_array_index(sg->vm_bindings, i), vm) == 0) {
                g_ptr_array_remove_index(sg->vm_bindings, i);
                found = TRUE;
                break;
            }
        }
    }
    g_mutex_unlock(&g_sg_mu);
    if (!found) return FALSE;
    if (pcv_vpc_vm_has_publish && pcv_vpc_vm_has_publish(vm) &&
        !pcv_security_group_vm_is_bound(vm)) {
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, sg_name);
        gboolean duplicate = FALSE;
        for (guint i = 0; sg2 && i < sg2->vm_bindings->len; i++)
            if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, i), vm) == 0) {
                duplicate = TRUE; break;
            }
        if (sg2 && !duplicate) g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        g_mutex_unlock(&g_sg_mu);
        PCV_LOG_WARN("SG", "Rejected detach: VM '%s' would lose its last Security Group while published", vm);
        return FALSE;
    }

    GError *error = nullptr;
    if (!_rebuild_dispatch(&error)) {
        PCV_LOG_ERROR("SG", "detach '%s'←VM '%s' nft 반영 실패 — 롤백: %s",
                      sg_name, vm, error ? error->message : "unknown");
        g_clear_error(&error);
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, sg_name);
        if (sg2) {
                                                                    
                                                              
            gboolean dup = FALSE;
            for (guint i = 0; i < sg2->vm_bindings->len; i++) {
                if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, i), vm) == 0) {
                    dup = TRUE;
                    break;
                }
            }
            if (!dup) g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        }
        g_mutex_unlock(&g_sg_mu);
        return FALSE;
    }
    if (!_sync_vpc_security_group_vm(vm, "detach")) {
        g_mutex_lock(&g_sg_mu);
        SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map, sg_name);
        gboolean duplicate = FALSE;
        for (guint i = 0; sg2 && i < sg2->vm_bindings->len; i++)
            if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, i), vm) == 0) {
                duplicate = TRUE;
                break;
            }
        if (sg2 && !duplicate)
            g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        g_mutex_unlock(&g_sg_mu);
        (void)_rebuild_dispatch(NULL);
        (void)_sync_vpc_security_group_vm(vm, "detach rollback");
        return FALSE;
    }
    _sg_db_delete_binding(sg_name, vm);
                                                            
                                                           
    if (!pcv_security_group_vm_is_bound(vm))
        pcv_vm_vnet_cache_evict(vm);
    PCV_LOG_INFO("SG", "Detached security group '%s' from VM '%s'", sg_name, vm);
    return TRUE;
}

                                                               
                                                       
                                                                    
                                                                   
                                                     
                                                    
void
pcv_security_group_unbind_vm_all(const gchar *vm)
{
    if (!vm) return;
    if (!pcv_validate_vm_name(vm)) {
        PCV_LOG_WARN("SG", "Rejected unbind-all: invalid vm '%s'", vm);
        return;
    }
    if (pcv_vpc_vm_has_publish && pcv_vpc_vm_has_publish(vm)) {
        PCV_LOG_WARN("SG", "Rejected unbind-all: VM '%s' has an active VPC Service Publish", vm);
        return;
    }

                                                           
    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    GPtrArray *removed_from = g_ptr_array_new_with_free_func(g_free);
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        SecurityGroup *sg = v;
        for (guint i = 0; i < sg->vm_bindings->len; i++) {
            if (g_strcmp0(g_ptr_array_index(sg->vm_bindings, i), vm) == 0) {
                g_ptr_array_remove_index(sg->vm_bindings, i);
                g_ptr_array_add(removed_from, g_strdup((const gchar *)k));           
                break;               
            }
        }
    }
    g_mutex_unlock(&g_sg_mu);

    if (removed_from->len == 0) {                              
        g_ptr_array_unref(removed_from);
        return;
    }
    if (pcv_vpc_vm_has_publish && pcv_vpc_vm_has_publish(vm)) {
        g_mutex_lock(&g_sg_mu);
        for (guint i = 0; i < removed_from->len; i++) {
            SecurityGroup *sg2 = g_hash_table_lookup(
                g_sg_map, g_ptr_array_index(removed_from, i));
            gboolean duplicate = FALSE;
            for (guint j = 0; sg2 && j < sg2->vm_bindings->len; j++)
                if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, j), vm) == 0) {
                    duplicate = TRUE; break;
                }
            if (sg2 && !duplicate) g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        }
        g_mutex_unlock(&g_sg_mu);
        PCV_LOG_WARN("SG", "Rejected unbind-all: VM '%s' acquired a VPC Service Publish", vm);
        g_ptr_array_unref(removed_from);
        return;
    }

                            
    GError *error = nullptr;
    if (!_rebuild_dispatch(&error)) {
        PCV_LOG_ERROR("SG", "unbind-all VM '%s' nft 반영 실패 — 롤백: %s",
                      vm, error ? error->message : "unknown");
        g_clear_error(&error);
                                                                      
        g_mutex_lock(&g_sg_mu);
        for (guint i = 0; i < removed_from->len; i++) {
            SecurityGroup *sg2 = g_hash_table_lookup(g_sg_map,
                                     g_ptr_array_index(removed_from, i));
            if (!sg2) continue;
            gboolean dup = FALSE;
            for (guint j = 0; j < sg2->vm_bindings->len; j++)
                if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, j), vm) == 0) { dup = TRUE; break; }
            if (!dup) g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        }
        g_mutex_unlock(&g_sg_mu);
        g_ptr_array_unref(removed_from);
        return;
    }
    if (!_sync_vpc_security_group_vm(vm, "unbind-all")) {
        g_mutex_lock(&g_sg_mu);
        for (guint i = 0; i < removed_from->len; i++) {
            SecurityGroup *sg2 = g_hash_table_lookup(
                g_sg_map, g_ptr_array_index(removed_from, i));
            gboolean duplicate = FALSE;
            for (guint j = 0; sg2 && j < sg2->vm_bindings->len; j++)
                if (g_strcmp0(g_ptr_array_index(sg2->vm_bindings, j), vm) == 0) {
                    duplicate = TRUE;
                    break;
                }
            if (sg2 && !duplicate)
                g_ptr_array_add(sg2->vm_bindings, g_strdup(vm));
        }
        g_mutex_unlock(&g_sg_mu);
        (void)_rebuild_dispatch(NULL);
        (void)_sync_vpc_security_group_vm(vm, "unbind-all rollback");
        g_ptr_array_unref(removed_from);
        return;
    }

                                    
    for (guint i = 0; i < removed_from->len; i++)
        _sg_db_delete_binding(g_ptr_array_index(removed_from, i), vm);
    if (!pcv_security_group_vm_is_bound(vm))                                        
        pcv_vm_vnet_cache_evict(vm);
    PCV_LOG_INFO("SG", "Unbound VM '%s' from all %u security group(s) (permanent removal)",
                 vm, removed_from->len);
    g_ptr_array_unref(removed_from);
}

                                                         
                                                      
                                         
                                                          
static gboolean
_vm_is_bound_locked(const gchar *vm)
{
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_sg_map);
    while (g_hash_table_iter_next(&it, &k, &v)) {                         
        SecurityGroup *sg = v;
        for (guint i = 0; i < sg->vm_bindings->len; i++)
            if (g_strcmp0(g_ptr_array_index(sg->vm_bindings, i), vm) == 0)
                return TRUE;                     
    }
    return FALSE;
}

                                           
                                                           
gboolean
pcv_security_group_vm_is_bound(const gchar *vm)
{
    if (!vm) return FALSE;
    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    gboolean bound = _vm_is_bound_locked(vm);
    g_mutex_unlock(&g_sg_mu);
    return bound;
}

JsonObject *
pcv_security_group_policy_for_vm(const gchar *vm)
{
                               
                                                                 
                                                         
                                                                
      
                                                       
    JsonObject *policy = json_object_new();
    JsonArray *rules = json_array_new();
    gboolean bound = FALSE;
    gboolean egress_enforced = FALSE;

    if (!vm) {
        json_object_set_boolean_member(policy, "bound", FALSE);
        json_object_set_boolean_member(policy, "egress_enforced", FALSE);
        json_object_set_array_member(policy, "rules", rules);
        return policy;
    }

    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    GHashTableIter iter;
    gpointer key = NULL;
    gpointer value = NULL;
    g_hash_table_iter_init(&iter, g_sg_map);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        SecurityGroup *sg = value;
        gboolean group_bound = FALSE;
        for (guint i = 0; i < sg->vm_bindings->len; i++) {
            if (g_strcmp0(g_ptr_array_index(sg->vm_bindings, i), vm) == 0) {
                group_bound = TRUE;
                bound = TRUE;
                break;
            }
        }
        if (!group_bound)
            continue;
        for (guint i = 0; i < sg->rules->len; i++) {
            SgRule *rule = g_ptr_array_index(sg->rules, i);
            JsonObject *copy = json_object_new();
            json_object_set_string_member(copy, "direction", rule->direction);
            json_object_set_string_member(copy, "protocol", rule->protocol);
            json_object_set_int_member(copy, "port_start", rule->port_start);
            json_object_set_int_member(copy, "port_end", rule->port_end);
            json_object_set_string_member(copy, "source", rule->source);
            json_array_add_object_element(rules, copy);
            if (g_strcmp0(rule->direction, "egress") == 0)
                egress_enforced = TRUE;
        }
    }
    g_mutex_unlock(&g_sg_mu);

    json_object_set_boolean_member(policy, "bound", bound);
    json_object_set_boolean_member(policy, "egress_enforced", egress_enforced);
    json_object_set_array_member(policy, "rules", rules);
    return policy;
}

                                                                          
                                                        
                                                     
                                                         
void
pcv_security_group_sync_vm(const gchar *vm_name)
{
    if (!vm_name) return;

                                  
    g_mutex_lock(&g_sg_mu);
    _ensure_init();
    gboolean bound = _vm_is_bound_locked(vm_name);
    g_mutex_unlock(&g_sg_mu);
    if (!bound) return;                                          

                                                             
                                                                    
                                                                  
    pcv_vm_vnet_cache_evict(vm_name);

    GError *error = nullptr;
    if (_rebuild_dispatch(&error) &&
        _sync_vpc_security_group_vm(vm_name, "lifecycle sync"))
        return;
    g_clear_error(&error);
    if (_rebuild_dispatch(&error) &&
        _sync_vpc_security_group_vm(vm_name, "lifecycle sync retry"))
        return;                         

    PCV_LOG_ERROR("SG", "sync_vm '%s' 실패 (재시도 포함) — SG 미적용 상태: %s",
                  vm_name, error ? error->message : "unknown");
    pcv_sg_emit_sync_failure_event(vm_name, error);
    g_clear_error(&error);
}
