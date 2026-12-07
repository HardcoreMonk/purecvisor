                           
                                                                                       
                                                                       
                                                                         
                                                                         
                                        
  
                       
                                                            
#include "storage_pool_in_use.h"
#include "modules/backup/backup_scheduler.h"
#include "utils/pcv_config.h"
#include "utils/pcv_spawn.h"
#include <gio/gio.h>
#include <string.h>

static gboolean
_refuse(GError **error, const gchar *why)
{
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_BUSY, "Refused: %s. Nothing was destroyed.", why);
    return FALSE;
}

                                                                               
static const gchar *
_config_reference(const gchar *pool, const gchar *mountpoint)
{
    const struct { const gchar *key, *value; } datasets[] = {
        {"storage.zvol_pool", pcv_config_get_zvol_pool()},
        {"storage.container_pool", pcv_config_get_container_pool()},
        {"storage.pool", pcv_config_get_string("storage", "pool", "pcvpool")},
    };
    gsize len = strlen(pool);
    for (guint i = 0; i < G_N_ELEMENTS(datasets); i++) {
        const gchar *v = datasets[i].value;
        if (v && g_str_has_prefix(v, pool) && (v[len] == '\0' || v[len] == '/'))
            return datasets[i].key;
    }
    const struct { const gchar *key, *value; } paths[] = {
        {"storage.image_dir", pcv_config_get_image_dir()},
        {"storage.iso_dirs", pcv_config_get_iso_dirs()},
        {"container.lxc_path", pcv_config_get_container_path()},
        {"backup.backup_dir", pcv_config_get_string("backup", "backup_dir", PCV_BACKUP_DIR_DEFAULT)},
    };
    gsize mlen = strlen(mountpoint);
    for (guint i = 0; i < G_N_ELEMENTS(paths); i++) {
        g_auto(GStrv) list = g_strsplit(paths[i].value ? paths[i].value : "", ",", -1);
        for (guint j = 0; list[j]; j++) {
            const gchar *p = g_strstrip(list[j]);
            if (mlen > 1 && g_str_has_prefix(p, mountpoint) && (p[mlen] == '\0' || p[mlen] == '/'))
                return paths[i].key;
        }
    }
    return NULL;
}

                                                                
#define POOL_READ_TIMEOUT_SEC 5

                                            
static gchar *
_zfs_read(const gchar *const *argv, GError **error)
{
    gchar *out = NULL;
    g_autofree gchar *err = NULL;
    g_autoptr(GError) spawn_error = NULL;
    if (pcv_spawn_sync_timeout(argv, &out, &err, POOL_READ_TIMEOUT_SEC, &spawn_error))
        return out;
    g_free(out);
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot verify the pool is empty (%s). Nothing was destroyed.",
                err && *err ? g_strstrip(err) : (spawn_error ? spawn_error->message : "zfs failed"));
    return NULL;
}

gboolean
pcv_storage_pool_may_destroy(const gchar *pool, GError **error)
{
    const gchar *list_argv[] = {"zfs", "list", "-H", "-o", "name", "-t", "filesystem,volume,snapshot", "-r", pool, NULL};
    g_autofree gchar *names = _zfs_read(list_argv, error);
    if (!names)
        return FALSE;
    g_auto(GStrv) lines = g_strsplit(names, "\n", -1);
    for (guint i = 0; lines[i]; i++) {
        const gchar *name = g_strstrip(lines[i]);
        if (*name && g_strcmp0(name, pool) != 0) {
            g_autofree gchar *why = g_strdup_printf("pool '%s' still holds '%s' — destroy its datasets, volumes and "
                                                    "snapshots first", pool, name);
            return _refuse(error, why);
        }
    }
    const gchar *get_argv[] = {"zfs", "get", "-H", "-o", "value", "mounted,mountpoint", pool, NULL};
    g_autofree gchar *values = _zfs_read(get_argv, error);
    if (!values)
        return FALSE;
    g_auto(GStrv) fields = g_strsplit(values, "\n", -1);
    if (g_strv_length(fields) < 2)
        return _refuse(error, "cannot read the pool's mount state");
    const gchar *mounted = g_strstrip(fields[0]);
    const gchar *mountpoint = g_strstrip(fields[1]);
    const gchar *key = _config_reference(pool, mountpoint);
    if (key) {
        g_autofree gchar *why = g_strdup_printf("product setting %s points at pool '%s'", key, pool);
        return _refuse(error, why);
    }
    if (g_strcmp0(mounted, "yes") != 0) {
        g_autofree gchar *why = g_strdup_printf("the root dataset of '%s' is not mounted, so it cannot be verified that "
                                                "it holds no files — mount it first", pool);
        return _refuse(error, why);
    }
                                                               
    if (mountpoint[0] != '/') {
        g_autofree gchar *why = g_strdup_printf("the mountpoint of '%s' is '%s', not an absolute path, so it cannot be "
                                                "verified that it holds no files", pool, mountpoint);
        return _refuse(error, why);
    }
    g_autoptr(GError) dir_error = NULL;
    g_autoptr(GDir) dir = g_dir_open(mountpoint, 0, &dir_error);
    if (!dir) {
        g_autofree gchar *why = g_strdup_printf("cannot read '%s' to verify it holds no files", mountpoint);
        return _refuse(error, why);
    }
    if (g_dir_read_name(dir)) {
        g_autofree gchar *why = g_strdup_printf("files remain in the root of pool '%s' (%s)", pool, mountpoint);
        return _refuse(error, why);
    }
    return TRUE;
}
